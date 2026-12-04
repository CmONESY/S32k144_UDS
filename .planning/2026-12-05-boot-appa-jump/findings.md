# Findings & Decisions

## Requirements
-

## Research Findings
- 用户已上板确认：冷启动运行 Boot，单独烧 APPA 后 KEY1 能使黄灯翻转，地址基础检查通过。
- 两工程 startup_S32K144.S 均先 cpsid i，初始化栈/RAM/SystemInit/init_data_bss，最后 cpsie i 再 main。APPA 不需要另加开中断代码。
- init_data_bss 会把 APPA 自己的向量表复制到 RAM 并更新 VTOR，确保 INT_SYS_InstallHandler 使用 App 的表。
- 当前 Boot 初始化 LPIT0 ch0、FlexCAN0、OSIF SysTick；交接必须停掉这些硬件并清理 NVIC/PendSV/SysTick pending。
- 当前 SDK 使用 S32_SCB/S32_NVIC/S32_SysTick 命名，无 CMSIS __set_MSP。使用 SDK 中断宏和很短的 GCC naked 汇编助手。
- 不能在普通 C 函数里改 MSP 后继续访问旧栈。交接助手只使用寄存器；App Reset_Handler 也会清零重建 RAM，不能返回 Boot。
- KEY1 上拉，高电平为松开；原 key_last=0 会在启动首次扫描触发上升沿。改为初始松开状态，并做20ms消抖。

## Technical Decisions
| Decision | Rationale |
|----------|-----------|

## Issues Encountered
| Issue | Resolution |
|-------|------------|

## Resources
-
