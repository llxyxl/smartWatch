#include "alarm.h"

extern osEventFlagsId_t evtSystemFlagsHandle;    /* 系统事件标志组 */

/* 闹钟 */
static volatile uint8_t s_alarm_hour       = 0U;      /* 闹钟小时 0..23                    */
static volatile uint8_t s_alarm_min        = 0U;      /* 闹钟分钟 0..59                    */
static volatile uint8_t s_alarm_set        = 0U;      /* 1 = 上位机(0x04)或菜单设过闹钟       */
static volatile uint16_t s_alarm_fired_min = 0xFFFFU; /* 闹钟已触发过的分，避免同一分钟重复报 */
static volatile uint8_t s_alarm_active     = 0U;      /* 1 = 此刻正处于振铃的那一分钟          */
static volatile uint16_t s_alarm_muted_min = 0xFFFFU; /* 被用户按停的那一分钟(h*60+m)，本分钟不再响 */

/* 闹钟设置页的编辑缓冲（时/分，短按到最后一个字段才算提交） */
uint8_t alarm_edit_hour = 0U;
uint8_t alarm_edit_min  = 0U;

/* 振铃情况：1 = 响 */
uint8_t beep_on = 0U;
/* 下一次切换响/停相位的时刻(ms)：0 = 还没开始响 */
uint32_t beep_next_ms = 0U;
/* 闹钟横幅显示截止时刻(ms) */
uint32_t alarm_until = 0U;

/* 闹钟初始化 */
void app_alarm_init(void)
{
        s_alarm_hour        = 0U;
        s_alarm_min         = 0U;
        s_alarm_set         = 0U;
        s_alarm_fired_min   = 0xFFFFU;
        s_alarm_active      = 0U;
        s_alarm_muted_min   = 0xFFFFU;
}

/**
 * @brief  按键/转编码器：立刻停铃，一分钟内不响，横幅消失
 */
void app_alarm_AlarmStop(void)
{
        BtTime_t t;
        uint16_t mid = 0xFFFFU;

        if (BtApp_GetTime(&t) != 0U)
        {
                mid = (uint16_t)(((uint16_t)t.hour * 60U) + (uint16_t)t.min);
        }

        taskENTER_CRITICAL();
        s_alarm_active    = 0U;
        s_alarm_muted_min = mid; /* 只静音这一分钟，下一分钟自动解除 */
        taskEXIT_CRITICAL();

        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);
}

/* 此刻是否处于振铃 */
uint8_t app_alarm_GetAlarmActive(void)
{
        uint8_t v;

        taskENTER_CRITICAL();
        v = s_alarm_active;
        taskEXIT_CRITICAL();

        return v;
}

/**
 * @brief  直接驱动蜂鸣器（PB1：低电平响、高电平停）
 * @param  on 1 = 响，0 = 停
 */
void app_alarm_beep(uint8_t on)
{
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, (on != 0U) ? GPIO_PIN_RESET : GPIO_PIN_SET);
        beep_on = (on != 0U) ? 1U : 0U;
}

/**
 * @brief  闹钟振铃控制
 * @param  now_ms HAL_GetTick()
 */
void app_alarm_beep_tick(uint32_t now_ms)
{
        if (app_alarm_GetAlarmActive() == 0U)
        {
                if (beep_on != 0U)
                {
                        app_alarm_beep(0U); /* 这一分钟过去了/被按停：立刻静音 */
                }
                beep_next_ms = 0U;
                return;
        }

        if (beep_next_ms == 0U)
        {
                app_alarm_beep(1U); /* 刚进入振铃立刻响一次 */
                beep_next_ms = now_ms + APP_ALARM_BEEP_ON_MS;
                return;
        }

        if ((int32_t)(now_ms - beep_next_ms) < 0)
        {
                return; /* 还没到切换相位的时刻 */
        }

        if (beep_on != 0U)
        {
                app_alarm_beep(0U);
                beep_next_ms = now_ms + APP_ALARM_BEEP_OFF_MS;
        }
        else
        {
                app_alarm_beep(1U);
                beep_next_ms = now_ms + APP_ALARM_BEEP_ON_MS;
        }
}

/**
 * @brief  按键/转编码器：立刻停铃，一分钟内不响，横幅消失
 */
void app_alarm_stop(void)
{
        app_alarm_AlarmStop();
        alarm_until  = 0U;
        beep_next_ms = 0U;
        app_alarm_beep(0U);
}

/**
 * @brief  触发闹钟横幅，期间不画普通页面
 */
void app_alarm_banner(void)
{
        alarm_until = HAL_GetTick() + APP_UI_ALARM_BANNER_MS;
}

/**
 *
 * @param hour 闹钟小时
 * @param min 闹钟分钟
 * @return 是否设置过闹钟
 */
uint8_t app_alarm_GetAlarm(uint8_t* hour, uint8_t* min)
{
        uint8_t set;

        taskENTER_CRITICAL();
        set = s_alarm_set;
        if (hour != NULL)
        {
                *hour = s_alarm_hour;
        }
        if (min != NULL)
        {
                *min = s_alarm_min;
        }
        taskEXIT_CRITICAL();

        return set;
}

uint8_t app_alarm_SetAlarm(uint8_t hour, uint8_t min)
{
        if ((hour > 23U) || (min > 59U))
        {
                return 0U;
        }

        taskENTER_CRITICAL();
        s_alarm_hour      = hour;
        s_alarm_min       = min;
        s_alarm_set       = 1U;
        s_alarm_fired_min = 0xFFFFU;
        s_alarm_muted_min = 0xFFFFU;
        s_alarm_active    = 0U;
        taskEXIT_CRITICAL();

        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);

        return 1U;
}

uint8_t app_alarm_houseKeeping(uint8_t* count)
{
        /* 临时变量，获取当前时间 */
        BtTime_t t;
        /* 临时变量，是否被设置闹钟*/
        uint8_t is_set;
        /* 临时变量，记录闹钟设定的时和分 */
        uint8_t a_hour;
        uint8_t a_min;
        /* 如果按停闹钟，应被静音的那一分钟 */
        uint16_t muted;
        /* 当前分钟编号 = 时*60+分，0xFFFF 表示时间无效 */
        uint16_t minute_id = 0xFFFFU;
        /* 1 = 处于应该振铃的时间 */
        uint8_t ringing = 0U;
        /* 1 = 刚刚进入振铃 */
        uint8_t hit = 0U;


        taskENTER_CRITICAL();
        is_set = s_alarm_set;
        a_hour = s_alarm_hour;
        a_min  = s_alarm_min;
        muted  = s_alarm_muted_min;
        taskEXIT_CRITICAL();

        /* 振铃条件：时、分同时等于闹钟时间 */
        if ((is_set != 0U) && (BtApp_GetTime(&t) != 0U))
        {
                minute_id = (uint16_t)(((uint16_t)t.hour * 60U) + (uint16_t)t.min);

                if (minute_id == muted)
                {

                }
                else if ((t.hour == a_hour) && (t.min == a_min))
                {
                        ringing = 1U;

                        if (minute_id != s_alarm_fired_min)
                        {
                                s_alarm_fired_min = minute_id; /* 同一分钟只记录一次闹钟命中次数 */
                                hit               = 1U;
                                (*count)++;
                        }
                }
                else
                {
                        /* 时或分不匹配 */
                }
        }

        taskENTER_CRITICAL();
        s_alarm_active = ringing;
        if (minute_id != muted)
        {
                s_alarm_muted_min = 0xFFFFU; /* 被按停的时间内停止振铃 */
        }
        taskEXIT_CRITICAL();
        return hit;
}