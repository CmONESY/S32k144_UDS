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
