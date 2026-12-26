"""离线 ECU 模拟器：仅用于软件演示，不能代替实板验证。"""
from collections import deque
import time

from .can_backend import CanError
from .protocol import CanFrame, REQUEST_ID, RESPONSE_ID, calculate_key
from .protocol import decode_single_frame, encode_single_frame


class SimulatedBackend:
    def __init__(self, clock=time.monotonic):
        self.clock = clock
        self.opened = False
        self.pending = deque()
        self.session = 1
        self.unlocked = False
        self.seed = None
        self.last_request = 0.0
        self.sequence = 0
        self.failures = 0
        self.delay_until = 0.0

    def connect(self) -> str:
        self.opened = True
        return "模拟 ECU · 不连接真实 CAN 设备"

    def disconnect(self) -> None:
        self.opened = False
        self.pending.clear()

    def _poll(self):
        now = self.clock()
        if self.session != 1 and now - self.last_request >= 60:
            self.session, self.unlocked, self.seed = 1, False, None
        if self.delay_until and now >= self.delay_until:
            self.delay_until, self.failures = 0.0, 0

    def send_frame(self, frame: CanFrame) -> None:
        if not self.opened:
            raise CanError("模拟设备未连接")
        if frame.arbitration_id != REQUEST_ID or frame.extended or frame.remote:
            return
        self._poll()
        request = decode_single_frame(frame.data)
        self.last_request = self.clock()
        sid = request[0]

        def negative(nrc):
            return bytes([0x7F, sid, nrc])

        if sid == 0x10:
            if len(request) != 2:
                response = negative(0x13)
            elif request[1] & 0x7F not in (1, 2):
                response = negative(0x12)
            else:
                self.session = request[1] & 0x7F
                self.unlocked, self.seed = False, None
                if request[1] & 0x80:
                    return
                response = bytes([0x50, self.session, 0, 0x32, 1, 0xF4])
        elif sid == 0x3E:
            # 对齐 App A 的 tester_present()，Boot 当前不支持该服务。
            if len(request) != 2:
                response = negative(0x13)
            elif request[1] & 0x7F:
                response = negative(0x12)
            elif request[1] & 0x80:
                return
            else:
                response = b"\x7E\x00"
        elif sid == 0x27:
            if len(request) < 2:
                response = negative(0x13)
            elif request[1] not in (1, 2):
                response = negative(0x12)
            elif len(request) != (2 if request[1] == 1 else 6):
                response = negative(0x13)
            elif self.session != 2:
                response = negative(0x7F)
            elif self.delay_until:
                response = negative(0x37)
            elif request[1] == 1:
                if not self.unlocked and self.seed is None:
                    self.sequence += 1
                    self.seed = (0x12345678 + self.sequence - 1) & 0xFFFFFFFF or 1
                seed = 0 if self.unlocked else self.seed
                response = b"\x67\x01" + seed.to_bytes(4, "big")
            elif self.seed is None:
                response = negative(0x24)
            else:
                correct = int.from_bytes(request[2:], "big") == calculate_key(self.seed)
                self.seed = None
                if correct:
                    self.unlocked, self.failures = True, 0
                    response = b"\x67\x02"
                else:
                    self.failures += 1
                    if self.failures >= 3:
                        self.delay_until = self.clock() + 10
                    response = negative(0x36 if self.failures >= 3 else 0x35)
        else:
            response = negative(0x11)
        self.pending.append(CanFrame(RESPONSE_ID, encode_single_frame(response)))

    def receive_frames(self, timeout_ms: int = 20) -> list[CanFrame]:
        if not self.opened:
            raise CanError("模拟设备未连接")
        if self.pending:
            frames = list(self.pending)
            self.pending.clear()
            return frames
        time.sleep(max(0, timeout_ms) / 1000)
        return []
