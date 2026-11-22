#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

/* PFlash 分区，所有结束地址均为开区间。 */
#define BOOT_FLASH_START 0x00000000U
#define BOOT_FLASH_END   0x00008000U
#define APP_A_START      0x00008000U
#define APP_B_START      0x00044000U
#define APP_SLOT_SIZE    0x0003C000U
#define PFLASH_END       0x00080000U

#endif
