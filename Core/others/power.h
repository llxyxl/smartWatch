#ifndef SMARTWATCH_POWER_H
#define SMARTWATCH_POWER_H

#include "ssd1306.h"

typedef enum
{
        POWER_RUN = 0,   /* 屏亮，正常运行  */
        POWER_SCREEN_OFF /* 2s无输入息屏 */
} PowerState_t;

#define POWER_SCREEN_OFF_MS 10000U /* 无输入多久熄屏（ms）              */
#define POWER_WAKE_GUARD_MS 600U   /* 熄屏唤醒后输入不生效的保护窗（ms）  */

void power_init(void);
void power_tick(void);
PowerState_t power_state(void);
void power_screen_wake(void);
uint8_t power_input_absorb(void);
void power_panel_sync(void);

#endif //SMARTWATCH_POWER_H
