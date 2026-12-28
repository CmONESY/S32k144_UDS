# 最小 Flash 擦写验证版（RAM加载已验证，Flash擦写尚未验证）

> 2026-12-16 新增 [FlashSim 纯 RAM 模拟指引](flash_sim.md)。学习和模拟请选择 **FlashSim_Segger**。
> 本页下文中的 **FlashRamTest_Segger** 会在人工触发后操作真实 Flash。两者均从 SRAM 运行，作用不同。
> 新版已离线编译，硬件测试镜像尚未上板验证。擦除和写入后的检查都覆盖整个 4 KiB 扇区。

> 2026-12-10更新：新增KEY1按键反馈。程序运行时，每次有效按下KEY1，黄灯PTD0翻转一次；
> 松开仍按原逻辑请求首次Flash测试。灯只表示按键已识别，不表示擦写成功；新增灯效尚待实板确认。
> 已经运行中的旧RAM程序不会因电脑端重新构建而更新，必须结束旧调试并重新Debug加载新ELF。

> 2026-12-09更新：重新插接J-Link后，已通过S32DS的FlashRamTest_Segger加载本RAM镜像。
> 所有RAM下载段Verified OK，并实际运行到main（0x1FFFB348）停住。
> 本次仅验证连接和RAM加载，未执行Flash擦除/编程；下述擦写及断电保留步骤仍待验证。


本版用于 Boot → App A 成功之后的下一步：单独确认 PFlash 扇区擦除和 8 字节编程。
测试程序加载到 SRAM 运行，正常 Boot 的 `src/main.c`、Boot 链接地址和 APPA 工程均未修改。
2026-12-07完成构建检查；2026-12-09已完成RAM加载，尚未执行硬件Flash擦写。

## 1. 本次测试扇区的用途和准确范围

暂将 App B 内 `0x0007E000–0x0007EFFF` 这一 4 KiB 扇区用于台架测试。
依据是当前代码/链接脚本不占用它、App B 启动尚未接入，且此前完整板上备份中该扇区全为 FF。
**旧备份不能代表当前板卡内容**，因此程序在每次操作前还会读完整测试扇区和 App B 的前 0x400 字节。
空白检查是防误操作措施；本扇区的测试用途来自本版的临时安排，不是仅凭 FF 就推定其空闲。
以后正式开发 App B 时须撤销该测试用途，不要将本版继续用于已安装 App B 的板卡。

| 内容 | 准确地址，包含两端 | 本版操作 |
| --- | --- | --- |
| Boot，32 KiB | `0x00000000–0x00007FFF` | 保留 |
| App A，240 KiB | `0x00008000–0x00043FFF` | 保留 |
| App B 首部向量区域 | `0x00044000–0x000443FF` | 只读；有非 FF 内容即拒绝测试 |
| 测试扇区，4 KiB | **`0x0007E000–0x0007EFFF`** | 人工触发后整扇区擦除 |
| 测试数据，8 字节 | **`0x0007E000–0x0007E007`** | 写入 `12 34 56 78 9A BC DE F0` |
| 有旧数据的末尾扇区 | `0x0007F000–0x0007FFFF` | 保留 |

本版不调用 EEE 保存、Flash 分区、整片擦除或解锁擦除命令。
RAM 镜像本身不要求下载任何 PFlash 段；Flash 改变只发生在人工触发测试之后。

## 2. 先在 S32DS 加载 RAM 镜像

1. 结束之前的调试。在 Project Explorer 选中 `Test`，按 **F5 / Refresh**。
2. 打开 **Run → Debug Configurations → GDB SEGGER J-Link**，选择 **FlashRamTest_Segger**。
   对应文件：`Project_Settings/Debugger/FlashRamTest_Segger.launch`。
3. 核对 Main 页的 **C/C++ Application** 为 `build_flash_ram/FlashRamTest.elf`。
   此配置关闭了调试前自动构建，直接使用本次已经构建并检查的 ELF。
4. 点击 Debug。配置会先复位并停住，再加载 RAM 镜像，根据 RAM 向量表设置 SP/PC，运行到 `main` 停下。
   加载 RAM 后不再复位，以免回到 Flash Boot。
5. 按 **F8 / Resume**，等待初始化，再按 **Suspend / 暂停**查看以下变量。

**本次不要选择 `Test_Debug_FLASH_Segger`**，该配置加载正常 Boot 镜像。
若 J-Link 提示芯片加密、需要 mass erase/unlock，取消本次连接；这不是本测试的操作步骤。
不要在 FTFC 命令忙等待期间单步或反复刷新 Flash Memory 视图，等测试返回后再暂停检查。

在 Expressions 中添加：

```text
g_flash_ram_ready
g_flash_ram_init_status
g_flash_ram_test_enabled
g_flash_ram_test_address
g_flash_ram_request
g_flash_ram_key_press_count
g_flash_test_status
g_flash_test_driver_result
g_boot_flash_fstat
g_flash_test_failure_address
g_flash_test_readback
```

初始化后应看到：`ready=true`、`init_status=0`、`test_enabled=true`、
`test_address=0x0007E000`、`status=BOOT_FLASH_TEST_READY (9)`。
**这一步只读检查，没有擦写。**
若状态为 `NOT_BLANK (2)` 或 `APP_B_PRESENT (11)`，程序会拒绝擦写；不要改检查条件绕过保护。

## 3. 人工触发首次擦写

1. 按 **F8**让程序运行，正常按下并松开 **KEY1** 一次；按下/松开各保持至少 20 ms。
   本工程 KEY1 为 PTC12，使用上拉。每次消抖后的按下，黄灯PTD0翻转一次，
   `g_flash_ram_key_press_count` 加1；松开稳定后才请求Flash测试。
   也可以暂停后将 `g_flash_ram_request` 改为 `1`，再按 F8；两种方法效果相同。
2. 等待约 1 秒后暂停，检查：
   - `g_flash_test_status = BOOT_FLASH_TEST_OK (8)`；
   - `g_flash_test_driver_result = BOOT_FLASH_OK (0)`；
   - `g_flash_test_failure_address = 0`；
   - `g_boot_flash_fstat` 正常通常为 `0x80`；
   - `g_flash_test_readback` 为 `12 34 56 78 9A BC DE F0`。
3. 在 Memory 视图查看 `0x0007E000`，按字节显示应看到上述 8 字节，剩余扇区内容为 FF。
   若按 32 位小端字显示，前两个值分别是 **`0x78563412`、`0xF0DEBC9A`**。

执行顺序：再次只读检查 → 擦除这一个扇区 → 逐字节检查全扇区 FF → 编程首 8 字节 → 读回比较。
首次擦的是已空白扇区，因此它还不能单独证明“非空数据能被擦掉”；第 5 节才验证这一点。
每次 RAM 启动最多尝试一次首次写入，连续按键不会反复擦写。
本版未启动 CAN/UDS/LPIT；黄灯翻转只表示按键识别成功，Flash结果以调试变量和Memory为准。
即使状态为RETAINED(10)或每次启动的写入机会已用过，按下仍会翻转黄灯。
调试时必须F8使线程为Running，再完整按下松开；CPU暂停时不会处理按键，灯也不会更新。

## 4. 验证断电保留，以及 Boot/APPA 仍可使用

1. 结束 RAM 调试，断电再上电，应该恢复原来的 Flash Boot。
2. 按原操作检查 Boot → App A 跳转和 App A 黄灯闪烁仍正常。
3. 再次从 **FlashRamTest_Segger** 加载同一 RAM ELF，运行初始化后暂停。
4. 应得到 `BOOT_FLASH_TEST_RETAINED (10)`，readback 仍是测试图案。
   这个启动检查只读，不会再次擦除。此时再按 KEY1也不会覆盖已保留的数据。

完成到这里，才能在进度中记录“擦写和断电保留已上板验证”。

## 5. 可选：将本测试图案擦回 FF

在已经确认 `RETAINED (10)` 后：

1. 暂停，将 `g_flash_ram_request` 改为 **`2`**，按 F8。
2. 等待后暂停，应得到 `BOOT_FLASH_TEST_ERASED (12)`，readback 全为 FF。
3. 程序会逐字节确认 `0x0007E000–0x0007EFFF` 全为 FF。

这个入口只接受“首 8 字节完全等于本测试图案、余下全部 FF”的扇区；其他非空内容不擦除。
它每次 RAM 启动最多尝试一次。`request=3` 仅重新只读检查，擦除后会分类为 `READY (9)`。

## 6. 状态含义

| 值 | 枚举 | 含义 |
| --- | --- | --- |
| 0 | DISABLED | 本镜像未启用测试 |
| 1 | ERASING | 正在擦除 |
| 2 | NOT_BLANK | 发现未知非空数据，拒绝擦写 |
| 3 | ERASE_FAILED | 擦除接口返回失败，查看 driver_result/FSTAT |
| 4 | ERASE_VERIFY_FAILED | 擦除后仍有非 FF 字节，查看 failure_address |
| 5 | PROGRAMMING | 正在编程 |
| 6 | PROGRAM_FAILED | 编程接口返回失败，查看 driver_result/FSTAT |
| 7 | VERIFY_FAILED | 底层读回失败，或写入后首 8 字节及其余 4088 字节的整区检查不通过 |
| 8 | OK | 首次擦写及读回通过 |
| 9 | READY | 测试扇区空白，等待人工触发 |
| 10 | RETAINED | 完整识别到已保留的测试图案 |
| 11 | APP_B_PRESENT | App B 首部有内容，拒绝测试 |
| 12 | ERASED | 已将本测试图案擦除，并确认全扇区 FF |

## 7. 代码在哪里、改动了什么

- `tools/flash_ram/main.c`：独立 RAM 启动、按键消抖、人工请求分发；正常 Boot 的 main 不变。
- `src/boot_flash_test.c/.h`：只读检查、首次擦写、只擦已知图案，明确的枚举状态。
- `src/boot_flash.c/.h`：沿用原擦写接口，新增 `g_boot_flash_fstat` 供定位 FTFC 状态。
- `tools/build_flash_smoke.ps1`：固定本次测试地址，调用现有构建脚本。
- `build_flash_ram/FlashRamTest.elf`：已构建的可加载 RAM 镜像。
- `build_flash_ram/test_config.json`：本镜像开关、地址和 SHA256。
- `build_flash_ram/ram_layout.json`：本镜像所有加载段、入口、栈顶及 SHA256。

若需要重建，在工程根目录运行 `powershell -File tools/build_flash_smoke.ps1`。
该命令只构建和检查文件，不连接开发板。普通 Boot 构建仍保持测试宏默认禁用。

电脑检查已通过 10 种硬件测试流程的内存模拟场景、默认禁用入口、RAM ELF 检查器 6 项测试，以及实际镜像的 SRAM 地址核对。
`flash_launch_from_sram` 的忙等待代码和常量均在 SRAM，循环内无外部函数调用。
**这些检查不等于 FTFC 实板擦写已经通过。2026-12-09已实连验证S32DS调试配置、RAM下载和运行到main。**

## 历史记录（2026-11-29，以下内容由本页当前版本替代）

<details>
<summary>展开旧版准备说明：当时未选择测试扇区</summary>

# 最小 Flash 擦写验证（尚未上板）

## 先确认用途

目前没有已确认的测试扇区，不能把 App B 或 Flash 末尾自动当作空闲区。
本地旧 ELF 只能说明该文件的布局，不能证明板上烧了什么。
需要先确认板上 A/B 镜像的完整占用范围，包括尾部校验、升级暂存和保留数据。
读取整片备份、核对现有烧录文件和链接 map 后，再人工指定一个确实预留的 4 KiB 扇区。
即使读到全 FF，也不能据此判断该扇区没有用途。

## 当前保护状态

- `BOOT_FLASH_TEST_ENABLE=0`，`BOOT_FLASH_TEST_SECTOR_CONFIRMED=0`。
- `BOOT_FLASH_TEST_ADDRESS=0` 表示未选择地址，不代表允许擦除地址 0。
- `main()` 未接入测试。默认构建的入口只返回禁用状态。
- 启用时必须确认用途，并通过编译期 App 地址范围及 4 KiB 对齐检查。
- 运行前检查整个扇区全 FF，否则退出；每次启动最多尝试一次。
- 不调用 EEE 保存、分区或整片擦除命令。

## 烧录/加载前必须列出的范围

当前批准的擦除范围：无。未执行烧录、加载、擦除或编程。

确认起始地址 S 后，验证代码仅擦除 `[S, S+0x1000)`，
即 S 至 S+0xFFF（包含两端），只编程 `[S, S+8)`。
启用前应把 S 和这两段准确的十六进制范围写在这里并告知用户。

Boot `[0x00000000, 0x00008000)` 和已确认的 App 必须保留。
因此不能直接加载当前 `Debug_FLASH/Test.elf`，它会重写 Boot。
优先另行准备 RAM 调试镜像；加载前核对所有 ELF 加载段均在 SRAM，
检查 RAM 链接脚本、启动复制段、调试配置及 J-Link 日志，确保没有 Flash 下载或整片擦除。
不要直接使用指向其他镜像的旧 Debug_RAM 配置，需核对当前待加载的文件路径。

## 2026-11-29：已准备独立 RAM 镜像，尚未加载到板卡

构建命令：

```powershell
powershell -File tools/build_learning.ps1 -Target RamFlashTest
```

输出 `build_flash_ram/FlashRamTest.elf`，由 `tools/flash_ram/main.c` 独立启动，
不调用正常 Boot 的 main、不启动 CAN/LPIT，也不访问 EEE。
`tools/verify_ram_elf.py` 会检查所有 PT_LOAD 的虚拟/加载地址与入口、初始栈和向量表。
本次通过检查的布局：

| 内容 | RAM 地址范围，右端不含 |
| --- | --- |
| 向量表 | `[0x1FFF8000, 0x1FFF8400)` |
| 代码及只读数据 | `[0x1FFF8400, 0x1FFFB0E8)` |
| 初始化数据的加载范围 | `[0x20000000, 0x200001D0)` |
| 数据、BSS、栈的整个保留范围 | `[0x20000000, 0x20007000)` |

入口为 `0x1FFF8401`（Thumb），初始 MSP 为 `0x20007000`。
每次重新构建必须以新生成的 `ram_layout.json` 为准，不能只看本文地址。

默认 `test_config.json` 中 `flash_test_enabled=false`，所有擦写地址字段为 null。
`g_flash_ram_ready` 表示 RAM 入口已经完成初始化；人工把 `g_flash_ram_request` 改为 1 才会调用
`boot_flash_test_run_once()`，默认仍只返回 `BOOT_FLASH_TEST_DISABLED`。

ELF 布局通过只说明镜像本身不会要求加载到 Flash。板上执行尚未验证，调试器操作也须单独核对：
先备份现有 Flash，采用明确的系统/硬件复位并停住，加载指定 RAM ELF，
从该镜像 Reset_Handler 启动；不要仅加载符号后继续旧程序，不使用 Flash 下载/整片擦除/解锁擦除选项。
调试器会改变运行上下文，RAM 试验结束应正常复位回原 Boot。

本轮只检测到 PEmicro 驱动条目，没有确认可用的 USB 调试探针，未执行上述连接或加载。
测试扇区仍待板上只读备份和用途核对，不能自动把 App A/B 判为空闲。

以后在确认扇区后，显式启用测试需要同时提供 `-EnableFlashTest`、
`-ConfirmReservedSector` 和 `-TestSectorAddress`。构建结果将列出准确擦除/编程范围。
当前没有选择地址或生成已启用擦写的镜像。

## 地址确认后的验证顺序

1. 在可丢弃的 RAM 调试会话中人工调用 `boot_flash_test_run_once()`，不要自动启动。
   调用期间只进行该测试，不运行 UDS、EEE 写入或其他 Flash 操作。
2. 测试先检查全 FF，再擦除一个扇区，逐字节确认仍为 FF。
   因为初始就是空白，这只能验证命令成功返回和空白读回。
3. 在扇区首地址写 `12 34 56 78 9A BC DE F0`，读回比较。
4. 查看 `g_flash_test_status`、`g_flash_test_driver_result`、
   `g_flash_test_failure_address` 和 `g_flash_test_readback`。
5. 复位后仅只读检查那 8 字节是否保留，不再次调用擦写入口。
   首次成功后扇区已有测试数据，重复调用会因非空退出。
6. 若要证明“已有数据被擦成 FF”，后续另行准备只擦除测试；当前入口不清除非空扇区。

这里的代码仅为准备阶段。主机编译通过不代表 FTFC、缓存、SRAM 执行及掉电保持已通过实板验证。

</details>
