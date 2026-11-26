"""只打开/读取设备信息，不发送诊断报文，不操作 Flash。"""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from uds_console.can_backend import ControlCanBackend, ConnectionConfig

backend = ControlCanBackend(ConnectionConfig(simulated=False))
report = {"dll_loaded": False, "device_opened": False, "real_uds_verified": False}
try:
    backend._load()
    report["dll_loaded"] = True
    report["detail"] = backend.connect()
    report["device_opened"] = True
except Exception as exc:
    report["detail"] = str(exc)
finally:
    backend.disconnect()
target = Path(__file__).resolve().parents[1] / "artifacts" / "adapter_probe.json"
target.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
print(json.dumps(report))
