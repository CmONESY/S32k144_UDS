import ctypes
import unittest

from uds_console.can_backend import VciCanObject, VciInitConfig, VciBoardInfo
from uds_console.protocol import (NegativeResponse, ProtocolError, calculate_key,
    decode_single_frame, encode_single_frame, parse_request, validate_response)


class ProtocolTests(unittest.TestCase):
    def test_manual_formats_and_limits(self):
        for text in ("3e00", "3E 00", "0x3e, 0X00", "  3E，00 ", "0x3E00"):
            self.assertEqual(parse_request(text), b"\x3E\x00")
        self.assertEqual(parse_request("37"), b"\x37")
        self.assertEqual(parse_request("36 01 02 03 04 05 06"), bytes.fromhex("36010203040506"))
        for text in ("", "  ", "3 E", "3e0", "GG 00", "0x", "7E0: 3E 00",
                     "02 3E 00 00 00 00 00 00", "1 001", "0x00x1"):
            with self.subTest(text=text), self.assertRaises(ProtocolError):
                parse_request(text)

    def test_generic_response_matches_echo_and_sid(self):
        for request, response, matches in (
                ("3e00", "7e00", True), ("3e00", "7e01", False),
                ("22f189", "62f1890102", True), ("22f189", "62f1900102", False),
                ("3101ff00", "7101ff00aa", True), ("3101ff00", "7101ff01aa", False),
                ("3601aa", "7602", False), ("37", "77", True),
                ("37", "7f2211", False), ("ff", "7e00", False),
                ("10", "5002003201f4", False)):
            with self.subTest(request=request, response=response):
                self.assertEqual(validate_response(bytes.fromhex(request), bytes.fromhex(response)), matches)
        with self.assertRaises(NegativeResponse) as caught:
            validate_response(bytes.fromhex("22f189"), bytes.fromhex("7f2231"))
        self.assertEqual(caught.exception.nrc, 0x31)

    def test_exact_program_and_default_can_bytes(self):
        self.assertEqual(encode_single_frame(b"\x10\x02"), bytes.fromhex("02 10 02 00 00 00 00 00"))
        self.assertEqual(encode_single_frame(b"\x10\x01"), bytes.fromhex("02 10 01 00 00 00 00 00"))

    def test_seed_key_and_big_endian(self):
        self.assertEqual(calculate_key(0x12345678), 0xB7F70C06)
        payload = b"\x27\x02" + calculate_key(0x12345678).to_bytes(4, "big")
        self.assertEqual(encode_single_frame(payload), bytes.fromhex("06 27 02 B7 F7 0C 06 00"))

    def test_decode_ignores_padding(self):
        self.assertEqual(decode_single_frame(bytes.fromhex("02 67 02 FF FF FF FF FF")), b"\x67\x02")

    def test_reject_multiframe_and_bad_lengths(self):
        for data in (b"", b"\x00", b"\x08" + bytes(7), b"\x03\x50", b"\x10\x14" + bytes(6)):
            with self.subTest(data=data), self.assertRaises(ProtocolError):
                decode_single_frame(data)
        for size in (0, 8, 4095):
            with self.assertRaises(ProtocolError):
                encode_single_frame(bytes(size))

    def test_match_sid_subfunction_and_length(self):
        self.assertTrue(validate_response(b"\x10\x02", bytes.fromhex("50 02 00 32 01 F4")))
        self.assertFalse(validate_response(b"\x10\x02", bytes.fromhex("50 01 00 32 01 F4")))
        self.assertFalse(validate_response(b"\x10\x02", b"\x7F\x27\x35"))
        with self.assertRaises(ProtocolError):
            validate_response(b"\x10\x02", b"\x50\x02")
        with self.assertRaises(NegativeResponse) as caught:
            validate_response(b"\x27\x02", b"\x7F\x27\x35")
        self.assertEqual(caught.exception.nrc, 0x35)

    def test_vendor_abi_layout(self):
        self.assertEqual(ctypes.sizeof(VciCanObject), 24)
        self.assertEqual(VciCanObject.Data.offset, 13)
        self.assertEqual(ctypes.sizeof(VciInitConfig), 16)
        self.assertEqual(ctypes.sizeof(VciBoardInfo), 80)


if __name__ == "__main__":
    unittest.main()
