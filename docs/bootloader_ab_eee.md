# S32K144 Bootloader 分区与台架验证

当前 `Test` 工程生成 Bootloader。PFlash 分区采用以下开区间，结束地址不属于该区域。

| 区域 | 范围 | 大小 |
| --- | --- | --- |
| Boot | `[0x00000000, 0x00008000)` | 32 KiB |
| App A | `[0x00008000, 0x00044000)` | 240 KiB |
| App B | `[0x00044000, 0x00080000)` | 240 KiB |

Boot 链接脚本检查整个加载镜像是否超出 32 KiB，包含初始化数据和 `.code_ram` 的 Flash 副本。两个 App 需分别按各自起始地址链接，向量表放在对应槽位起点。当前工程只构建 Boot 镜像。

升级状态由 FlexRAM 的 EEPROM 窗口保存，FlexNVM 的 64 KiB 全部作为 E-Flash 后备。`boot_metadata.c` 在启动时检查 `SIM->FCFG1.DEPART` 和 `FTFC->FCNFG.EEERDY`。板子应配置为 4 KiB 模拟 EEPROM（`EEESIZE=0x02`）和 64 KiB 后备（`DEPART=0x08` 或 `0x04`），启用复位后数据恢复。先读板上的状态，再通过适用的 NXP 分区流程进行一次性配置。当前固件启动时不发分区命令，未配置时仍可测试 UDS。

状态记录用到 `0x14000000` 和 `0x14000040` 两处 FlexRAM 地址。更新时保留旧副本，依次写目标副本的内容、CRC 和提交标记。启动时选择序号较新的有效记录。`BOOT_METADATA_NO_RECORD` 表示未读到有效记录，`BOOT_METADATA_UNAVAILABLE` 表示分区或 EEE 状态未就绪。`boot_metadata_save()` 供将来的下载和启动确认逻辑调用。

`boot_flash.c` 提供 App 槽位的 4 KiB 扇区擦除和 8 字节 Phrase 编程入口。发起命令和等待 CCIF 的函数从片上 SRAM 执行。调用方负责保证目标槽可更新、目标 Phrase 已擦除，以及 EEE 写入与 PFlash 命令串行执行。它们目前还没有绑定到 UDS 服务。首轮上板验证应使用专门留空的 App 扇区，先验证擦除和读回。

## CAN 报文验收

使用当前 FlexCAN0 波特率和经典 CAN 标准帧。请求使用 `0x7E0`，应答使用 `0x7E8`。下表是 CAN 数据区的 8 个字节，`SS` 和 `KK` 分别代表实际 Seed 和 Key 字节。

| 步骤 | `0x7E0` 请求 | `0x7E8` 预期响应 |
| --- | --- | --- |
| 进入编程会话 | `02 10 02 00 00 00 00 00` | `06 50 02 00 32 01 F4 00` |
| 请求 Seed | `02 27 01 00 00 00 00 00` | `06 67 01 SS SS SS SS 00` |
| 提交 Key | `06 27 02 KK KK KK KK 00` | `02 67 02 00 00 00 00 00` |
| 回默认会话 | `02 10 01 00 00 00 00 00` | `06 50 01 00 32 01 F4 00` |

`0x27` 使用台架算法 `Key = Seed XOR 0xA5C35A7E`，按高字节在前排列。举例，若收到 Seed `12 34 56 78`，对应 Key 是 `B7 F7 0C 06`。这个算法和 Seed 来源都只用于实验，不能作为实际固件的授权机制。连续三次错误 Key 后等待 10 秒。为便于手动修改报文和计算 Key，非默认会话的 S3 空闲超时设为 60 秒，相邻请求应在 60 秒内发送。响应中的 P2=50 ms、P2*=5000 ms 是独立的响应时间参数。

处理入口依次是 `boot_tp_poll()`、`tp_on_can()`、`request_ready()`、`uds_process()`、`tp_send()` 和 `send_frame()`。调试时在 `uds_process()` 看去掉 TP 帧头后的请求，在 `send_frame()` 看最终发出的 CAN 数据。Expressions 可观察 `g_uds_server.session`、`g_uds_server.security_unlocked`、`g_uds_tx_result` 和 `g_boot_metadata_status`。

下载服务、镜像校验、App 跳转、试运行确认与回滚需要后续接入。

2026-11-27 用户提供的真实设备截图已确认：USB-CAN2 的 CAN2（索引 1）、500 kbit/s，
`10 02`、`27 01`、正确 Key 的 `27 02` 得到板端肯定响应；后来一次 `10 02` 显示一发一收。
此前一次出现重复响应，原因尚未定位，不应视为已经排除。
S3=60 秒已在代码与主机测试中核对；上位机倒计时仅为本地估计，不单独构成板端超时验证。
EEE 掉电保存和 App 扇区擦写仍未确认上板通过。当前进度见 `docs/bootloader_progress.md`。
