# S32K144 UDS 诊断台

本软件通过 USB-CAN 分析仪发送 UDS 单帧，与当前 S32K144 Boot 程序通信。
它是独立电脑软件，不需要改动或重新烧录板端程序。

## 双击运行

打开 `dist/S32K_UDS_Console/S32K_UDS_Console.exe`。必须保留旁边的 `_internal` 目录，
不能只复制一个 EXE。使用此打包版本不需要系统 Python。

真实连接：选择“真实设备 · ControlCAN”，USB-CAN2、设备索引 0、CAN1、500 kbit/s。
连接前关闭厂家 CAN 软件，避免同一设备被占用；确保厂家 USB 驱动已安装。
程序不会在启动或连接时自动发送诊断报文。

离线演示：选择“模拟 ECU · 离线演示”后连接。状态栏会明确显示模拟模式。
模拟成功只说明上位机逻辑可运行，不能代替板端验证。

## 第一次操作：逐步解锁

1. 点击“连接设备”，连接成功后会话显示未知，因为打开 CAN 不代表确认了 ECU 状态。
2. 点击“1 进入编程模式”：UDS 为 `10 02`，CAN 发 `7E0 : 02 10 02 00 00 00 00 00`。
   板端 TP 去掉长度字节，交给 UDS。收到 `7E8 : 06 50 02 00 32 01 F4 00` 才显示编程会话。
3. 点击“2 请求 Seed”：发送 `27 01`。收到 `67 01` 和 4 字节 Seed 后，显示 Seed 和计算出的 Key。
4. 点击“3 计算并提交 Key”：算法 `Key = Seed XOR A5C35A7E`，高字节在前。
   例如 Seed=`12345678`，Key=`B7F70C06`；发送 `06 27 02 B7 F7 0C 06 00`。
   收到 `02 67 02 00 00 00 00 00` 后才显示已解锁。
5. 点击“返回默认会话”发送 `10 01`，成功后回到默认会话并清除解锁状态。

当前工程 P2=50ms、P2*=5000ms。为了 USB 和电脑调度，上位机每条请求等待 1 秒。
60 秒 S3 从最近一次发送请求估计；超时显示“预计已超时”，需要重新确认会话。
软件不会自动保活，也不会自动重发解锁请求。

Key 错误会消耗本次 Seed，需要重新请求。三次错误后 ECU 等待 10 秒。
收到等待期 NRC 后，上位机保守等待 10 秒再允许安全访问。
Seed 为全零表示 ECU 已解锁，不允许再提交 Key。

## 日志和排查

- TX/RX 同时显示原始 CAN 帧、解封装后的 UDS 和中文解析；INFO 为本地提示。
- 只处理 7E8 的标准数据帧，其他报文只记录，不会确认本次命令成功。
- 日志保留最近 2000 条，可导出 UTF-8 CSV，在 Excel 中查看；日志含台架 Seed/Key。
- 打开失败：检查厂家驱动、USB、设备类型/索引、通道和其他软件占用。
- 超时：检查板端是否在运行、500k、CAN_H/L、收发器及终端电阻。
- 本版只支持当前四个操作的单帧；未提供手动 UDS、多帧下载、Flash 擦写或 App 跳转。

## 源码运行和打包

Python 3.11 或 3.12 x64 均可。本机使用已可运行的 Python 3.12.14 x64 创建独立 `.venv`。
Qt 仅安装 PySide6-Essentials，足够运行 Widgets 桌面界面。

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\run.ps1 -Simulate
.\test.ps1
.\build.ps1
```

学习顺序：`ui.py` 按钮 → `worker.py` 工作线程 → `client.py` 诊断事务 →
`protocol.py` 单帧封装 → `can_backend.py` 厂家 CAN 发送。
返回方向相反。`simulator.py` 是便于离线学习的模拟 ECU。

`tests/ecu_bridge.c` 可以和工程 `src/uds.c` 一起编译，在电脑上验证与实际 C UDS 状态机的兼容性。
本次已完成哪些测试、真实设备是否验证，以随附 `验证记录.md` 为准。

`test.ps1` 若找到 GCC 会自动编译 C 模型，然后运行协议测试和离线界面验收。
没有 GCC 时，C 模型互操作测试可能跳过，不影响软件运行。
打包 EXE 也支持自动离线验收：

```powershell
.\dist\S32K_UDS_Console\S32K_UDS_Console.exe --smoke-test .\artifacts\exe_gui
```

该选项强制使用模拟 ECU，保存截图、CSV 和 JSON 后退出，不连接真实硬件。
