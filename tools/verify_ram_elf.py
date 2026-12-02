"""核对 ELF 的加载地址和入口；只有所有 PT_LOAD 都在 SRAM 才允许作为 RAM 镜像。

只解析标准库可处理的 ELF32/ARM，不依赖 readelf 文本格式或第三方包。
该检查证明镜像布局，不证明调试器配置或实板运行已经正确。
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

SRAM_START = 0x1FFF8000
SRAM_END = 0x20007000  # 沿用工程 RAM 链接脚本，最上方 4 KiB 不使用。


def in_ram(address, size=1):
    return size >= 0 and SRAM_START <= address < SRAM_END and address + size <= SRAM_END


def inspect_ram_elf(data):
    if len(data) < 52 or data[:6] != b"\x7fELF\x01\x01":
        raise ValueError("Expected a little-endian ELF32 image")
    header = struct.unpack_from("<16sHHIIIIIHHHHHH", data)
    if header[1:3] != (2, 40):
        raise ValueError("Expected an ARM executable ELF")
    entry, phoff, phsize, phnum = header[4], header[5], header[9], header[10]
    if phsize != 32 or not phnum or phoff + phsize * phnum > len(data):
        raise ValueError("Invalid program-header table")
    segments = []
    vector_offset = None
    executable_entry = False
    for index in range(phnum):
        kind, offset, vaddr, paddr, filesz, memsz, flags, _ = struct.unpack_from(
            "<IIIIIIII", data, phoff + phsize * index)
        if kind != 1 or memsz == 0:
            continue
        if filesz > memsz or offset + filesz > len(data):
            raise ValueError("Truncated or inconsistent PT_LOAD segment")
        if not in_ram(vaddr, memsz) or not in_ram(paddr, memsz) or vaddr != paddr:
            raise ValueError(f"PT_LOAD {index} is not exclusively SRAM: VMA={vaddr:08X}, LMA={paddr:08X}")
        if vaddr <= SRAM_START and SRAM_START + 8 <= vaddr + filesz:
            vector_offset = offset + SRAM_START - vaddr
        if flags & 1 and vaddr <= (entry & ~1) < vaddr + filesz:
            executable_entry = True
        segments.append({"vma": f"0x{vaddr:08X}", "lma": f"0x{paddr:08X}",
                         "file_size": filesz, "memory_size": memsz})
    if not segments or vector_offset is None:
        raise ValueError("Missing SRAM vector table at 0x1FFF8000")
    if not entry & 1 or not executable_entry:
        raise ValueError("Entry must be a Thumb function in an executable SRAM segment")
    stack, reset = struct.unpack_from("<II", data, vector_offset)
    if not SRAM_START < stack <= SRAM_END or stack % 8:
        raise ValueError("Initial MSP must be 8-byte aligned and inside SRAM")
    if reset != entry:
        raise ValueError("Reset vector does not match the ELF entry")
    return {"ram_only": True, "entry": f"0x{entry:08X}", "initial_msp": f"0x{stack:08X}",
            "segments": segments, "sha256": hashlib.sha256(data).hexdigest()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    report = inspect_ram_elf(args.elf.read_bytes())
    rendered = json.dumps(report, indent=2)
    if args.json:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    print(rendered)


if __name__ == "__main__":
    main()
