import unittest

from uds_console.can_backend import CanError
from uds_console.client import DiagnosticClient, ResponseTimeout
from uds_console.protocol import CanFrame, NegativeResponse, ProtocolError, encode_single_frame
from uds_console.simulator import SimulatedBackend


class Clock:
    def __init__(self):
        self.value = 100.0

    def __call__(self):
        return self.value


class ClientTests(unittest.TestCase):
    def setUp(self):
        self.clock = Clock()
        self.backend = SimulatedBackend(self.clock)
        self.backend.connect()
        self.logs = []
        self.client = DiagnosticClient(self.backend, self.logs.append, self.clock)

    def test_manual_requests_and_buttons_share_one_state(self):
        self.client.send_uds(bytes.fromhex("10 02"))
        self.client.send_uds(bytes.fromhex("27 01"))
        self.assertEqual(self.client.state.seed, 0x12345678)
        self.clock.value += 59
        message = self.client.send_uds(bytes.fromhex("3e 00"))
        self.assertIn("7E 00", message)
        self.assertFalse(self.client.state.unlocked)
        self.clock.value += 2
        self.client.execute("key")
        self.assertTrue(self.client.state.unlocked)
        self.client.send_uds(bytes.fromhex("10 01"))
        self.assertEqual(self.client.state.session, 1)
        self.assertFalse(self.client.state.unlocked)
        self.assertEqual([e.data for e in self.logs if e.direction == "TX"][2:3],
                         ["02 3E 00 00 00 00 00 00"])

    def test_manual_key_is_sent_verbatim_once(self):
        self.client.execute("program")
        self.client.execute("seed")
        with self.assertRaises(NegativeResponse) as caught:
            self.client.send_uds(bytes.fromhex("27 02 11 22 33 44"))
        self.assertEqual(caught.exception.nrc, 0x35)
        self.assertIsNone(self.client.state.seed)
        self.assertFalse(self.client.state.unlocked)
        self.assertEqual([e.uds for e in self.logs if e.direction == "TX"],
                         ["10 02", "27 01", "27 02 11 22 33 44"])

    def test_manual_unknown_service_and_invalid_length(self):
        for request in (b"", bytes(8)):
            with self.assertRaises(ProtocolError):
                self.client.send_uds(request)
        self.assertFalse(self.logs)
        for request, nrc in (("27 01", 0x7F), ("10", 0x13), ("22 F1 89", 0x11), ("FF", 0x11)):
            with self.assertRaises(NegativeResponse) as caught:
                self.client.send_uds(bytes.fromhex(request))
            self.assertEqual(caught.exception.nrc, nrc)

    def test_manual_read_did_does_not_unlock(self):
        class ReadBackend(SimulatedBackend):
            def send_frame(inner, frame):
                for reply in ("62 F1 90 01", "62 F1 89 02 03"):
                    inner.pending.append(CanFrame(0x7E8, encode_single_frame(bytes.fromhex(reply))))
        backend = ReadBackend()
        backend.connect()
        client = DiagnosticClient(backend)
        result = client.send_uds(bytes.fromhex("22 F1 89"))
        self.assertIn("62 F1 89 02 03", result)
        self.assertIsNone(client.state.unlocked)

    def test_full_unlock_and_return_default(self):
        self.client.execute("program")
        self.assertEqual(self.client.state.session, 2)
        self.client.execute("seed")
        self.assertEqual(self.client.state.seed, 0x12345678)
        self.client.execute("key")
        self.assertTrue(self.client.state.unlocked)
        self.assertIsNone(self.client.state.seed)
        self.client.execute("default")
        self.assertEqual(self.client.state.session, 1)
        self.assertFalse(self.client.state.unlocked)
        self.assertEqual(len([e for e in self.logs if e.direction == "TX"]), 4)

    def test_key_requires_seed_and_program_session(self):
        for action in ("seed", "key"):
            with self.assertRaises(ProtocolError):
                self.client.execute(action)
        self.client.execute("program")
        with self.assertRaises(ProtocolError):
            self.client.execute("key")
        self.assertEqual(len([e for e in self.logs if e.direction == "TX"]), 1)

    def test_zero_seed_means_already_unlocked(self):
        for action in ("program", "seed", "key", "seed"):
            self.client.execute(action)
        self.assertTrue(self.client.state.unlocked)
        self.assertIsNone(self.client.state.seed)
        with self.assertRaises(ProtocolError):
            self.client.execute("key")

    def test_s3_boundary_and_request_refresh(self):
        self.client.execute("program")
        self.clock.value += 5
        self.client.tick()
        self.assertEqual(self.client.state.session, 2)
        self.clock.value += 54.999
        self.client.tick()
        self.assertEqual(self.client.state.session, 2)
        self.client.execute("seed")
        self.clock.value += 59.999
        self.client.tick()
        self.assertEqual(self.client.state.session, 2)
        self.clock.value += 0.002
        self.client.tick()
        self.assertTrue(self.client.state.expired)
        self.assertIsNone(self.client.state.seed)

    def test_wrong_key_requires_new_seed_and_no_retry(self):
        self.client.execute("program")
        self.client.execute("seed")
        self.client.state.seed ^= 1
        with self.assertRaises(NegativeResponse) as caught:
            self.client.execute("key")
        self.assertEqual(caught.exception.nrc, 0x35)
        self.assertIsNone(self.client.state.seed)
        self.assertEqual(len([e for e in self.logs if e.direction == "TX"]), 3)

    def test_security_delay_after_three_wrong_keys(self):
        self.client.execute("program")
        for attempt in range(3):
            self.client.execute("seed")
            self.client.state.seed ^= 1
            with self.assertRaises(NegativeResponse) as caught:
                self.client.execute("key")
            self.assertEqual(caught.exception.nrc, 0x36 if attempt == 2 else 0x35)
        with self.assertRaises(ProtocolError):
            self.client.execute("seed")
        self.clock.value += 10
        self.client.execute("seed")
        self.assertIsNotNone(self.client.state.seed)

    def test_other_ids_remote_and_wrong_subfunction_not_accepted(self):
        class NoiseBackend:
            def __init__(inner):
                inner.sent = False

            def send_frame(inner, frame):
                inner.sent = True

            def receive_frames(inner, timeout_ms=20):
                if not inner.sent:
                    return []
                inner.sent = False
                return [CanFrame(0x123, encode_single_frame(bytes.fromhex("50 02 00 32 01 F4"))),
                        CanFrame(0x7E8, b"", remote=True),
                        CanFrame(0x7E8, encode_single_frame(bytes.fromhex("50 01 00 32 01 F4"))),
                        CanFrame(0x7E8, encode_single_frame(bytes.fromhex("50 02 00 32 01 F4")))]
        client = DiagnosticClient(NoiseBackend())
        client.execute("program")
        self.assertEqual(client.state.session, 2)

    def test_timeout_sets_state_unknown(self):
        class SilentBackend:
            def send_frame(inner, frame):
                pass

            def receive_frames(inner, timeout_ms=20):
                self.clock.value += timeout_ms / 1000
                return []
        client = DiagnosticClient(SilentBackend(), clock=self.clock)
        with self.assertRaises(ResponseTimeout):
            client.execute("program")
        self.assertIsNone(client.state.session)

    def test_backend_disconnect_is_reported(self):
        self.backend.disconnect()
        with self.assertRaises(CanError):
            self.client.execute("program")


if __name__ == "__main__":
    unittest.main()
