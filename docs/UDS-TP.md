# UDS Bootloader TP 层

本次在 test 合并 master 的 CAN 基线，实现经典 CAN、11 位 ID、普通寻址的 ISO-TP。
当前工程仍直接从 Flash 0 启动；这次只实现传输层，不包含 UDS 服务、安全访问、Flash 擦写或 App 跳转。

## 文件与调用

- src/isotp.c/.h：平台无关状态机，SF/FF/CF/FC，最大 4095 字节，静态缓冲。
- src/boot_tp.c/.h：FlexCAN 适配，请求 0x7E0，响应 0x7E8，RX 邮箱 1，TX 邮箱 2。
- main 初始化 CAN 后调用 boot_tp_init，主循环不断调用 boot_tp_poll，不要添加长延时。
- 收齐请求进入 request_ready：目前复制到 g_uds_request，长度在 g_uds_request_length，计数在 g_tp_received；后续在这里调用 UDS dispatcher。
- UDS 响应调用 tp_send(&g_boot_tp, response, length)。数据会复制；TP_OK 表示接受，最终结果看 tx_result，TP_BUSY 表示正在传输。
- send 回调必须在实际发送完成后返回；当前 SendBlocking 最多阻塞 10 ms，失败终止本次传输。协议状态机自身不忙等。
- 接口全部在主循环调用，不可直接从中断并发调用。received 指针只保证到下一次接收，异步使用应复制。

## 一条长请求怎么走

20 字节请求：上位机先发 10 14 + 前 6 字节，ECU 回复 30 08 05（每块 8 帧、至少间隔 5 ms），上位机再发 21 + 7 字节、22 + 最后 7 字节。ECU 拼回 20 字节后通知 UDS。
响应方向相反：ECU 发 FF 后等上位机 FC，按上位机的 BS/STmin 发 CF；序号 1..15..0 回绕；BS=0 表示本次剩余 CF 无需再等 FC。

单帧例如 02 10 02 00 00 00 00 00，只会交付 10 02 两字节。TP 不解释服务号，也不会自动生成 50 02。

## 时序、错误和限制

等待 FC 和等待 CF 的超时均为 1000 ms，最多接受连续 3 个 WAIT；支持 FC Overflow、错误序号、短帧和发送失败处理。
时钟为 OSIF 毫秒计数，已用 OSIF_TimeDelay(0) 初始化；unsigned 差值支持计数器回绕。
收到微秒 STmin 时向上取整为 1 ms，保留编码保守取 127 ms。接收端固定请求 BS=8、STmin=5 ms，不发送 WAIT。
当前为单物理连接，无 CAN FD、扩展/混合寻址、功能寻址、32 位 FF 长度或完整标准一致性认证。
接收通过主循环轮询并及时重装邮箱，须保证主循环调度及时；更高负载下需增加中断接收队列。
新 SF/FF 会替换正在接收的旧请求；上层应及时消费完整请求，当前观察缓冲只保留最后一条。

## 上板与验证

运行时切换为 NORMAL 模式，生成配置仍保留原 LOOPBACK，避免改写配置工具数据。CAN 位时序沿用 master，连接分析仪前确认实际波特率、收发器使能和终端电阻。

主机测试：gcc -std=c99 -Wall -Wextra -Werror -Isrc src/isotp.c tests/test_isotp.c -o build_can/test_isotp.exe，然后运行该程序。
ARM 构建：powershell -ExecutionPolicy Bypass -File tools/build_learning.ps1。
已验证 1/7/8/20/125/4095 字节双端收发、跨块流控及序号回绕、超时、WAIT 上限、Overflow、短帧和底层发送失败。
未烧板，未验证真实 CAN 总线时序、总线异常恢复及 Bootloader 刷写。

协议字段参考：https://docs.kernel.org/networking/iso15765-2.html
