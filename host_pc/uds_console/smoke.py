"""用真实 Qt 按钮驱动离线验收；EXE 也可运行同一检查，不连接硬件。"""
import json
from pathlib import Path
import time

from PySide6.QtCore import QTimer


def run_gui_smoke(app, window, directory):
    target = Path(directory).resolve()
    target.mkdir(parents=True, exist_ok=True)
    timer = QTimer(window)
    timer.setInterval(80)
    started = time.monotonic()
    stage = 0

    def finish(ok, detail):
        timer.stop()
        report = {"passed": ok, "detail": detail, "mode": "simulated",
                  "can_tx": [e.data for e in window.entries if e.direction == "TX"],
                  "can_rx": [e.data for e in window.entries if e.direction == "RX"],
                  "session": window.state.session, "unlocked": window.state.unlocked}
        (target / "gui_result.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
        window.export_logs(target / "gui_log.csv")
        window.close()
        app.exit(0 if ok else 1)

    def step():
        nonlocal stage
        try:
            if time.monotonic() - started > 15:
                raise AssertionError(f"界面验收超时，阶段 {stage}：{window.feedback.text()}")
            if window.busy:
                return
            if stage == 0:
                assert not window.action_buttons["program"].isEnabled()
                window.command.setText("3e00")
                assert not window.send_button.isEnabled()
                assert "02 3E 00 00 00 00 00 00" in window.preview.text()
                window.command.clear()
                window.grab().save(str(target / "initial.png"))
                window.connect_button.click()
                stage = 1
            elif stage == 1 and window.connected:
                assert not any(e.direction == "TX" for e in window.entries), "连接不应自动发报文"
                assert not window.action_buttons["key"].isEnabled()
                window.action_buttons["program"].click()
                window.action_buttons["program"].click()  # 第二次点击应被忙碌状态拦截。
                stage = 2
            elif stage == 2 and window.state.session == 2:
                window.action_buttons["seed"].click()
                stage = 3
            elif stage == 3 and window.state.seed is not None:
                assert window.key_label.text() == "B7F70C06"
                window.action_buttons["key"].click()
                stage = 4
            elif stage == 4 and window.state.unlocked:
                assert not window.action_buttons["key"].isEnabled()
                window.grab().save(str(target / "unlocked.png"))
                window.resize(1000, 760)
                stage = 5
            elif stage == 5:
                for button, helper in zip(window.action_buttons.values(), window.step_helpers):
                    assert button.geometry().bottom() < helper.geometry().top(), "小窗口按钮与说明重叠"
                window.grab().save(str(target / "compact.png"))
                window.resize(1240, 880)
                window.default_button.click()
                stage = 6
            elif stage == 6 and window.state.session == 1:
                assert window.state.unlocked is False
                tx = [e.data for e in window.entries if e.direction == "TX"]
                assert tx == ["02 10 02 00 00 00 00 00", "02 27 01 00 00 00 00 00",
                              "06 27 02 B7 F7 0C 06 00", "02 10 01 00 00 00 00 00"]
                window.grab().save(str(target / "default.png"))
                window.command.setText("3E 0")
                assert not window.send_button.isEnabled()
                window.command.setText("02 3E 00 00 00 00 00 00")
                assert not window.send_button.isEnabled()
                window.command.setText("0x22, 0xf1, 0x89")
                window.favorite_button.click()
                assert window.settings.value("commands") == "22 F1 89"
                window.command.clear()
                window.presets.activated.emit(1)
                assert window.command.text() == "22 F1 89"
                window.favorite_button.click()
                assert not window.favorites
                window.presets.activated.emit(1)
                assert window.command.text() == "3E 00"
                assert len([e for e in window.entries if e.direction == "TX"]) == 4
                window.send_button.click()
                window.send_button.click()
                stage = 7
            elif stage == 7:
                assert "7E 00" in window.feedback.text(), window.feedback.text()
                assert window.state.unlocked is False
                assert [e.data for e in window.entries if e.direction == "TX"][4:] == ["02 3E 00 00 00 00 00 00"]
                window.grab().save(str(target / "manual.png"))
                window.command.setText("22f189")
                window.send_button.click()
                stage = 8
            elif stage == 8:
                assert "7F 22 11" in window.feedback.text(), window.feedback.text()
                window.grab().save(str(target / "negative.png"))
                window.command.setText("3E 80")
                window.send_button.click()
                stage = 9
            elif stage == 9:
                assert "未确认" in window.feedback.text(), window.feedback.text()
                assert [e.uds for e in window.entries if e.direction == "TX"][4:] == ["3E 00", "22 F1 89", "3E 80"]
                assert [e.uds for e in window.entries if e.direction == "RX"][4:] == ["7E 00", "7F 22 11"]
                window.connect_button.click()
                stage = 10
            elif stage == 10 and not window.connected:
                assert window.state.session is None
                assert not window.send_button.isEnabled()
                finish(True, "原快捷按钮、自定义 UDS、输入校验、收藏、肯定/否定响应、抑制响应和连点防护通过")
        except Exception as exc:
            finish(False, str(exc))

    timer.timeout.connect(step)
    timer.start()
    return timer
