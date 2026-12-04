#ifndef __MAIN__H__
#define __MAIN__H__
#include <stdbool.h>
#include "sdk_project_config.h"

void clock_init(void);
void lpit0(void);
void lpit_init(void);
void key(void);
void can0_init(void);
void led(void);
bool app_a_check(void);
void boot_jump_app(void);
#endif
