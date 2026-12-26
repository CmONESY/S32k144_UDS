"""UDS 与 ISO-TP 单帧：这里不依赖 Qt 或厂家 DLL，便于单独学习和测试。"""
from dataclasses import dataclass
import re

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
    0x21: "ECU 正忙", 0x22: "执行条件不满足", 0x24: "请求顺序错误",
    0x31: "请求超出范围或不支持该标识符", 0x33: "安全访问被拒绝",
    0x35: "Key 错误，请重新请求 Seed",
    0x36: "错误次数达到上限，需等待 10 秒", 0x37: "安全等待期尚未结束",
    0x70: "不接受下载或上传", 0x72: "编程失败", 0x73: "数据块序号错误",
    0x78: "ECU 处理中，尚无最终结果", 0x7E: "当前会话不支持该子功能",
    0x7F: "当前会话不支持该服务",
}


class NegativeResponse(ProtocolError):
    def __init__(self, sid: int, nrc: int):
        self.sid, self.nrc = sid, nrc
        super().__init__(f"否定响应 7F {sid:02X} {nrc:02X}：{NRC_NAMES.get(nrc, '未知 NRC')}")


def hex_bytes(data: bytes) -> str:
    return data.hex(" ").upper()


def parse_request(text: str) -> bytes:
    """只接收 UDS 数据。每组必须包含完整字节，避免把两个半字节误拼成指令。"""
    if not text.strip():
        raise ProtocolError("请输入 UDS 指令")
    groups = re.split(r"[\s,，]+", text.strip())
    if not all(re.fullmatch(r"(?:0[xX])?(?:[0-9a-fA-F]{2})+", group) for group in groups):
        raise ProtocolError("每字节用两位十六进制数，例如 3E 00")
    payload = bytes.fromhex("".join(group[2:] if group[:2].lower() == "0x" else group
                                    for group in groups))
    if len(payload) > 7:
        raise ProtocolError("最多 7 字节，请去掉 CAN 长度和补零")
    return payload


def suppresses_positive(request: bytes) -> bool:
    # 当前 Boot / App 只在会话控制和 TesterPresent 中实现了抑制位。
    # 22 F1 89 中的 F1 是 DID 高字节，不能当作子功能。
    return request in (b"\x3e\x80", b"\x10\x81", b"\x10\x82")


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
    if not request:
        raise ProtocolError("空 UDS 请求")
    if not payload:
        raise ProtocolError("空 UDS 响应")
    if payload[0] == 0x7F:
        if len(payload) != 3:
            raise ProtocolError("否定响应长度必须为 3")
        if payload[1] != request[0]:
            return False
        raise NegativeResponse(payload[1], payload[2])
    sid = request[0]
    if payload[0] != sid + 0x40:
        return False

    # 不同服务回显的字段各不相同。例如 22 回显 DID，37 可能只有 77。
    if sid in (0x10, 0x11, 0x19, 0x27, 0x28, 0x31, 0x3E, 0x85):
        if len(request) < 2 or len(payload) < 2 or payload[1] != (request[1] & 0x7F):
            return False
    if sid in (0x22, 0x2E, 0x2F) and (len(request) < 3 or payload[1:3] != request[1:3]):
        return False
    if sid == 0x31 and (len(request) < 4 or payload[2:4] != request[2:4]):
        return False
    if sid == 0x36 and (len(request) < 2 or payload[1:2] != request[1:2]):
        return False

    # 只对本工程已约定长度的服务做严格校验，不能套用 Seed 的长度。
    expected = {0x10: 6, 0x3E: 2}.get(sid)
    if sid == 0x27:
        expected = {1: 6, 2: 2}.get(request[1])
    if expected is not None and len(payload) != expected:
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
        b"\x3E\x00": "保持会话", b"\x3E\x80": "保持会话，抑制肯定响应",
        b"\x7E\x00": "会话保持响应",
    }
    if payload[:1] in (b"\x22", b"\x62") and len(payload) >= 3:
        title = "读取" if payload[0] == 0x22 else "返回"
        return f"{title} DID {payload[1:3].hex().upper()}"
    return labels.get(payload[:2], f"UDS 服务 {payload[:1].hex().upper()}")
