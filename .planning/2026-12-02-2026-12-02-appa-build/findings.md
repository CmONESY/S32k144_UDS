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

APPA缺失LPIT实现。当前链接命令复现4项LPIT_DRV_* undefined reference。GPIO初始化传了指向整个数组的指针，应传首元素指针。LD仍从0开始，本次不改布局、不烧录。
