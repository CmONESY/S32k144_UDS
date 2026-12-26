"""工作线程独占 CAN 设备，Qt 主线程只处理用户交互。"""
from dataclasses import replace
from queue import Empty, Queue

from PySide6.QtCore import QThread, Signal

from .can_backend import CanError, ControlCanBackend
from .client import DiagnosticClient, DiagnosticState
from .simulator import SimulatedBackend


class DiagnosticWorker(QThread):
    log_entry = Signal(object)
    state_changed = Signal(object)
    connection_changed = Signal(bool, str)
    busy_changed = Signal(bool)
    result = Signal(bool, str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.commands = Queue()
        self.backend = None
        self.client = None

    def submit(self, name, value=None):
        self.commands.put((name, value))

    def _disconnect(self):
        try:
            if self.backend:
                self.backend.disconnect()
        finally:
            self.backend, self.client = None, None
            self.state_changed.emit(DiagnosticState())
            self.connection_changed.emit(False, "设备未连接")

    def run(self):
        try:
            while not self.isInterruptionRequested():
                try:
                    name, value = self.commands.get(timeout=0.05)
                except Empty:
                    try:
                        if self.client:
                            self.client.poll_idle()
                            self.state_changed.emit(replace(self.client.state))
                    except CanError as exc:
                        self.result.emit(False, str(exc))
                        self._disconnect()
                    continue
                self.busy_changed.emit(True)
                try:
                    if name == "connect":
                        self._disconnect()
                        self.backend = SimulatedBackend() if value.simulated else ControlCanBackend(value)
                        detail = self.backend.connect()
                        self.client = DiagnosticClient(self.backend, self.log_entry.emit)
                        self.client.system_log(detail)
                        self.connection_changed.emit(True, detail)
                        self.result.emit(True, "已连接，选择快捷操作或输入自定义 UDS 指令。")
                    elif name == "disconnect":
                        self._disconnect()
                        self.result.emit(True, "已断开，诊断状态已清除")
                    elif name in ("action", "custom"):
                        if not self.client:
                            raise CanError("设备未连接")
                        if name == "custom":
                            message = self.client.send_uds(value)
                        else:
                            message = self.client.execute(value)
                        self.client.system_log(message)
                        self.result.emit(True, message)
                except CanError as exc:
                    self.result.emit(False, str(exc))
                    self._disconnect()
                except Exception as exc:
                    # NRC/超时保留连接；状态由客户端更新，错误显示在界面而非吞掉。
                    if self.client:
                        self.client.system_log(str(exc))
                    self.result.emit(False, str(exc))
                finally:
                    if self.client:
                        self.state_changed.emit(replace(self.client.state))
                    self.busy_changed.emit(False)
        finally:
            self._disconnect()
