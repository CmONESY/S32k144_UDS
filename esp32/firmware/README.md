# 固件快照

目标：经典 ESP32 / ESP32-WROOM-32，ESP-IDF 5.5.5，项目版本 1.0.0。
配置：DIO、40MHz Flash、2MB 布局；GPIO2 高电平 LED，GPIO0 低电平按键。

| 文件 | Flash 地址 | 用途 |
|---|---|---|
| bootloader.bin | 0x1000 | 二级启动程序 |
| partition-table.bin | 0x8000 | 分区表 |
| esp32_compare_demo.bin | 0x10000 | 应用程序 |
| merged.bin | 0x0 | 已合并上述三个文件，烧录时使用此起始地址 |
| esp32_compare_demo.elf | 不直接烧录 | 符号及调试信息 |
| SHA256SUMS.txt | — | 文件校验值 |

修改源码后请重新编译。此目录中的快照不会由 `build.cmd` 自动更新；日常开发使用项目根目录的 `idf.py flash` 或 `tools/idf.ps1 -Action flash-monitor -Port COM5`。

在官方 ESP-IDF 终端中，如需仅烧录此快照，进入当前 firmware 目录，将 COM5 改为实际串口：

```text
python -m esptool --chip esp32 -p COM5 -b 460800 write_flash --flash_mode dio --flash_size 2MB --flash_freq 40m 0x0 merged.bin
```

尚未进行真实硬件烧录验证。不要将此经典 ESP32 固件烧到 C3/S3 等其他芯片。
