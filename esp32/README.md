# ESP32 示例：从 STM32 / S32K144 迁移来看

先看 `main/main.c`，再看 `docs/与STM32和S32K144对比.md`。

本项目使用 **ESP-IDF 5.5.5 + C + FreeRTOS**，默认目标是**经典 ESP32 DevKit / ESP32-WROOM-32**，不是 ESP32-C3、S3。它们不能共用此固件；芯片、引脚和工具链需要另行调整。

## 你能看到什么

- LED 默认每 500 ms 翻转一次，完整亮灭周期约 1 秒。
- 启动后短按 BOOT，切换 LED 翻转间隔 200 / 500 ms，串口打印按键次数。
- 每 2 秒打印一次 FreeRTOS tick 和剩余堆内存。
- LED、按键、状态输出各自运行在一个任务中，通过队列传递按键事件。

本例没有开启 Wi-Fi / 蓝牙，也没有实现 CAN；先用相同 GPIO 功能比较程序结构。

## 硬件与接线

| 功能 | 默认设置 | 说明 |
|---|---|---|
| LED | GPIO2，高电平亮 | 部分 DevKit 没有此灯，可外接 GPIO2 → 330Ω 电阻 → LED 正极，LED 负极 → GND |
| 按键 | GPIO0，低电平按下 | 通常对应板载 BOOT；外接时接 GPIO0 与 GND |
| 日志 | UART0，115200 baud | 经典 DevKit 通常通过板载 USB 转串口访问 |

GPIO0、GPIO2 涉及经典 ESP32 启动绑带。**上电/复位时不要按住 BOOT 测按键**，否则可能进入下载模式；请启动完成后短按。外接电路不要改变复位时的启动电平。GPIO 信号使用 3.3V。需要烧录时可按板卡说明操作 BOOT/EN。

引脚和 LED 极性可以通过 `menuconfig → ESP32 comparison demo` 修改；不要选择 Flash/PSRAM 占用管脚或板卡保留脚。默认仅 2MB 分区布局，避免假设所有模组都是 4MB。

## 编译

本机有 `C:\Espressif\v5.5.5\esp-idf` 和 `C:\Espressif\tools`。双击 `build.cmd`，或者在项目目录运行：

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\idf.ps1 -Action build
powershell -ExecutionPolicy Bypass -File .\tools\idf.ps1 -Action menuconfig
```

脚本支持本机 EIM 的工具目录布局。其他电脑建议先安装 ESP-IDF 5.5.x，然后在官方 ESP-IDF 终端进入项目目录：

```text
idf.py set-target esp32
idf.py menuconfig
idf.py build
idf.py -p COM5 flash monitor
```

把 COM5 换成设备管理器实际串口。退出监视器按 Ctrl+]。PowerShell 辅助脚本也可烧录和监视：

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\idf.ps1 -Action flash-monitor -Port COM5
```

编译生成 `build/esp32_compare_demo.bin`、bootloader、分区表和 ELF。`firmware/` 是交付时的固件快照；修改源码后应重新构建并使用 `idf.py flash`，避免误烧旧快照。

## 文件导航

```text
esp32/
  README.md                         从这里开始
  CMakeLists.txt                    工程入口
  sdkconfig.defaults               默认芯片/Flash/RTOS 配置
  build.cmd                        本机双击编译
  main/
    main.c                         GPIO + 3 个任务 + 队列
    CMakeLists.txt                 源文件和组件依赖
    Kconfig.projbuild              menuconfig 中的项目选项
  tools/idf.ps1                    本机编译/烧录/日志脚本
  docs/与STM32和S32K144对比.md        结合你当前工程的中文对比
  docs/验证记录.md                   实际编译结果与验证范围
  firmware/                        编译通过后导出的固件
```

本项目没有 STM32CubeMX `.ioc` 或 S32DS `.mex`：GPIO 由 C 代码初始化，SDK 配置由 Kconfig 生成。可以用 VS Code 的 ESP-IDF 扩展打开此文件夹，也可以直接用官方命令行。
