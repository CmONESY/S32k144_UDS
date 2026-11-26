"""用 curl 下载明确版本的官方 PyPI wheels，供本地离线安装和重建。"""
import json
from pathlib import Path
import subprocess
import tempfile

from pip._vendor.packaging.tags import sys_tags
from pip._vendor.packaging.utils import parse_wheel_filename

VERSIONS = {
    "PySide6-Essentials": "6.8.3", "shiboken6": "6.8.3",
    "pyinstaller": "6.14.2", "altgraph": "0.17.4", "packaging": "25.0",
    "pefile": "2023.2.7", "pyinstaller-hooks-contrib": "2025.5",
    "pywin32-ctypes": "0.2.3", "setuptools": "80.9.0", "pytest": "8.3.5",
    "colorama": "0.4.6", "iniconfig": "2.1.0", "pluggy": "1.5.0",
}


def main():
    target = Path(__file__).resolve().parents[1] / "artifacts" / "wheelhouse"
    target.mkdir(parents=True, exist_ok=True)
    supported = set(sys_tags())
    for name, version in VERSIONS.items():
        with tempfile.TemporaryDirectory() as tmp:
            metadata = Path(tmp) / "metadata.json"
            subprocess.run(["curl.exe", "--fail", "--silent", "--show-error", "--location",
                "--max-time", "60", f"https://pypi.org/pypi/{name}/{version}/json",
                "--output", str(metadata)], check=True)
            package = json.loads(metadata.read_bytes())
        choices = [f for f in package["urls"] if f["filename"].endswith(".whl") and
                   parse_wheel_filename(f["filename"])[3] & supported]
        if not choices:
            raise RuntimeError(f"No compatible wheel: {name}")
        choice = choices[0]
        destination = target / choice["filename"]
        if not destination.exists():
            print(f"Downloading {choice['filename']}", flush=True)
            subprocess.run(["curl.exe", "--fail", "--silent", "--show-error", "--location",
                "--max-time", "180", choice["url"], "--output", str(destination)], check=True)
        import hashlib
        if hashlib.sha256(destination.read_bytes()).hexdigest() != choice["digests"]["sha256"]:
            raise RuntimeError(f"Wheel hash mismatch: {destination.name}")
        print(f"Verified {destination.name}", flush=True)


if __name__ == "__main__":
    main()
