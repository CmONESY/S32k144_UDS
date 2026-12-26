"""核对App A实际ELF加载范围，避免误生成占用Boot或App B的镜像。"""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def inspect(path):
    data = Path(path).read_bytes()
    if data[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError("Expected little-endian ELF32")
    entry, phoff = struct.unpack_from("<II", data, 24)
    phsize, count = struct.unpack_from("<HH", data, 42)
    flash_start, flash_end = 0x8000, 0x8000
    vectors = None
    for i in range(count):
        kind, offset, vma, lma, size, memory, _, _ = struct.unpack_from(
            "<8I", data, phoff + i * phsize)
        if kind != 1:
            continue
        in_flash = 0x8000 <= vma and vma + memory <= 0x44000
        in_ram = 0x1FFF8000 <= vma and vma + memory <= 0x20007000
        if not (in_flash or in_ram):
            raise ValueError(f"VMA outside App A/SRAM: {vma:#x}")
        if size:
            if offset + size > len(data):
                raise ValueError("Truncated load segment")
            if not (0x8000 <= lma and lma + size <= 0x44000):
                raise ValueError(f"Load image outside App A: {lma:#x}")
            flash_end = max(flash_end, lma + size)
            if lma <= 0x8000 and 0x8008 <= lma + size:
                vectors = struct.unpack_from("<II", data, offset + 0x8000 - lma)
    if vectors is None:
        raise ValueError("Missing App A vectors")
    msp, reset = vectors
    if not (0x1FFF8000 < msp <= 0x20007000) or msp % 8:
        raise ValueError("Invalid initial MSP")
    if not (reset & 1 and 0x8400 <= (reset & ~1) < 0x44000):
        raise ValueError("Invalid App A reset handler")
    if entry != reset:
        raise ValueError("ELF entry differs from reset vector")
    return {
        "flash_start": f"0x{flash_start:08X}",
        "flash_end_exclusive": f"0x{flash_end:08X}",
        "sector_erase_end_inclusive": f"0x{((flash_end + 4095) // 4096) * 4096 - 1:08X}",
        "initial_msp": f"0x{msp:08X}",
        "reset_handler": f"0x{reset:08X}",
        "elf_sha256": hashlib.sha256(data).hexdigest(),
        "loaded_to_board": False,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("elf")
    parser.add_argument("--json")
    args = parser.parse_args()
    report = inspect(args.elf)
    text = json.dumps(report, indent=2)
    print(text)
    if args.json:
        Path(args.json).write_text(text + "\n", encoding="utf-8")
