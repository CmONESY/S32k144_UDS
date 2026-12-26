"""中文台架界面。业务不放进按钮回调，便于沿调用链学习。"""
import csv
import math
from pathlib import Path
import time

from PySide6.QtCore import Qt, QTimer, QSettings
from PySide6.QtGui import QColor, QKeySequence, QShortcut
from PySide6.QtWidgets import (QComboBox, QFileDialog, QFrame,
    QGridLayout, QHBoxLayout, QHeaderView, QLabel, QLayout, QLineEdit, QMainWindow, QPushButton,
    QScrollArea, QSpinBox, QTableWidget, QTableWidgetItem, QVBoxLayout, QWidget)

from .can_backend import ConnectionConfig
from .client import DiagnosticState
from .protocol import (REQUEST_ID, S3_SECONDS, ProtocolError, calculate_key,
                       encode_single_frame, hex_bytes, parse_request)
from .worker import DiagnosticWorker

STYLE = """
QMainWindow, QWidget#root { background: #F3F6FB; color: #1E293B; }
QWidget { font-family: 'Microsoft YaHei UI', 'Segoe UI'; font-size: 13px; }
QLabel { color: #1E293B; background: transparent; }
QLabel#eyebrow { color: #2563EB; font-size: 11px; font-weight: 700; }
QLabel#title { font-size: 26px; font-weight: 700; }
QLabel#subtitle, QLabel#muted { color: #64748B; }
QLabel#section { font-size: 15px; font-weight: 700; }
QLabel#value { font-size: 20px; font-weight: 600; }
QLabel#mono { font-family: Consolas; font-size: 16px; font-weight: 600; }
QLabel#badge { background: #E8EFFC; color: #1D4ED8; padding: 7px 12px; border-radius: 12px; }
QFrame#panel { background: white; border: 1px solid #DFE6F0; border-radius: 10px; }
QPushButton { background: #FFFFFF; color: #334155; border: 1px solid #CBD5E1;
    border-radius: 6px; min-height: 34px; padding: 4px 14px; font-weight: 600; }
QPushButton:hover { background: #EFF6FF; border-color: #2563EB; }
QPushButton:focus { border: 2px solid #2563EB; }
QPushButton#primary { background: #2563EB; color: white; border-color: #2563EB; }
QPushButton#primary:hover { background: #1D4ED8; }
QPushButton:disabled { color: #94A3B8; background: #F1F5F9; border-color: #E2E8F0; }
QComboBox, QSpinBox, QLineEdit { background: white; color: #1E293B; border: 1px solid #CBD5E1;
    border-radius: 5px; min-height: 30px; padding: 3px 9px; }
QComboBox:focus, QSpinBox:focus, QLineEdit:focus { border-color: #2563EB; }
QLineEdit { font-family: Consolas, 'Microsoft YaHei UI'; font-size: 15px; }
QLabel#preview { color: #475569; font-family: Consolas, 'Microsoft YaHei UI'; font-size: 13px; }
QTableWidget { background: white; color: #334155; border: 0; gridline-color: #EEF2F6;
    selection-background-color: #DBEAFE; selection-color: #1E293B; font-family: Consolas; font-size: 12px; }
QHeaderView::section { background: #F8FAFC; color: #64748B; border: 0;
    border-bottom: 1px solid #E2E8F0; padding: 9px 8px; font-size: 12px; }
QLabel#feedback { background: #EFF6FF; color: #1D4ED8; border-radius: 6px; padding: 10px 12px; }
"""


def label(text, name=None):
    widget = QLabel(text)
    if name:
        widget.setObjectName(name)
    return widget


def panel():
    frame = QFrame()
    frame.setObjectName("panel")
    layout = QVBoxLayout(frame)
    layout.setContentsMargins(18, 11, 18, 11)
    layout.setSpacing(8)
    layout.setSizeConstraint(QLayout.SizeConstraint.SetMinimumSize)
    return frame, layout


class MainWindow(QMainWindow):
    def __init__(self, simulated=False, settings=None):
        super().__init__()
        self.setWindowTitle("S32K144 · UDS 诊断台")
        self.resize(1240, 880)
        self.setMinimumSize(1000, 760)
        self.connected = False
        self.busy = False
        self.state = DiagnosticState()
        self.entries = []
        self.settings = settings if settings is not None else QSettings(
            QSettings.Format.IniFormat, QSettings.Scope.UserScope, "S32K144", "UDSConsole")
        self.favorites = []
        for text in self.settings.value("commands", "", type=str).splitlines():
            try:
                self.favorites.append(parse_request(text))
            except ProtocolError:
                continue  # 忽略手工编辑过的无效收藏，不影响连接。
        self.custom_payload = None
        self.worker = DiagnosticWorker(self)
        self._build(simulated)
        self.setStyleSheet(STYLE)
        self.worker.log_entry.connect(self._append_log)
        self.worker.state_changed.connect(self._state_changed)
        self.worker.connection_changed.connect(self._connection_changed)
        self.worker.busy_changed.connect(self._busy_changed)
        self.worker.result.connect(self._result)
        self.worker.start()
        self.timer = QTimer(self)
        self.timer.timeout.connect(self._refresh)
        self.timer.start(200)
        self._refresh()

    def _build(self, simulated):
        root = QWidget()
        root.setObjectName("root")
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.Shape.NoFrame)
        scroll.setWidget(root)
        self.setCentralWidget(scroll)
        layout = QVBoxLayout(root)
        layout.setSizeConstraint(QLayout.SizeConstraint.SetMinimumSize)
        layout.setContentsMargins(22, 14, 22, 12)
        layout.setSpacing(10)
        top = QHBoxLayout()
        titles = QVBoxLayout()
        titles.addWidget(label("S32K144  /  BOOTLOADER LAB", "eyebrow"))
        titles.addWidget(label("UDS 诊断台", "title"))
        top.addLayout(titles)
        top.addStretch()
        self.connection_badge = label("设备未连接", "badge")
        top.addWidget(self.connection_badge)
        layout.addLayout(top)

        frame, box = panel()
        heading = QHBoxLayout()
        heading.addWidget(label("01   连接配置", "section"))
        heading.addStretch()
        heading.addWidget(label("经典 CAN  ·  11 位标准帧  ·  请求 7E0 → 响应 7E8", "muted"))
        box.addLayout(heading)
        grid = QGridLayout()
        grid.setHorizontalSpacing(12)
        self.mode = QComboBox()
        self.mode.addItems(["真实设备 · ControlCAN", "模拟 ECU · 离线演示"])
        self.mode.setCurrentIndex(1 if simulated else 0)
        self.mode.setMinimumWidth(220)
        self.device = QComboBox()
        self.device.addItem("USB-CAN2", 4)
        self.device.addItem("USB-CAN1", 3)
        self.device_index = QSpinBox()
        self.device_index.setRange(0, 15)
        self.channel = QComboBox()
        self.channel.addItems(["CAN1（索引 0）", "CAN2（索引 1）"])
        self.bitrate = QComboBox()
        self.bitrate.addItem("500 kbit/s")
        self.config_widgets = [self.mode, self.device, self.device_index, self.channel, self.bitrate]
        for col, (text, widget) in enumerate(zip(
                ["运行模式", "设备类型", "设备索引", "CAN 通道", "波特率"], self.config_widgets)):
            caption = label(text, "muted")
            caption.setBuddy(widget)
            widget.setAccessibleName(text)
            grid.addWidget(caption, 0, col)
            grid.addWidget(widget, 1, col)
        self.connect_button = QPushButton("连接设备")
        self.connect_button.setObjectName("primary")
        self.connect_button.clicked.connect(self._toggle_connection)
        grid.addWidget(self.connect_button, 1, 5)
        box.addLayout(grid)
        layout.addWidget(frame)

        frame, box = panel()
        row = QHBoxLayout()
        row.addWidget(label("02   ECU 状态", "section"))
        row.addStretch()
        self.s3_label = label("S3  —", "muted")
        row.addWidget(self.s3_label)
        box.addLayout(row)
        grid = QGridLayout()
        self.session_label = label("未知", "value")
        self.security_label = label("未知", "value")
        self.seed_label = label("—", "mono")
        self.key_label = label("—", "mono")
        for col, (name, widget) in enumerate([
                ("会话", self.session_label), ("安全访问", self.security_label),
                ("Seed / 32 bit", self.seed_label), ("Key / XOR A5C35A7E", self.key_label)]):
            grid.addWidget(label(name, "muted"), 0, col)
            grid.addWidget(widget, 1, col)
            grid.setColumnStretch(col, 1)
        box.addLayout(grid)
        layout.addWidget(frame)

        frame, box = panel()
        row = QHBoxLayout()
        row.addWidget(label("03   诊断操作", "section"))
        row.addStretch()
        self.default_button = QPushButton("返回默认会话 · 10 01")
        self.default_button.clicked.connect(lambda: self._action("default"))
        row.addWidget(self.default_button)
        box.addLayout(row)
        steps = QHBoxLayout()
        self.action_buttons = {}
        self.step_helpers = []
        for action, title, subtitle in [
            ("program", "1   进入编程模式", "10 02  →  等待 50 02"),
            ("seed", "2   请求 Seed", "27 01  →  读取 4 字节 Seed"),
            ("key", "3   计算并提交 Key", "27 02 + Key  →  等待 67 02")]:
            column = QVBoxLayout()
            button = QPushButton(title)
            button.setObjectName("primary" if action == "program" else "")
            button.setMinimumHeight(44)
            button.clicked.connect(lambda checked=False, a=action: self._action(a))
            self.action_buttons[action] = button
            column.addWidget(button)
            helper = label(subtitle, "muted")
            helper.setAlignment(Qt.AlignmentFlag.AlignCenter)
            self.step_helpers.append(helper)
            column.addWidget(helper)
            steps.addLayout(column, 1)
        box.addLayout(steps)
        self._build_custom(box)
        self.feedback = label("先连接设备，再选择快捷操作或发送自定义指令。", "feedback")
        self.feedback.setWordWrap(True)
        box.addWidget(self.feedback)
        layout.addWidget(frame)

        frame, box = panel()
        head = QHBoxLayout()
        head.addWidget(label("04   收发记录", "section"))
        self.log_count = label("0 条", "muted")
        head.addWidget(self.log_count)
        head.addStretch()
        head.addWidget(label("保留最近 2000 条", "muted"))
        clear = QPushButton("清空")
        clear.clicked.connect(self._clear_logs)
        export = QPushButton("导出 CSV")
        export.clicked.connect(self._export_logs)
        head.addWidget(clear)
        head.addWidget(export)
        box.addLayout(head)
        self.table = QTableWidget(0, 6)
        self.table.setHorizontalHeaderLabels(["时间", "方向", "CAN ID", "CAN 数据 / ISO-TP", "UDS 数据", "中文解析"])
        self.table.setEditTriggers(QTableWidget.EditTrigger.NoEditTriggers)
        self.table.setSelectionBehavior(QTableWidget.SelectionBehavior.SelectRows)
        self.table.setAlternatingRowColors(True)
        self.table.verticalHeader().hide()
        self.table.horizontalHeader().setSectionResizeMode(QHeaderView.ResizeMode.Interactive)
        self.table.horizontalHeader().setStretchLastSection(True)
        for i, width in enumerate([105, 55, 65, 230, 180]):
            self.table.setColumnWidth(i, width)
        self.table.setMinimumHeight(150)
        box.addWidget(self.table)
        layout.addWidget(frame, 1)

    def _build_custom(self, box):
        row = QHBoxLayout()
        row.setSpacing(9)
        row.addWidget(label("自定义 UDS", "section"))
        self.presets = QComboBox()
        self.presets.setAccessibleName("常用指令，仅填入")
        self.presets.setFixedWidth(172)
        self._load_presets()
        self.presets.activated.connect(self._select_preset)
        row.addWidget(self.presets)
        self.command = QLineEdit()
        self.command.setAccessibleName("自定义 UDS 指令")
        self.command.setPlaceholderText("输入 3E 00 或 22F189，无需长度和补零")
        self.command.setClearButtonEnabled(True)
        self.command.textChanged.connect(self._preview_request)
        row.addWidget(self.command, 1)
        self.favorite_button = QPushButton("收藏")
        self.favorite_button.setMinimumWidth(92)
        self.favorite_button.clicked.connect(self._toggle_favorite)
        row.addWidget(self.favorite_button)
        self.send_button = QPushButton("发送指令")
        self.send_button.setObjectName("primary")
        self.send_button.setToolTip("发送一次（输入框内按 Enter）")
        self.send_button.clicked.connect(self._send_custom)
        row.addWidget(self.send_button)
        box.addLayout(row)
        self.preview = label("", "preview")
        box.addWidget(self.preview)
        self._preview_request("")
        for key in (Qt.Key.Key_Return, Qt.Key.Key_Enter):
            shortcut = QShortcut(QKeySequence(key), self.command)
            shortcut.setContext(Qt.ShortcutContext.WidgetShortcut)
            shortcut.setAutoRepeat(False)
            shortcut.activated.connect(self._send_custom)

    def _load_presets(self):
        self.presets.clear()
        self.presets.addItem("常用指令")
        for request in self.favorites:
            self.presets.addItem("★  " + hex_bytes(request), hex_bytes(request))
        if self.favorites:
            self.presets.insertSeparator(self.presets.count())
        for text, title in [("3E 00", "保持会话"), ("3E 80", "抑制肯定响应"),
                            ("22 F1 89", "读取版本"), ("10 03", "扩展会话")]:
            self.presets.addItem(f"{text}   {title}", text)

    def _select_preset(self, index):
        text = self.presets.itemData(index)
        self.presets.setCurrentIndex(0)
        if text:
            self.command.setText(text)  # 只填入，等待用户确认发送。
            self.command.setFocus()

    def _preview_request(self, text):
        self.custom_payload = None
        self.preview.setStyleSheet("")
        try:
            self.custom_payload = parse_request(text)
            data = hex_bytes(encode_single_frame(self.custom_payload))
            self.preview.setText(f"发送预览   {REQUEST_ID:03X}    {data}     ·     UDS {len(self.custom_payload)} 字节")
        except ProtocolError as exc:
            if text.strip():
                self.preview.setText(str(exc))
                self.preview.setStyleSheet("color: #B91C1C;")
            else:
                self.preview.setText("输入 1～7 字节十六进制数据，自动生成 CAN 单帧。选取常用指令只填入，不发送。")
        self.favorite_button.setText("取消收藏" if self.custom_payload in self.favorites else "收藏")
        self.favorite_button.setEnabled(self.custom_payload is not None)
        self.send_button.setEnabled(self.connected and not self.busy and self.custom_payload is not None)

    def _toggle_favorite(self):
        request = self.custom_payload
        if not request:
            return
        items = self.favorites.copy()
        if request in items:
            items.remove(request)
        else:
            items.insert(0, request)
        self.settings.setValue("commands", "\n".join(hex_bytes(item) for item in items))
        self.settings.sync()
        if self.settings.status() != QSettings.Status.NoError:
            self._result(False, "保存收藏失败，请检查用户配置目录是否可写")
            return
        self.favorites = items
        self._load_presets()
        self._preview_request(self.command.text())

    def _send_custom(self):
        if self.custom_payload is not None:
            self._action(self.custom_payload)

    def _toggle_connection(self):
        if self.busy:
            return
        self._busy_changed(True)
        if self.connected:
            self.worker.submit("disconnect")
        else:
            config = ConnectionConfig(self.mode.currentIndex() == 1, self.device.currentData(),
                                      self.device_index.value(), self.channel.currentIndex())
            self.worker.submit("connect", config)

    def _action(self, action):
        if not self.connected or self.busy:
            return
        self._busy_changed(True)  # 同一事件循环内立刻禁用，防止连点排入多条命令。
        self._result(True, "正在等待 ECU 响应…")
        self.worker.submit("custom" if isinstance(action, bytes) else "action", action)

    def _busy_changed(self, busy):
        self.busy = busy
        self._refresh()

    def _connection_changed(self, connected, detail):
        self.connected = connected
        self.connection_badge.setText(detail)
        self._refresh()

    def _state_changed(self, state):
        self.state = state
        self._refresh()

    def _result(self, ok, message):
        self.feedback.setText(message)
        self.feedback.setStyleSheet("color: #1D4ED8; background: #EFF6FF;" if ok else
                                   "color: #991B1B; background: #FEF2F2;")

    def _refresh(self):
        s, now = self.state, time.monotonic()
        self.session_label.setText("预计已超时" if s.expired else {1: "默认会话", 2: "编程会话"}.get(s.session, "未知"))
        self.security_label.setText("已解锁" if s.unlocked is True else "未解锁" if s.unlocked is False else "未知")
        self.seed_label.setText(f"{s.display_seed:08X}" if s.display_seed is not None else "—")
        self.key_label.setText(f"{calculate_key(s.display_seed):08X}" if s.display_seed else
                               "无需提交" if s.display_seed == 0 else "—")
        remaining = max(0, S3_SECONDS - (now - s.last_request)) if s.last_request is not None and s.session == 2 else None
        self.s3_label.setText(f"S3 预计剩余 {math.ceil(remaining)} 秒" if remaining is not None else "S3  —")
        can_send = self.connected and not self.busy
        security_ready = can_send and s.session == 2 and now >= s.delay_until
        self.action_buttons["program"].setEnabled(can_send)
        self.send_button.setEnabled(can_send and self.custom_payload is not None)
        self.default_button.setEnabled(can_send)
        self.action_buttons["seed"].setEnabled(security_ready)
        self.action_buttons["key"].setEnabled(security_ready and s.seed is not None)
        if now < s.delay_until:
            self.security_label.setText(f"等待 {math.ceil(s.delay_until - now)} 秒")
        self.connect_button.setEnabled(not self.busy)
        self.connect_button.setText("处理中…" if self.busy else "断开连接" if self.connected else "连接设备")
        for widget in self.config_widgets:
            widget.setEnabled(not self.connected and not self.busy)

    def _append_log(self, entry):
        self.entries.append(entry)
        if len(self.entries) > 2000:
            self.entries.pop(0)
            self.table.removeRow(0)
        row = self.table.rowCount()
        self.table.insertRow(row)
        values = [entry.timestamp, entry.direction, entry.can_id, entry.data, entry.uds, entry.detail]
        for col, text in enumerate(values):
            item = QTableWidgetItem(text)
            item.setToolTip(text)
            if col == 1:
                item.setForeground(QColor({"TX": "#2563EB", "RX": "#15803D"}.get(entry.direction, "#64748B")))
            self.table.setItem(row, col, item)
        self.table.scrollToBottom()
        self.log_count.setText(f"{len(self.entries)} 条")

    def _clear_logs(self):
        self.entries.clear()
        self.table.setRowCount(0)
        self.log_count.setText("0 条")

    def export_logs(self, path):
        with Path(path).open("w", encoding="utf-8-sig", newline="") as stream:
            writer = csv.writer(stream)
            writer.writerow(["时间", "方向", "CAN ID", "CAN 数据", "UDS 数据", "中文解析"])
            for e in self.entries:
                writer.writerow([e.timestamp, e.direction, e.can_id, e.data, e.uds, e.detail])

    def _export_logs(self):
        path, _ = QFileDialog.getSaveFileName(self, "导出当前日志", "uds_log.csv", "CSV (*.csv)")
        if path:
            try:
                self.export_logs(path)
                self._result(True, f"已导出 {len(self.entries)} 条日志：{path}")
            except OSError as exc:
                self._result(False, f"导出失败：{exc}")

    def closeEvent(self, event):
        self.timer.stop()
        self.worker.requestInterruption()
        if self.worker.wait(3000):
            event.accept()
        else:
            self._result(False, "正在等待 CAN 调用结束，请稍后再关闭")
            self.timer.start()
            event.ignore()
