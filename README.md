## 当前工程：S32K144 UDS A/B Bootloader（2026-11-29）

当前生成的是 Boot 镜像，尚无 App 启动/下载流程。CAN/ISO-TP、`10 02`、`27 01/02` 和上位机已完成基本实板交互；Flash/EEE 已有代码，尚待实板验证。

- 当前进度与下一步：`docs/bootloader_progress.md`。
- Boot 构建：`powershell -File tools/build_learning.ps1`，与 IDE 使用 GCC 6.3 / O1 / newlib 配置。
- 主机测试：`powershell -File tools/test_bootloader.ps1`。
- 独立 RAM 验证镜像：`powershell -File tools/build_learning.ps1 -Target RamFlashTest`。
  默认禁用擦写、未选测试地址，不会自动加载到板卡。
- 上位机使用与实板记录：`host_pc/README.md`、`host_pc/验证记录.md`。

以下第一课回环说明属于历史基线，不代表当前工程状态。

# S32K144 CAN 学习工程 · 第 1 课

当前阶段：裸机 CAN 内部回环。目标是理解一帧 CAN 的发送、接收和内容校验。
开发板：JS-S32K144-0103（用户资料目录已确认）；工具：CAN 分析仪。

## 原工程备份

完整备份：`C:\Users\Administrator\workspaceS32DS.3.5\Test_backups\Test_before_CAN_20261105_215812.zip`

备份包含整理前的源码、未提交修改、Git 数据、IDE 配置及构建产物。
1218 个实际文件已逐个与 ZIP 内容进行 SHA-256 比对，全部一致。
需要回看中断、PWM、OLED 或 UDS/OTA 时，把 ZIP 解压到另一个目录即可。
恢复完整工程时请先关闭 IDE，并在单独目录解压；不要直接覆盖正在学习的工程。
注意：ZIP 保存的是工程内文件；原工程在 D 盘引用的 SDK 仍需原安装环境。

## 现在看哪些文件

- `src/main.c`：初始化时钟和引脚 → 初始化 CAN → 每 500 ms 做一次回环。
- `src/can_demo.c`：第一课全部 CAN 逻辑。
- `src/can_demo.h`：接口和调试观察变量。
- `board/`：原有板级生成配置，保留已有外设配置供以后使用。
- `SDK/`：底层驱动；FlexCAN 源码已复制到本地。部分公共头文件仍使用已安装 SDK。
- `docs/CAN第一课.md`：操作步骤、概念和排错。
- `tools/build_learning.ps1`：命令行构建；默认使用本机 GCC 10.2。

App 直接从 Flash 0 地址启动，不需要 Bootloader。FreeRTOS、UDS、OTA 和旧业务代码已从当前工程移出。
旧构建目录已清理，避免误用旧固件；`.git` 保留，未提交或重置历史。
不要在当前学习工程运行原来的 OTA 工程生成脚本，它们保存在备份里。

## 学习顺序

1. 内部回环：ID、数据长度、8 字节数据、发送/接收邮箱。
2. 普通模式：核对板卡版本、收发器和终端电阻，连接 CAN 分析仪，先收发一帧。
3. 接收中断：回调里只保存数据和置标志，主循环处理。
4. 收到指定 ID 控制 LED，再尝试 CAN 控制 PWM。
5. 定义简单应用协议，加入周期报文、计数器和通信超时。
6. 基础熟练后再加入 FreeRTOS、ISO-TP、UDS，最后恢复 OTA 目标。

一次只完成一课。本工程尚未增加真实总线收发配置，内部回环无需接 CAN 线。

## 构建验证

2026-11-05：使用本机 GCC 10.2 完成所有本地 C 源码、启动汇编的编译与完整链接。
输出：`build_can/Test.elf`；text=34796 B，data=1072 B，bss=3528 B。
未烧板，未验证实际回环。命令行构建通过不等同于已验证 IDE 当前选用的工具链。

命令行：`powershell -ExecutionPolicy Bypass -File tools/build_learning.ps1`

IDE：刷新工程（F5），重新打开工程使 `.project/.cproject` 生效，选择 Debug_FLASH，Clean 后 Build。

2026-11-05 修复验证：使用 S32DS 3.5 原生 CDT 构建器和 GCC 6.3，在独立工作区导入当前工程，Debug_FLASH 完整构建通过（0 errors、0 warnings），产物为 Debug_FLASH/Test.elf。补齐本地 clock_manager.h 兼容头文件。整理前已打开的 IDE 需关闭再打开 Test 工程，刷新资源记录后构建。

2026-11-05 工作区修复：通过 Eclipse 资源 API 重新登记原工作区内的 Test 工程（保留全部磁盘文件），清除旧链接资源记录并保存。在原工作区完成 Clean Build，再退出并重新启动构建器做增量构建，两次均通过。日志：build_can/original-workspace-build.log 与 original-workspace-rebuild.log。后续请直接使用原工作区，不要让另一个工作区同时构建同一目录。
