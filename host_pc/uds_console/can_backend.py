"""厂家 ControlCAN 接口。所有调用由同一个工作线程串行执行。"""
import ctypes as ct
from dataclasses import dataclass
from pathlib import Path
import struct
import sys
import time
from typing import Protocol

from .protocol import CanFrame


class CanError(RuntimeError):
    pass


@dataclass(frozen=True)
class ConnectionConfig:
    simulated: bool = True
    device_type: int = 4       # 厂家示例：USBCAN2=4，USBCAN1=3。
    device_index: int = 0
    channel: int = 0           # 界面 CAN1 对应底层索引 0。
    bitrate: int = 500000


class CanBackend(Protocol):
    def connect(self) -> str: ...
    def disconnect(self) -> None: ...
    def send_frame(self, frame: CanFrame) -> None: ...
    def receive_frames(self, timeout_ms: int = 20) -> list[CanFrame]: ...


class VciCanObject(ct.Structure):
    # 对照厂家 VCI_CAN_OBJ，Windows DWORD 必须使用 uint32，不能用平台 long。
    _fields_ = [("ID", ct.c_uint32), ("TimeStamp", ct.c_uint32),
                ("TimeFlag", ct.c_uint8), ("SendType", ct.c_uint8),
                ("RemoteFlag", ct.c_uint8), ("ExternFlag", ct.c_uint8),
                ("DataLen", ct.c_uint8), ("Data", ct.c_uint8 * 8),
                ("Reserved", ct.c_uint8 * 3)]


class VciInitConfig(ct.Structure):
    _fields_ = [("AccCode", ct.c_uint32), ("AccMask", ct.c_uint32),
                ("Reserved", ct.c_uint32), ("Filter", ct.c_uint8),
                ("Timing0", ct.c_uint8), ("Timing1", ct.c_uint8), ("Mode", ct.c_uint8)]


class VciBoardInfo(ct.Structure):
    _fields_ = [("hw", ct.c_uint16), ("fw", ct.c_uint16),
                ("driver", ct.c_uint16), ("interface", ct.c_uint16),
                ("irq", ct.c_uint16), ("can_count", ct.c_uint8),
                ("serial", ct.c_char * 20), ("hardware", ct.c_char * 40),
                ("reserved", ct.c_uint8 * 8)]


def driver_path() -> Path:
    # 打包和源码都使用自己的 drivers 目录，不依赖系统 PATH 搜索不明 DLL。
    base = Path(sys._MEIPASS) if getattr(sys, "frozen", False) else Path(__file__).resolve().parents[1]
    return base / "drivers" / "ControlCAN.dll"


class ControlCanBackend:
    def __init__(self, config: ConnectionConfig, path: Path | None = None):
        self.config = config
        self.path = path or driver_path()
        self.dll = None
        self.opened = False
        self._next_health_check = 0.0
        self._dll_directory = None

    @property
    def args(self) -> tuple[int, int, int]:
        c = self.config
        return c.device_type, c.device_index, c.channel

    def _load(self):
        if sys.platform != "win32" or struct.calcsize("P") != 8:
            raise CanError("真实连接需要 Windows x64 与 64 位 Python/EXE")
        if not self.path.is_file():
            raise CanError("缺少 drivers/ControlCAN.dll，请按 README 准备厂家 x64 驱动")
        try:
            import os
            self._dll_directory = os.add_dll_directory(str(self.path.parent))
            self.dll = ct.WinDLL(str(self.path))
            u32, ptr = ct.c_uint32, ct.POINTER
            signatures = {
                "VCI_OpenDevice": [u32, u32, u32], "VCI_CloseDevice": [u32, u32],
                "VCI_InitCAN": [u32, u32, u32, ptr(VciInitConfig)],
                "VCI_StartCAN": [u32, u32, u32], "VCI_ResetCAN": [u32, u32, u32],
                "VCI_ClearBuffer": [u32, u32, u32], "VCI_GetReceiveNum": [u32, u32, u32],
                "VCI_Transmit": [u32, u32, u32, ptr(VciCanObject), u32],
                "VCI_Receive": [u32, u32, u32, ptr(VciCanObject), u32, ct.c_int32],
                "VCI_ReadBoardInfo": [u32, u32, ptr(VciBoardInfo)],
            }
            for name, argtypes in signatures.items():
                fn = getattr(self.dll, name)
                fn.argtypes, fn.restype = argtypes, u32
        except (OSError, AttributeError) as exc:
            raise CanError(f"ControlCAN 加载失败，请检查 x64 位数、依赖及设备驱动：{exc}") from exc

    def connect(self) -> str:
        self._load()
        c = self.config
        if c.bitrate != 500000:
            raise CanError("本版按已确认的 500 kbit/s 配置")
        if self.dll.VCI_OpenDevice(c.device_type, c.device_index, 0) != 1:
            raise CanError("打开设备失败：请检查 USB、厂家驱动及设备索引，并关闭其他 CAN 软件")
        self.opened = True
        try:
            # 厂家 SJA1000 位时序表：500k -> Timing0=00, Timing1=1C。
            init = VciInitConfig(0, 0xFFFFFFFF, 0, 1, 0x00, 0x1C, 0)
            if self.dll.VCI_InitCAN(*self.args, ct.byref(init)) != 1:
                raise CanError("CAN 初始化失败")
            if self.dll.VCI_ClearBuffer(*self.args) != 1:
                raise CanError("清理接收缓冲失败")
            if self.dll.VCI_StartCAN(*self.args) != 1:
                raise CanError("启动 CAN 通道失败")
            info = self._read_info()
            if c.channel >= info.can_count:
                raise CanError("所选 CAN 通道超出设备支持范围")
            hardware = bytes(info.hardware).decode("ascii", errors="replace").strip("\x00")
            return f"{hardware or 'USB-CAN'} · CAN{c.channel + 1} · 500 kbit/s"
        except Exception:
            self.disconnect()
            raise

    def _read_info(self) -> VciBoardInfo:
        info = VciBoardInfo()
        if self.dll.VCI_ReadBoardInfo(*self.args[:2], ct.byref(info)) != 1:
            raise CanError("无法读取设备信息，设备可能已断开")
        self._next_health_check = time.monotonic() + 2.0
        return info

    def disconnect(self) -> None:
        if self.opened:
            try:
                self.dll.VCI_ResetCAN(*self.args)
            finally:
                self.dll.VCI_CloseDevice(*self.args[:2])
                self.opened = False

    def send_frame(self, frame: CanFrame) -> None:
        if not self.opened:
            raise CanError("设备未连接")
        if not 0 <= frame.arbitration_id <= 0x7FF or len(frame.data) > 8:
            raise CanError("只允许经典 CAN 标准帧")
        obj = VciCanObject()
        obj.ID, obj.DataLen = frame.arbitration_id, len(frame.data)
        obj.SendType = 1  # 单次发送，避免无 ACK 时由硬件无限重发。
        obj.Data[:len(frame.data)] = frame.data
        if self.dll.VCI_Transmit(*self.args, ct.byref(obj), 1) != 1:
            raise CanError("CAN 发送失败，请检查通道、USB 和总线状态")

    def receive_frames(self, timeout_ms: int = 20) -> list[CanFrame]:
        if not self.opened:
            raise CanError("设备未连接")
        if time.monotonic() >= self._next_health_check:
            self._read_info()
        count = self.dll.VCI_GetReceiveNum(*self.args)
        if count == 0xFFFFFFFF:
            raise CanError("读取接收队列失败")
        if count == 0:
            time.sleep(max(0, timeout_ms) / 1000)
            return []
        buffer = (VciCanObject * min(count, 256))()
        received = self.dll.VCI_Receive(*self.args, buffer, len(buffer), 0)
        if received == 0xFFFFFFFF or received > len(buffer):
            raise CanError("接收 CAN 帧失败")
        return [CanFrame(obj.ID, bytes(obj.Data[:obj.DataLen]), bool(obj.ExternFlag),
                         bool(obj.RemoteFlag)) for obj in buffer[:received] if obj.DataLen <= 8]
