# 厂家 DLL 来源

本机 DLL 从用户确认的桌面归档 `CAN分析仪二次开发示例源代码20250326.rar` 中提取：

`C#_Example/C#_Example(VS2019)/WindowsApplication1/bin/x64/Debug/ControlCAN.dll`

- PE 架构：AMD64 / x64。
- SHA-256：`6d151f92217983c39a6690ded76b41f86ebad7570bcc27fc9d13f7141425b1e3`。
- 接口：VCI_OpenDevice、VCI_InitCAN、VCI_StartCAN、VCI_Transmit、VCI_Receive 等。
- 设备类型：USB-CAN2=4、USB-CAN1=3，界面 CAN1 对应 API 索引 0。
- 500 kbit/s：Timing0=00、Timing1=1C，正常模式 Mode=0。

DLL 原版权归厂家。仅随本用户本地软件提供，不自动下载安装系统 USB 驱动。
设备驱动需先由厂家软件正确安装，连接本程序前关闭其他占用设备的 CAN 软件。
版本库默认忽略 DLL。重建时可运行：

```powershell
.\.venv\Scripts\python.exe tools/prepare_driver.py 'C:\Users\Administrator\Desktop\CAN分析仪二次开发示例源代码20250326.rar'
```
