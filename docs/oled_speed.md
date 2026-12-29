# Boot 与 App A 的 OLED 和模拟车速

## 硬件与数据

JS-S32K144-DEMO-0103 板卡资料中的 .30 电路图、.40 布局图及厂家 ADC 例程对应以下接线。

| 板上标识 | S32K144 引脚 | 用途 |
|---|---|---|
| ADC1 旋钮，经 SW-BM3 的 ADC0-2 | PTA6 / ADC0_SE2 | 模拟车速输入 |
| OLED SDA | PTA2 / LPI2C0_SDA | 数据 |
| OLED SCL | PTA3 / LPI2C0_SCL | 时钟 |

断电后按丝印把 ADC0-2 拨到 ON。保留已点亮屏幕时的 I²C 拨码和接线，确认扩展排针 A6 没有接别的信号源。ADC1 是板上左侧旋钮的名称。旋钮与 MCU 的 ADC0 通道 2 相连。若板卡版本不同，请按实际原理图核对。

两套固件独立初始化 ADC0 和 SSD1306。主循环中的 `speed_adc_poll()` 每隔 20 ms 启动一次转换，硬件平均 16 次。用 `(raw * 240 + 2047) / 4095` 将 12 位读数换成模拟 km/h。读数 0、2048、4095 分别对应 0、120、240。旋钮的机械中点和两端可能有偏差。这个值只供演示。

屏幕按页异步刷新。第一行取决于当前镜像，第二、三行来自各自的 UDS 状态，第四行是本帧开始时的车速。ADC 超时显示 `--- KM/H`。输入悬空也可能完成转换，软件无法仅凭完成标志判断拨码是否接通。

## 构建与验证

在 Test 工程目录下，以下命令只做本机测试和构建。APPA 工程与 Test 同级。

```powershell
& .\tools\test_speed_display.ps1
& .\tools\build_learning.ps1 -Target Boot
& .\tools\build_appa_diag.ps1
```

| 命令行产物 | 本版 HEX 数据范围，含首尾 | 按 4 KiB 扇区覆盖的范围，含首尾 |
|---|---|---|
| `build_can/Test.hex` | 0x00000000–0x0000690B | 0x00000000–0x00006FFF |
| `build_appa_diag/APPA.hex` | 0x00008000–0x0000E24F | 0x00008000–0x0000EFFF |

范围仅针对本次命令行构建。两份镜像会分别更新旧 Boot 与旧 App A。先保留原镜像，核对烧录器实际擦除选项，避免整片擦除。重新编译后以新文件和烧录器日志为准。这里没有执行硬件下载。

S32DS 的两个 Debug_FLASH 启动配置使用各自的 `Debug_FLASH/*.elf`。外部修改后刷新两个工程，必要时关闭再打开 APPA 工程让 IDE 重读 .cproject，Clean 后重新 Build。不要选 FlashRamTest_Segger。

## 实板记录

1. 两份镜像都就位后复位，从 Boot 启动。拍到 BOOT、DEFAULT、LOCKED 和速度。
2. 发送 10 02，执行 27 01 和正确的 27 02。核对 67 02 后，拍到 PROGRAM、UNLOCKED 和速度。
3. 保持旋钮位置，按下并松开 KEY1。检查短暂熄屏后是否出现 APP A、DEFAULT、LOCKED，黄灯是否持续翻转。两套程序独立采样，读数应接近。
4. 转动 ADC1 旋钮，观察车速随之改变。拍一张不同读数的 App A 画面。若需证明通信接管，可同时记录 3E 00 在 Boot 的 7F 3E 11 与在 App A 的 7E 00。

调试观察量为 `g_adc_raw`、`g_speed_valid`、`g_speed_kmh`、`g_oled_frames` 和 `g_oled_status`。运行 Boot 时加载 Boot 符号，运行 App A 时使用 App A 符号。两个程序中同名变量的 RAM 地址可能不同。

## KEY2 拍照演示版

运行 `& .\tools\build_learning.ps1 -Target PhotoDemo` 会单独生成 `outputs/boot_photo/BootPhoto.hex` 和同名 ELF。只有这个构建启用 `BOOT_PHOTO_DEMO=1`。S32DS 普通 Debug_FLASH 构建仍显示实时状态。使用调试器时，另选 BootPhoto.elf，确认下载文件和符号文件一致。

本次 BootPhoto.hex 的数据范围为 `0x00000000–0x00006907`。按 4 KiB 扇区擦除将覆盖 `0x00000000–0x00006FFF`。保留原 Boot 镜像，只更新 Boot 所需扇区，禁止整片擦除。App A 无需重烧。

断电检查按键拨码组中 KEY2 对应的小开关朝 ON。上电后直接拍第一屏，无需上位机。短按 KEY2 再松开，每次等约半秒让 OLED 刷新完成。四屏循环，不自动翻页。

| 操作 | 第一行 | 会话 | 权限 | 预设车速 |
|---|---|---|---|---|
| 上电或复位 | BOOT DEMO | DEFAULT | LOCKED | 82 KM/H |
| 按一次 | BOOT DEMO | PROGRAM | UNLOCKED | 54 KM/H |
| 再按一次 | APP A DEMO | DEFAULT | LOCKED | 54 KM/H |
| 再按一次 | APP A DEMO | DEFAULT | LOCKED | 120 KM/H |

KEY2 只选择预设字符串。实板运行的仍是 Boot，真实 CAN 诊断和 LED 按原程序工作。KEY1 仍会尝试真实跳转，跳转后复位可回到 Boot。完成拍照后换回普通 Boot 固件。

报告中的图注可写为“KEY2 切换的 OLED 预设界面演示”。真实解锁、应用接管、ADC 采样需要用正常固件另行验证。
