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

- APPA 由用户维护，已在原始 Makefile 全量构建通过；Flash加载范围[0x8000,0xA79C)，MSP=0x20007000，向量复位入口=0x8401。仍未上板。
- Boot 当前 main 初始化 LPIT、CAN、OSIF SysTick，循环运行 boot_tp_poll/key/led；跳转从主循环执行。
- SDK FLEXCAN_DRV_Deinit 会关闭模块/IRQ，内部硬件ACK等待存在无界循环；复用其芯片相关关闭流程，实板需要定位是否卡在ACK，不能声称硬件交接已通过。
- App沿用NXP启动：屏蔽IRQ，设栈，SystemInit，init_data_bss(复制App向量表到RAM并切VTOR)，开启IRQ，再main。
- 跳转前拒绝中断上下文、非特权/PSP线程及已屏蔽IRQ；向量检查只检查基本地址和对齐，不等同CRC。
- 交接后不返回Boot；MSP切换使用独立.S文件，构建脚本仅Boot目标纳入该汇编。
- 保留现有未提交修改；不写板、不擦除、不改Boot/App链接布局，不把任一现有扇区视为空闲。
