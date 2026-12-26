"""可选：先编译 ecu_bridge.exe，再运行这些测试，直接使用当前 C UDS 状态机。"""
from collections import deque
from pathlib import Path
import subprocess
import unittest

from uds_console.client import DiagnosticClient
from uds_console.protocol import (CanFrame, NegativeResponse, decode_single_frame,
                                 encode_single_frame)

BRIDGE = Path(__file__).resolve().parents[1] / "artifacts" / "ecu_bridge.exe"
APP_BRIDGE = BRIDGE.with_name("appa_bridge.exe")


class CBackend:
    def __init__(self, bridge=BRIDGE):
        self.now_ms = 100
        self.pending = deque()
        self.process = subprocess.Popen([str(bridge)], stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, text=True, bufsize=1)

    def send_frame(self, frame):
        request = decode_single_frame(frame.data)
        self.process.stdin.write(f"{self.now_ms} {len(request)} {request.hex(' ')}\n")
        self.process.stdin.flush()
        line = self.process.stdout.readline().split()
        if not line:
            raise RuntimeError("C UDS bridge exited")
        size = int(line[0])
        if size:
            payload = bytes(int(b, 16) for b in line[1:])
            assert len(payload) == size
            self.pending.append(CanFrame(0x7E8, encode_single_frame(payload)))

    def receive_frames(self, timeout_ms=20):
        frames = list(self.pending)
        self.pending.clear()
        return frames

    def close(self):
        self.process.stdin.close()
        self.process.wait(timeout=3)
        self.process.stdout.close()


@unittest.skipUnless(BRIDGE.is_file(), "compile tests/ecu_bridge.c first")
class CInteropTests(unittest.TestCase):
    def setUp(self):
        self.backend = CBackend()
        self.client = DiagnosticClient(self.backend)

    def tearDown(self):
        self.backend.close()

    def test_actual_c_code_unlock_flow(self):
        for action in ("program", "seed", "key"):
            self.client.execute(action)
        self.assertTrue(self.client.state.unlocked)
        self.client.execute("default")
        self.assertEqual(self.client.state.session, 1)

    def test_actual_c_code_expired_session_rejects_seed(self):
        self.client.execute("program")
        self.backend.now_ms += 60000
        with self.assertRaises(NegativeResponse) as caught:
            self.client.execute("seed")
        self.assertEqual(caught.exception.nrc, 0x7F)

    def test_actual_c_code_wrong_key_consumes_seed(self):
        self.client.execute("program")
        self.client.execute("seed")
        self.client.state.seed ^= 1
        with self.assertRaises(NegativeResponse) as caught:
            self.client.execute("key")
        self.assertEqual(caught.exception.nrc, 0x35)
        self.assertIsNone(self.client.state.seed)

    def test_boot_rejects_manual_tester_present(self):
        for request in (b"\x3E\x00", b"\x3E\x80"):
            with self.assertRaises(NegativeResponse) as caught:
                self.client.send_uds(request)
            self.assertEqual((caught.exception.sid, caught.exception.nrc), (0x3E, 0x11))

    @unittest.skipUnless(APP_BRIDGE.is_file(), "compile App A bridge first")
    def test_app_manual_tester_present_and_negative_responses(self):
        app = CBackend(APP_BRIDGE)
        self.addCleanup(app.close)
        client = DiagnosticClient(app, timeout=0.04)
        client.send_uds(bytes.fromhex("10 02"))
        app.now_ms += 59000
        self.assertIn("7E 00", client.send_uds(bytes.fromhex("3E 00")))
        self.assertFalse(client.state.unlocked)
        app.now_ms += 59000
        self.assertIn("未确认", client.send_uds(bytes.fromhex("3E 80")))
        app.now_ms += 59000
        client.execute("seed")  # 两次保活使 App 的编程会话仍然有效。
        self.assertIsNotNone(client.state.seed)
        for text, nrc in (("22 F1 89", 0x11), ("3E 01", 0x12), ("3E", 0x13)):
            with self.assertRaises(NegativeResponse) as caught:
                client.send_uds(bytes.fromhex(text))
            self.assertEqual(caught.exception.nrc, nrc)


if __name__ == "__main__":
    unittest.main()
