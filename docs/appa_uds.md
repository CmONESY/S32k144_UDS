# App A 运行时诊断（2026-12-10）

本次先完成Boot+App A的应用诊断。App B暂不开发。
已修改并编译实际APPA工程，电脑端协议测试通过；**尚未烧录，CAN实板收发尚未验证**。

## 实现了什么

App保留原来的LPIT 500ms黄灯翻转，在主循环增加`app_diag_poll()`。
App重新初始化自己的CAN0、SysTick毫秒时基、ISO-TP和UDS实例。
Boot跳走后不再执行Boot里的协议轮询，App使用自己的状态和中断向量。

```text
CAN0接收邮箱1
    → app_diag_poll()
    → tp_on_can()组装完整消息
    → request_ready()
    → uds_process()生成应答
    → tp_send()分帧
    → CAN0发送邮箱2
```

配置：经典CAN、标准11位ID、500kbit/s；请求`0x7E0`，应答及FC使用`0x7E8`。
系统继续使用 FIRC。Boot 和 App A 的 CAN0 均使用板载 8 MHz 晶振（SOSC），
设置 `NORMAL`、`FLEXCAN_CLK_SOURCE_OSC`、`preDivider=0`，每位 16 TQ，
位速率 8 MHz / 1 / 16 = 500 kbit/s，采样点 87.5%。
若 SOSCVLD 为 0，跳过 CAN 初始化并报告 STATUS_ERROR。
PTE4/PTE5的ALT5复用在`app_diag_init()`内显式设置，不依赖Boot遗留的引脚配置。

## 代码在哪里

APPA工程：`C:/Users/Administrator/workspaceS32DS.3.5/APPA`。

| 文件 | 作用 |
| --- | --- |
| `src/main.c` | 初始化时钟、黄灯和诊断；主循环调用诊断轮询 |
| `src/app_diag.c/.h` | App自己的CAN邮箱与TP/UDS适配层 |
| `src/isotp.c/.h` | 从当前Boot复用的ISO-TP协议核心 |
| `src/uds.c/.h` | 复用10/27逻辑，App侧补充3E TesterPresent |
| `SDK/.../drivers/src/flexcan` | 补齐同版本FlexCAN SDK实现 |
| `SDK/.../drivers/src/edma` | FlexCAN SDK的链接依赖；本次接收使用中断邮箱 |

Boot和App分别编译自己的驱动是正常的；每一个工程内部，每份驱动实现只编译一次。
本次没有复制`boot_tp.c`或`boot_metadata.c`，App诊断不读写EEE或Flash。

## 首次验证

1. S32DS中选中APPA，F5刷新，重新构建。新增源码需要刷新后进入IDE的自动构建列表。
2. 已有预构建镜像在APPA的`Debug_FLASH/APPA.elf`，也保留于Test的`build_appa_diag`。
3. 烧录这版App会替换旧App A。镜像实际Flash内容为`0x00008000–0x0000C8F3`，
   按4KiB扇区擦除的范围是**`0x00008000–0x0000CFFF`**，包含两端。
   保留Boot `0x00000000–0x00007FFF`，使用扇区擦除，不使用整片擦除。
   本轮没有执行这一步；旧APPA入口与原Debug镜像已备份到Test/outputs/appa-uds-before。
4. 先正常启动Boot，再用原来的KEY1方式跳到App A，确认黄灯仍持续闪烁。
5. CAN分析仪使用500kbit/s，发送下表的完整8字节数据。程序保持Running。
6. 暂停观察`g_app_diag_ready`、`g_app_diag_status`、`g_app_tp_received`和请求/会话变量。

## CAN测试表

下表每行是CAN数据区，所有请求ID为7E0、应答ID为7E8；首字节已包含ISO-TP单帧长度。

| 含义 | 请求8字节 | 预期应答8字节 |
| --- | --- | --- |
| TesterPresent，适合先验证App收发 | `02 3E 00 00 00 00 00 00` | `02 7E 00 00 00 00 00 00` |
| 默认会话 | `02 10 01 00 00 00 00 00` | `06 50 01 00 32 01 F4 00` |
| 编程会话状态 | `02 10 02 00 00 00 00 00` | `06 50 02 00 32 01 F4 00` |
| 请求Seed，需先10 02 | `02 27 01 00 00 00 00 00` | `06 67 01 SS SS SS SS 00` |
| 提交Key | `06 27 02 KK KK KK KK 00` | 正确时`02 67 02 00 00 00 00 00` |
| 保持会话，抑制成功响应 | `02 3E 80 00 00 00 00 00` | 无成功应答，接收计数仍增加 |
| 不支持的扩展会话 | `02 10 03 00 00 00 00 00` | `03 7F 10 12 00 00 00 00` |
| App不执行下载 | `02 34 00 00 00 00 00 00` | `03 7F 34 11 00 00 00 00` |

Key沿用当前学习用算法：32位Seed异或`0xA5C35A7E`，按高字节在前提交。
S3为60秒，可定期发送`3E 00`保持会话。该Seed/Key算法仅用于台架学习。

## 调试变量

| 变量 | 查看内容 |
| --- | --- |
| `g_app_diag_ready` | 初始化成功时为true |
| `g_app_diag_status` | 初始化成功为STATUS_SUCCESS(0)，失败时保留错误值 |
| `g_app_tp_received` | 每收到一条完整TP消息加1 |
| `g_app_uds_request` / `g_app_uds_request_length` | 最近完整UDS请求，不含TP帧头 |
| `g_app_uds_server.session` | 当前应用侧UDS会话 |
| `g_app_uds_server.security_unlocked` | 应用侧解锁状态 |
| `g_app_uds_tx_result` / `g_app_tp` | TP发送结果、收发状态与超时 |

## 与后续升级的关系

这版App收到`10 02`只切换应用侧UDS会话，黄灯和App继续运行，**尚未实现返回Boot**。
下一步再增加“App收到升级请求 → 保存进入Boot请求 → 系统复位 → Boot等待下载”的交接。
真正擦写App固件由Boot执行，当前App诊断没有下载或擦写入口。
Boot与App的会话、Seed和解锁状态分别初始化，后续切回Boot时需要重新建立诊断状态。

## 本地构建与验证

在Test目录运行：

```powershell
powershell -File tools/build_appa_diag.ps1
powershell -File tools/test_appa_diag.ps1
```

这两个脚本只生成本地文件、运行电脑测试，不连接开发板。
`build_appa_diag/appa_layout.json`记录实际地址、向量和ELF摘要；重新构建后以新报告为准。
