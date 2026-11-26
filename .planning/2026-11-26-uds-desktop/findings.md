# Findings & Decisions

## Requirements
-

## Research Findings
-

## Technical Decisions
| Decision | Rationale |
|----------|-----------|

## Issues Encountered
| Issue | Resolution |
|-------|------------|

## Resources
-
- 厂家 VS2019 x64 ControlCAN.dll：PE machine=0x8664；SHA256 6d151f92217983c39a6690ded76b41f86ebad7570bcc27fc9d13f7141425b1e3。
- 已实现独立客户端、ControlCAN、模拟 ECU 与 Qt 界面，15 项协议/状态测试通过。
- 默认网络沙箱下载拒绝；获自动审批后可访问 PyPI。全量 PySide6 下载停滞，改用本项目实际需要的 Essentials。
- Python 实际可用为 Codex bundled 3.12.14 x64；工程内 .venv 隔离，不改系统 Python。
- 源码 Qt 自动按钮流程通过；offscreen 插件初始字体列表为空，现仅在验收模式显式加载系统字体，不安装/复制字体。
- 小窗口截图发现布局压缩重叠，已改为遵守最小尺寸并允许垂直滚动，增加几何断言。
- 厂家 DLL 成功加载并绑定 VCI 函数；在真实 Windows 环境尝试 USB-CAN2 index0 CAN1 打开失败，未发送诊断报文，实板未验证。
