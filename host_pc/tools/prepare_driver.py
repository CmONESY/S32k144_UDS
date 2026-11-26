"""只从用户现有厂家归档提取 x64 DLL，不安装设备驱动。"""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    result = subprocess.run(["tar", "-xOf", str(args.archive), "--include",
        "*VS2019*/WindowsApplication1/bin/x64/Debug/ControlCAN.dll"], capture_output=True, check=True)
    data = result.stdout
    if data[:2] != b"MZ":
        raise ValueError("归档中未找到预期 DLL")
    offset = struct.unpack_from("<I", data, 60)[0]
    if struct.unpack_from("<H", data, offset + 4)[0] != 0x8664:
        raise ValueError("必须使用 x64 DLL")
    target = Path(__file__).resolve().parents[1] / "drivers" / "ControlCAN.dll"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    print(target)
    print("SHA256:", hashlib.sha256(data).hexdigest())


if __name__ == "__main__":
    main()
