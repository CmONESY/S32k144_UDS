"""源码入口：python app.py；--simulate 仅选择离线模式，不自动发报文。"""
import argparse
import os
import sys


def main():
    parser = argparse.ArgumentParser(description="S32K144 UDS 诊断台")
    parser.add_argument("--simulate", action="store_true", help="启动时选择模拟 ECU")
    parser.add_argument("--smoke-test", metavar="DIRECTORY", help="离线界面验收，保存截图和结果后退出")
    args = parser.parse_args()
    if args.smoke_test:
        os.environ["QT_QPA_PLATFORM"] = "offscreen"
    from PySide6.QtGui import QFont, QFontDatabase
    from PySide6.QtWidgets import QApplication
    from uds_console.ui import MainWindow
    app = QApplication(sys.argv[:1])
    if args.smoke_test:
        # Windows 的 offscreen 插件不枚举系统字体，验收截图需显式加载。
        # 正常桌面启动使用原生字体库；不复制或安装系统字体。
        from pathlib import Path
        for filename in ("msyh.ttc", "msyhbd.ttc", "segoeui.ttf", "consola.ttf"):
            path = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / filename
            if path.is_file():
                QFontDatabase.addApplicationFont(str(path))
    app.setFont(QFont("Microsoft YaHei UI", 10))
    app.setStyle("Fusion")
    settings = None
    if args.smoke_test:
        # 验收只读写测试目录中的收藏，不碰用户自己的常用指令。
        from PySide6.QtCore import QSettings
        settings = QSettings(str(Path(args.smoke_test).resolve() / "test.ini"), QSettings.Format.IniFormat)
        settings.clear()
    window = MainWindow(args.simulate or bool(args.smoke_test), settings)
    window.show()
    if args.smoke_test:
        from uds_console.smoke import run_gui_smoke
        window.smoke_runner = run_gui_smoke(app, window, args.smoke_test)
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
