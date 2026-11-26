"""UDS 与 ISO-TP 单帧：这里不依赖 Qt 或厂家 DLL，便于单独学习和测试。"""
from dataclasses import dataclass

REQUEST_ID = 0x7E0
RESPONSE_ID = 0x7E8
S3_SECONDS = 60.0
KEY_XOR = 0xA5C35A7E


@dataclass(frozen=True)
class CanFrame:
    arbitration_id: int
    data: bytes
    extended: bool = False
    remote: bool = False


class ProtocolError(ValueError):
    pass


NRC_NAMES = {
    0x11: "不支持的服务", 0x12: "不支持的子功能", 0x13: "请求长度错误",
    0x24: "请求顺序错误，请重新请求 Seed", 0x35: "Key 错误，请重新请求 Seed",
    0x36: "错误次数达到上限，需等待 10 秒", 0x37: "安全等待期尚未结束",
    0x7F: "当前会话不支持该服务，请先进入编程模式",
}


class NegativeResponse(ProtocolError):
    def __init__(self, sid: int, nrc: int):
        self.sid, self.nrc = sid, nrc
        super().__init__(f"否定响应 7F {sid:02X} {nrc:02X}：{NRC_NAMES.get(nrc, '未知 NRC')}")


def hex_bytes(data: bytes) -> str:
    return data.hex(" ").upper()


def encode_single_frame(payload: bytes) -> bytes:
    """完整 UDS → 长度字节 + UDS + 补零，一帧固定 8 字节。"""
    if not 1 <= len(payload) <= 7:
        raise ProtocolError("本版仅支持 1～7 字节 UDS 单帧，不支持多帧")
    return bytes([len(payload)]) + payload + bytes(7 - len(payload))


def decode_single_frame(data: bytes) -> bytes:
    if not data or len(data) > 8:
        raise ProtocolError("CAN 数据长度必须为 1～8 字节")
    if data[0] >> 4:
        raise ProtocolError("收到多帧或流控帧，本版仅支持 ISO-TP 单帧")
    length = data[0] & 0x0F
    if not 1 <= length <= 7 or length + 1 > len(data):
        raise ProtocolError("ISO-TP 单帧长度字段无效")
    return data[1:length + 1]


def calculate_key(seed: int) -> int:
    if not 0 <= seed <= 0xFFFFFFFF:
        raise ProtocolError("Seed 必须为 32 位无符号数")
    return seed ^ KEY_XOR


def validate_response(request: bytes, payload: bytes) -> bool:
    """返回 False 表示不属于本次请求；匹配的否定响应抛出带 NRC 的异常。"""
    if not payload:
        raise ProtocolError("空 UDS 响应")
    if payload[0] == 0x7F:
        if len(payload) != 3:
            raise ProtocolError("否定响应长度必须为 3")
        if payload[1] != request[0]:
            return False
        raise NegativeResponse(payload[1], payload[2])
    if len(payload) < 2 or payload[:2] != bytes([request[0] + 0x40, request[1]]):
        return False
    expected = 6 if request[0] == 0x10 or request[1] == 1 else 2
    if len(payload) != expected:
        raise ProtocolError(f"响应长度错误，预期 {expected} 字节")
    return True


def describe(payload: bytes) -> str:
    if len(payload) == 3 and payload[0] == 0x7F:
        return NRC_NAMES.get(payload[2], f"未知 NRC {payload[2]:02X}")
    labels = {
        b"\x10\x01": "请求返回默认会话", b"\x10\x02": "请求进入编程模式",
        b"\x27\x01": "请求 Seed", b"\x27\x02": "提交 Key",
        b"\x50\x01": "已返回默认会话", b"\x50\x02": "已进入编程模式",
        b"\x67\x01": "收到 Seed", b"\x67\x02": "安全解锁成功",
    }
    return labels.get(payload[:2], "未识别的 UDS 消息")
