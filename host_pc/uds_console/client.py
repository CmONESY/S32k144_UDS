"""串行 UDS 事务和 UI 可展示的状态；不在 UI 线程等待硬件。"""
from dataclasses import dataclass
from datetime import datetime
import time

from .can_backend import CanBackend
from .protocol import (CanFrame, REQUEST_ID, RESPONSE_ID, S3_SECONDS,
    NegativeResponse, ProtocolError, calculate_key, decode_single_frame,
    describe, encode_single_frame, hex_bytes, suppresses_positive, validate_response)


@dataclass(frozen=True)
class LogEntry:
    timestamp: str
    direction: str
    can_id: str
    data: str
    uds: str
    detail: str


@dataclass
class DiagnosticState:
    session: int | None = None
    unlocked: bool | None = None
    seed: int | None = None
    display_seed: int | None = None  # 保留最近收到的 Seed 供学习；不代表可重复提交。
    last_request: float | None = None
    delay_until: float = 0.0
    expired: bool = False


class ResponseTimeout(TimeoutError):
    pass


class DiagnosticClient:
    def __init__(self, backend: CanBackend, log=lambda entry: None,
                 clock=time.monotonic, timeout=1.0):
        self.backend, self.log, self.clock = backend, log, clock
        self.timeout = timeout
        self.state = DiagnosticState()

    def system_log(self, detail):
        self.log(LogEntry(datetime.now().strftime("%H:%M:%S.%f")[:-3], "INFO", "", "", "", detail))

    def log_frame(self, direction, frame):
        payload = b""
        if frame.extended or frame.remote:
            detail = "扩展帧 / 远程帧，不参与当前诊断"
        else:
            try:
                payload = decode_single_frame(frame.data)
                detail = describe(payload)
            except ProtocolError as exc:
                detail = str(exc)
        self.log(LogEntry(datetime.now().strftime("%H:%M:%S.%f")[:-3], direction,
                          f"{frame.arbitration_id:03X}", hex_bytes(frame.data),
                          hex_bytes(payload), detail))

    def tick(self):
        s = self.state
        if s.session == 2 and s.last_request is not None and self.clock() - s.last_request >= S3_SECONDS:
            self.state = DiagnosticState(delay_until=s.delay_until, expired=True)
            self.system_log("预计 S3 已超时：会话与解锁状态需重新确认")

    def poll_idle(self):
        self.tick()
        for frame in self.backend.receive_frames(0):
            self.log_frame("RX", frame)

    def execute(self, action: str) -> str:
        self.poll_idle()  # 旧缓冲仅记日志，不当成本次响应。
        s = self.state
        if action in ("seed", "key"):
            if s.session != 2:
                raise ProtocolError("请先进入编程模式并收到肯定响应")
            if self.clock() < s.delay_until:
                raise ProtocolError("安全等待期未结束，请稍后再试")
        if action == "program":
            request = b"\x10\x02"
        elif action == "default":
            request = b"\x10\x01"
        elif action == "seed":
            request = b"\x27\x01"
        elif action == "key":
            if s.seed is None or s.seed == 0:
                raise ProtocolError("请先请求一个有效 Seed")
            key = calculate_key(s.seed)
            self.system_log(f"台架算法：{s.seed:08X} XOR A5C35A7E = {key:08X}")
            request = b"\x27\x02" + key.to_bytes(4, "big")
        else:
            raise ProtocolError("本版不支持该操作")
        return self._exchange(request)

    def send_uds(self, request: bytes) -> str:
        """手动发送原样 UDS 数据，保留测试错误长度、错误顺序等 NRC 的能力。"""
        self.poll_idle()
        return self._exchange(request)

    def _exchange(self, request: bytes) -> str:
        # 快捷按钮和手动输入共用一次收发，手动输入的 Key 不会被重新计算。
        s = self.state
        frame = CanFrame(REQUEST_ID, encode_single_frame(request))
        self.backend.send_frame(frame)
        self.log_frame("TX", frame)
        if request[:2] == b"\x27\x02":
            s.seed = None  # 一次尝试消耗 Seed，不能重复提交。
        sent_at = self.clock()
        s.last_request = sent_at
        try:
            while self.clock() < sent_at + self.timeout:
                received = self.backend.receive_frames(20)
                for incoming in received:
                    self.log_frame("RX", incoming)
                for incoming in received:
                    if incoming.arbitration_id != RESPONSE_ID or incoming.extended or incoming.remote:
                        continue
                    payload = decode_single_frame(incoming.data)
                    if not validate_response(request, payload):
                        continue
                    return self._accept(request, payload)
            if suppresses_positive(request):
                # 仍等完整响应窗口以捕获 NRC。没有响应无法证明 ECU 执行成功。
                if request[0] == 0x10:
                    self.state = DiagnosticState(delay_until=s.delay_until)
                return f"已发送 {hex_bytes(request)}，请求抑制肯定响应。未收到回复，执行结果未确认。"
            raise ResponseTimeout("等待 ECU 响应超时（1 秒）；发送不等于执行成功，请检查接线、速率和板端状态")
        except NegativeResponse as exc:
            if request[0] == 0x27:
                s.seed = None
                if exc.nrc in (0x36, 0x37):
                    s.delay_until = self.clock() + 10
                if exc.nrc == 0x7F:
                    self.state = DiagnosticState(delay_until=s.delay_until)
            raise
        except (ResponseTimeout, ProtocolError):
            self.state = DiagnosticState(delay_until=s.delay_until)
            raise

    def _accept(self, request, payload):
        s = self.state
        if request[0] == 0x10:
            s.session, s.unlocked, s.seed, s.expired = payload[1], False, None, False
            s.display_seed = None
            p2_ms = int.from_bytes(payload[2:4], "big")
            p2_star_ms = int.from_bytes(payload[4:6], "big") * 10
            return f"{describe(payload)}；ECU 声明 P2={p2_ms} ms，P2*={p2_star_ms} ms"
        if request == b"\x27\x01":
            seed = int.from_bytes(payload[2:], "big")
            s.display_seed = seed
            s.seed, s.unlocked = (seed if seed else None), seed == 0
            if seed == 0:
                return "Seed 为 00000000：ECU 已解锁，无需再次提交 Key"
            return f"Seed={seed:08X}，Key={calculate_key(seed):08X}；点击第 3 步提交"
        if request[:2] == b"\x27\x02" and len(request) == 6:
            s.unlocked = True
            return "安全解锁成功（收到 67 02）"
        if request[0] == 0x11:
            self.state = DiagnosticState()  # ECU 复位后需要重新确认会话。
        return f"收到肯定响应 {hex_bytes(payload)}  ·  {describe(payload)}"
