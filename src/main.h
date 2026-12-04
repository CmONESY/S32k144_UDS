#ifndef __MAIN__H__
#define __MAIN__H__
#include <stdbool.h>
#include "sdk_project_config.h"

/* 在调试器中观察 g_boot_jump_state，区分检查失败和开始交接。
 * App 启动会重新初始化 RAM，所以跳转后不再依赖此变量。 */
typedef enum {
    BOOT_JUMP_IDLE = 0,
    BOOT_JUMP_INVALID_CONTEXT,
    BOOT_JUMP_INVALID_APP,
    BOOT_JUMP_CAN_DEINIT_FAILED,
    BOOT_JUMP_HANDOFF
} boot_jump_state_t;

extern volatile boot_jump_state_t g_boot_jump_state;

void clock_init(void);
void lpit0(void);
void lpit_init(void);
void key(void);
void can0_init(void);
void led(void);
bool app_a_check(void);
/* 只能在主循环中调用；检查失败时返回，成功后进入 App，不再返回。 */
void boot_jump_app(void);
#endif
