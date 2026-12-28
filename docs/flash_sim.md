# S32K144 Flash 模拟擦写

## 先选对调试配置

| S32DS 调试项 | 操作对象 | 触发方式 |
|---|---|---|
| **FlashSim_Segger** | SRAM 数组，真实 Flash 擦写范围为空 | 启动后自动跑一轮，KEY1 松开可重做 |
| FlashRamTest_Segger | 真实 PFlash，擦除 `0x0007E000–0x0007EFFF`，写入 `0x0007E000–0x0007E007` | 初始只读，人工触发，请先核对[硬件测试条件](flash_smoke_test.md) |

本次学习使用第一项。两项都以独立 ELF 从 SRAM 运行。普通 Boot 和 App A 不调用测试。
进入 RAM 调试会复位单片机，暂时中断原程序。结束调试后断电再上电可恢复 Flash 中的 Boot。

## 首次观察

1. 在 S32DS 选中 Test，按 F5 刷新。调试按钮旁的下拉菜单选择 `FlashSim_Segger`，确认文件为 `build_flash_sim/FlashSim.elf`。
2. 模拟器先准备空白 RAM 数组，然后调用与硬件测试共用的 `boot_flash_test_run_once()`。若已有断点先停在 main，按 F8 继续。
3. 启动配置把临时断点设在 `flash_sim_result()`。停下后在 Variables 展开 `status`、`flags` 和 `readback.bytes`。也可以在 Expressions 添加下表中的全局变量。
4. 想反复观察时，给 `flash_sim_result()` 内的 `nop` 行加普通断点。按 F8 让程序运行，然后按下、松开 KEY1。按下时黄灯翻转，松开时重建模拟扇区并执行一轮。CPU 在暂停状态时不处理按键。

| 表达式 | 正常结果与含义 |
|---|---|
| `g_flash_test_status` | `BOOT_FLASH_TEST_OK`，数值 8 |
| `g_flash_sim_runs` | 首轮为 1，每完成一轮请求加 1，失败也计入 |
| `g_flash_test_flags.simulated` | true，正在查看模拟数据 |
| `g_flash_ram_test_enabled` | false，物理 Flash 测试关闭 |
| `g_flash_test_flags.busy` | 结束时为 false，表示测试程序已经返回 |
| `g_flash_test_flags.erase_ok` / `blank_ok` | 擦除命令成功 / 4096 字节全部为 FF |
| `g_flash_test_flags.program_ok` / `verify_ok` | 编程接口返回成功 / 写入后整区校验通过 |
| `g_flash_test_flags.verified_bytes` | 4096，最近一次校验连续匹配的字节数 |
| `g_flash_test_readback` | 以十六进制看前 8 字节，应为 `12 34 56 78 9A BC DE F0` |
| `g_flash_sim_sector` | 第 8 到 4095 号字节均为 FF。Memory 中使用 `&g_flash_sim_sector[0]` 查看 |
| `g_flash_test_failure_address` | 正常为 0。失败时为逻辑地址，校验出错时结合 `flags.expected` 和 `flags.actual` 查看 |
| `g_flash_test_driver_result` | 命令返回值。驱动返回 OK 后，独立读回仍可能发现错误 |

模拟器使用 `0x0007E000` 作为计算偏移和报告错误的逻辑基址。Memory 直接输入这个数会查看真实 Flash。要看模拟数据请使用数组地址。

## 查看命令标志

展开 `g_flash_test_flags.erase` 与 `g_flash_test_flags.program`。先看 `sampled`，为 false 表示尚未执行该命令。
正常时两个 `raw` 均为 `0x80`，只有 `ccif` 为 1。模拟版由软件生成这些数值，硬件版从 FTFC 的 FSTAT 读取。

| 位 | 字段 | 含义 |
|---|---|---|
| 7 | ccif | 1 表示命令结束，成功与否还要看错误位和读回 |
| 6 | rdcolerr | 读冲突 |
| 5 | accerr | 访问错误 |
| 4 | fpviol | 保护违规 |
| 0 | mgstat0 | 命令执行失败 |

## 模拟异常

在暂停状态下将 `g_flash_sim_fault` 改为下列枚举值或编号，再将 `g_flash_ram_request` 设为 1，按 F8。每次只执行一轮。
例如将故障设为 7，预期得到状态 7、逻辑地址 `0x0007E003`、期望值 `0x78`、实际值 `0x00`。恢复时将故障改回 0，再触发一轮。

| 故障编号 | 注入条件 | 预期状态 |
|---|---|---|
| 0 | 正常 | 8，完整通过 |
| 1 / 2 | 控制器忙 / 擦除保护违规 | 3，擦除失败，未编程 |
| 3 / 4 / 5 | 访问错误 / 读冲突 / 命令失败 | 6，编程失败 |
| 6 | 擦除后最后一个字节仍为 0 | 4，逻辑地址 `0x0007EFFF` |
| 7 | 写入后第 4 个字节错误 | 7，读回不符 |
| 8 | 有未知数据 | 2，拒绝擦除 |
| 9 | 模拟 App B 向量区已有内容 | 11，拒绝擦除 |

要观察从非空到空白的过程，在正常写入后将 `g_flash_ram_request` 设为 2，再按 F8，稍后暂停。状态 12 表示已清理已知图案并验证全 FF。
请求 3 仅检查，空白时为 9，匹配已有图案时为 10。检查会刷新本轮标志。模拟数据不跨断电保留。

## 代码与复测

- `tools/flash_ram/main.c` 负责独立入口、KEY1 和模拟结果断点。
- `src/boot_flash_test.c` 负责扇区保护、擦除、验空、编程及整区读回。
- `tools/flash_sim/flash_sim.c` 负责数组读写与故障注入。模拟构建不链接真实的 `src/boot_flash.c`。
- 修改源码后在 Test 根目录运行下面两条命令。常规 Debug_FLASH 构建不会更新独立的模拟 ELF。

```powershell
& .\tools\test_bootloader.ps1 -Python D:/Python312/python.exe
& .\tools\build_learning.ps1 -Target FlashSim -Python D:/Python312/python.exe
```

本轮已通过电脑测试、ARM 链接和 SRAM 布局检查。S32DS 已识别调试项。连接 J-Link 时失败，未加载模拟镜像，板端模拟及真实擦写仍待验证。
