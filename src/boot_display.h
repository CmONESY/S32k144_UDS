#ifndef BOOT_DISPLAY_H
#define BOOT_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

void boot_display_init(void);
void boot_display_poll(uint32_t now, uint8_t session, bool unlocked);
void boot_display_deinit(void);

#endif
