#include "power.h"

/* 电源状态，目前只有运行态 */
static PowerState_t s_pwr_state = POWER_RUN;
static uint32_t s_pwr_last_input   = 0U; /* 最后一次输入时刻（ms）       */
static uint32_t s_pwr_guard_until  = 0U; /* 唤醒后吞输入的截止时刻（ms） */
static uint8_t s_pwr_panel_on      = 1U; /* 面板当前是否亮               */
static uint8_t s_pwr_ready         = 0U; /* 0 = 还没记过计时起点         */

/**
 * @brief  真正给面板发 0xAE(熄屏)/0xAF(亮屏)
 * @param  on 1 = 点亮，0 = 熄屏
 */
static void pwr_panel_apply(uint8_t on)
{
        if (on != 0U)
        {
                if (s_pwr_panel_on == 0U)
                {
                        s_pwr_panel_on = 1U;
                        ssd1306_WriteCommand(0xAF); /* Display ON  */
                        ssd1306_FlushAll();
                }
        }
        else if (s_pwr_panel_on != 0U)
        {
                s_pwr_panel_on = 0U;
                ssd1306_WriteCommand(0xAE); /* Display OFF */
        }
}

/**
 * @brief  电源模块初始化：复位计时起点并点亮面板
 */
void power_init(void)
{
        s_pwr_state       = POWER_RUN;
        s_pwr_last_input  = HAL_GetTick();
        s_pwr_guard_until = 0U;
        s_pwr_panel_on    = 1U;
        s_pwr_ready       = 1U;
}

/**
 * @brief  电源节拍，空闲超时就熄屏，有输入就按需点亮
 */
void power_tick(void)
{
        /* 当前时刻(ms) */
        uint32_t now;

        if (s_pwr_ready == 0U)
        {
                power_init(); /* 第一次调用：以当前作为计时起点 */
                return;
        }

        now = HAL_GetTick();

        if ((s_pwr_state == POWER_RUN) &&
            ((uint32_t)(now - s_pwr_last_input) >= POWER_SCREEN_OFF_MS))
        {
                s_pwr_state = POWER_SCREEN_OFF;
        }
}

/**
 * @brief  当前电源状态
 */
PowerState_t power_state(void)
{
        return s_pwr_state;
}

/**
 * @brief  外部原因点亮屏幕（闹钟等），并重新开始空闲计时
 */
void power_screen_wake(void)
{
        s_pwr_state      = POWER_RUN;
        s_pwr_last_input = HAL_GetTick();
}

/**
 * @brief  输入门：熄屏状态下第一次输入只负责唤醒，不传给菜单
 * @retval 1 = 这次输入被吞掉，0 = 正常交给菜单
 */
uint8_t power_input_absorb(void)
{
        uint32_t now = HAL_GetTick();

        /* 屏幕正黑着，那这一条输入只负责唤醒，不进菜单 */
        if (s_pwr_state != POWER_RUN)
        {
                s_pwr_state       = POWER_RUN;
                s_pwr_last_input  = now;
                s_pwr_guard_until = now + POWER_WAKE_GUARD_MS;
                return 1U;
        }

        /* 唤醒后的保护窗：EC11 一格会连发好几条，全部忽略 */
        if ((int32_t)(now - s_pwr_guard_until) < 0)
        {
                s_pwr_last_input = now;
                return 1U;
        }

        s_pwr_last_input = now;
        return 0U;
}

/**
 * @brief  持 I2C 锁时把面板亮/灭的目标状态同步下去
 */
void power_panel_sync(void)
{
        pwr_panel_apply((s_pwr_state == POWER_SCREEN_OFF) ? 0U : 1U);
}


