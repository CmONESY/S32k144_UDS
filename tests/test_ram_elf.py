"""保护性检查：Flash 加载段、坏向量、坏栈不能冒充 RAM 镜像。"""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_ram_elf import inspect_ram_elf


def fixture():
    data = bytearray(0x504)
    struct.pack_into("<16sHHIIIIIHHHHHH", data, 0,
        b"\x7fELF\x01\x01\x01" + bytes(9), 2, 40, 1, 0x1FFF8401,
        52, 0, 0, 52, 32, 1, 0, 0, 0)
    struct.pack_into("<IIIIIIII", data, 52,
        1, 0x100, 0x1FFF8000, 0x1FFF8000, 0x404, 0x404, 5, 4)
    struct.pack_into("<II", data, 0x100, 0x20007000, 0x1FFF8401)
    return data


class RamElfTests(unittest.TestCase):
    def test_valid_ram_image(self):
        self.assertTrue(inspect_ram_elf(fixture())["ram_only"])

    def test_reject_flash_virtual_or_load_address(self):
        for field in (8, 12):
            data = fixture()
            struct.pack_into("<I", data, 52 + field, 0)
            with self.assertRaisesRegex(ValueError, "not exclusively SRAM"):
                inspect_ram_elf(data)

    def test_reject_bad_stack_or_reset(self):
        for offset, value in ((0x100, 0x20007004), (0x100, 0x20006001),
                              (0x104, 0x00000411)):
            data = fixture()
            struct.pack_into("<I", data, offset, value)
            with self.assertRaises(ValueError):
                inspect_ram_elf(data)

    def test_reject_segment_outside_ram(self):
        data = fixture()
        struct.pack_into("<I", data, 52 + 20, 0x10000)
        with self.assertRaises(ValueError):
            inspect_ram_elf(data)

    def test_reject_elf_header_page_below_physical_sram(self):
        data = fixture()
        struct.pack_into("<II", data, 52 + 8, 0x1FFF0000, 0x1FFF0000)
        with self.assertRaisesRegex(ValueError, "not exclusively SRAM"):
            inspect_ram_elf(data)

    def test_reject_truncated_image(self):
        with self.assertRaises(ValueError):
            inspect_ram_elf(fixture()[:-1])


if __name__ == "__main__":
    unittest.main()
