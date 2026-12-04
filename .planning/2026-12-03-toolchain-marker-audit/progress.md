# Progress Log

## Session: 2026-12-03

### Current Status
- **Phase:** 1 - Requirements & Discovery
- **Started:** 2026-12-03

### Actions Taken
-

### Test Results
| Test | Expected | Actual | Status |
|------|----------|--------|--------|

### Errors
| Error | Resolution |
|-------|------------|

已在独立输出目录完成GCC9.2预验证：完整Boot编译链接通过，无warning/error，text=21452、data=1200、bss=15920，32KiB链接边界检查通过。IDE注册工具链名称确认为NXP GCC 9.2 for Arm 32-bit Bare-Metal。未修改Test/APPA的.cproject或源码，未覆盖原构建ELF，未迁移或烧录。后续需要切换IDE工具链类型并核对编译器路径和运行库，不能只改名称或Path。

2026-12-03 继续：用户明确授权直接控制电脑，修复 Test/APPA 的 IDE 配置直至实际 IDE 构建成功。已备份 outputs/ide-config-backup-20261203-221316。已修正 SDK 路径、GCC9.2、目标架构、newlib 和链接脚本选项；保持 main.c/Flash LD 字节一致。IDE Clean/Build：Test 22:29:40，0 errors/0 warnings；APPA 22:31:36，0 errors/0 warnings。当前处理遗留工具链版本 marker。
通过 javap 确认 ToolchainVersionChecker 以 getDefaultToolChainId()->getBaseId() 判断，contains(old bare.toolchain) 时创建 marker，不会在通过时自动删除旧 marker。仍保留的 toolChain 实例 id 是旧前缀，将更新为实际 GCC9.2 前缀后重新验证。

工具链 ID 修复后清除 13 条历史版本 marker，Problems=0，项目红叉消失。用户随后在 IDE 构建 Test 22:42:11，0 errors/0 warnings，未再生成版本 marker。新问题：Run 报 selection cannot be launched；工程已有 Test_Debug_FLASH_Segger.launch。检查到用户打开 SDK 属性仍提示旧路径 SDK/S32K144_SDK_4.0.1 下文件缺失，而磁盘 attachData targetFolder=SDK，准备重启 IDE 清掉缓存。已取消自动 Restore 和 Detach，未变更驱动文件。
ELF 检查：Boot Flash LOAD 到 0x5884（半开端点），App A 向量 0x8000、代码0x8400、Flash LOAD 到0xA7B4（半开端点）；无分区越界。

2026-12-04：IDE 起初未运行。已执行 normalize-sdk-layout.ps1：Test 的 platform/rtos 移入 SDK/S32K144_SDK_4.0.1，APPA 的 rtos 移入同名目录；.cproject 全配置包含路径同步更新。Test 73 个、APPA 30 个原 SDK 文件 SHA256 全部保持不变，未修改业务源码/LD。SDK 布局变更前备份在 outputs/ide-config-backup-20261203-221316/sdk-layout。无 -data 启动因 workspace 未初始化而失败；正在使用明确原工作区参数重启。

SDK 关联根因进一步定位：org.eclipse.core.variables.prefs 缺失 S32SDK_S32K1xx_RTM_4.0.1 及 examples、migration_script 三个 String Variable，外部描述符 ${S32SDK...}/S32DS/itm/itm.sdk.s32k144.4_0_1.xml 加载失败。已备份并补回三个变量，现有 GDB 变量保持原样。目录整理后 Test 编译器构建 12:32:42 0errors/0warnings，但 CDT Builder 仍读取旧 Debug_FLASH/SDK/platform 缓存而报资源不存在，已将两项目旧 Debug_FLASH 移到 sdk-layout/{project}/Debug_FLASH-before-clean 备份，准备由 IDE 全新构建。

12:38:47 Test IDE 全新构建通过，0 errors/0 warnings，text21460 data1200 bss15920，无 CDT 弹窗。APPA 第一次生成受旧状态影响 sources.mk 不存在，IDE Clean 后再 Build 于12:41:04通过，0 errors/0warnings，text9656 data508 bss3128。两个现有 Segger Debug_FLASH launch 已加入 Debug favorites，未启动下载。

2026-12-04 收尾：补充 SDK 模板 GCC9.2 兼容描述后重启 IDE，APPA 和 Test 的 SDK 属性均正常列出 S32K144_SDK 4.0.1，四配置绿色加号；未出现 Detach unavailable SDK 弹窗。证实先前 Reload 结果受已加载模板缓存影响。保留模板修改及原件备份，未改 SDK 驱动。Debug 下拉菜单实际显示 Test_Debug_FLASH_Segger 和 APPA_Debug_FLASH_Segger；Debug Configurations 两者 Main 正确指向各自 Debug_FLASH ELF，Test Debugger 为 S32K144/SWD/1000kHz，Debug 按钮可用，未启动连接或下载。备份目录中的两份 .launch 改为 .launch.bak，防止当成正式启动配置。再次核对：两个 main.c/Flash LD 与修复前 SHA256 一致；Test73/APPA30 SDK 文件 hash 全部一致。IDE 构建已分别通过0errors0warnings；硬件运行未验证。

烧录问题续查：最新 IDE 日志为 J-Link GDB Server 启动超时，Test 再次构建0errors0warnings。Windows枚举到USB VID1366 PID0101序列号000150711684。独立V6.42a服务器在 Connecting to J-Link 卡住，未到目标SWD连接；已停止该诊断，无擦写。

J-Link两版本对照结果相同。只重启该USB探针后，发现设备描述符请求失败；等待用户物理重插探针以恢复USB枚举，再继续连接诊断与烧录范围核对。

向量表上板只读检查完成：通过既有GDB控制台x/8wx 0x8000确认685B687B/F303FA02，dump binary memory读回整块512KiB到outputs/board-vector-check-a24001b1/pflash.bin。解析ELF后确认Boot当前4个Flash LOAD段全部逐字节匹配，APPA当前3段均不匹配，AppB仍有204个非FF字节。结果见同目录result.txt。未擦写，未改源码，保持目标在app_a_check暂停。未来当前APPA镜像加载8000..A7B3，4KiB扇区覆盖8000..AFFF，需确认按扇区烧录保留Boot/AppB。
