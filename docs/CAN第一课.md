# CAN 第一课：内部回环

先只做一件事：让 CAN0 发出 ID 为 0x123 的一帧，再由 CAN0 自己收回，并比较内容。

## 先认识四个词

- CAN 控制器：S32K144 内部负责组织报文、仲裁和收发的外设，名字是 FlexCAN。
- CAN 收发器：把芯片 TX/RX 电平转成 CAN_H/CAN_L 总线信号的硬件；真实通信时需要。
- ID：本课使用 11 位标准 ID 0x123，表示报文标识，并非必须对应某块板子的地址。
- 邮箱 MB：控制器保存一帧报文的硬件存储单元。本课 MB1 接收、MB2 发送，关闭 FIFO。

经典 CAN 每帧最多 8 字节。本课数据为：`11 22 33 44 55 66 77 xx`，最后一字节随成功次数变化。
SDK 默认计算 500 kbit/s 位时序，实际计算结果可观察 g_can_bitrate。

## 内部回环是什么

发送数据在 CAN 控制器内部返回接收通道，不通过外接总线。
因此不用接分析仪，也不能拿分析仪有没有报文来判断这课成功与否。
它能验证控制器配置、SDK 收发和数据处理，不能验证引脚、收发器或实际总线接线。

## 操作

1. 在 S32DS 刷新 Test 工程，重新打开工程，选择 Debug_FLASH，Clean 后 Build。
2. 若 IDE 编译失败，保留 Build Console 的第一条错误；命令行验证产物在 build_can/Test.elf。
3. 连接调试器，下载当前新生成的 ELF，运行。
4. 在 Expressions 添加：g_board_status、g_can_step、g_can_status、g_can_pass_count、g_can_bitrate、g_can_tx_data、g_can_rx。
5. 运行几秒后暂停。成功时 g_can_pass_count 大于 0，继续运行再暂停应继续增加。
6. 在 can_demo_run_once() 返回成功前设置断点，可看到 g_can_step=8，ID=0x123，长度=8，收发数据一致。

不用同时学习所有 SDK 细节。先按顺序阅读 can_demo_init() 和 can_demo_run_once()：
设置回环模式 → 配置邮箱 → 启动接收 → 发送一帧 → 等待接收完成 → 比较数据。

为什么先接收再发送？Receive() 会先为接收邮箱准备好软件缓冲区，立即返回；
SendBlocking() 则等待发送结束。若先使用阻塞接收，同一条主循环还没执行发送就会卡在等待。
SDK 内部使用 CAN 中断填充缓冲区，本课暂时不写自己的中断回调。

## 不成功时看哪里

程序遇到错误会停住，保留失败现场。status_t 的数值含义可在 SDK/platform/devices/status.h 查看。

| 变量或步骤 | 检查方向 |
|---|---|
| g_board_status 非 STATUS_SUCCESS | 时钟或引脚初始化 |
| g_can_step=1 | CAN 初始化、时钟 |
| g_can_step=2 / 3 | 接收 / 发送邮箱配置 |
| g_can_step=4 | 启动接收 |
| g_can_step=5 | 发送超时或失败 |
| g_can_step=6 | 接收超时或失败 |
| g_can_step=7 | ID、长度或内容不一致 |
| g_can_step=8 且 pass_count 增加 | 本轮成功 |

持续暂停在收发中断前可能影响超时，先整体运行，再暂停观察。
本课不依靠 LED 判断，不假设板载 LED 的有效电平。

## 下一课再做实际接线

你已有 CAN 分析仪，不需要先把 STM32/ESP32 作为第二节点。
下一步查阅桌面资料中“原理图以此为准”里的 PDF，并核对实物板卡版本，
确认 CAN0 TX/RX、收发器使能、CAN_H/CAN_L/GND 和终端电阻，再切换普通模式。
当前 pin_mux.c 尚未配置 CAN 引脚，不能只把 LOOPBACK 改成 NORMAL 就接线通信。