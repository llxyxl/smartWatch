#include "step.h"
#include "math.h"
#include "task.h"

static AppStepsInfo_t s_info;

static volatile uint32_t s_total = 0U;
/* 1 = 计步器判定静止 */
static volatile uint8_t s_still = 1U;

/**
 * @brief  计步模块复位
 */
void app_steps_init(void)
{
        s_info.total            = 0U;
        s_info.accepted         = 0U;
        s_info.rejected         = 0U;
        s_info.abandoned        = 0U;
        s_info.last_step_ms     = 0U;
        s_info.last_interval_ms = 0U;
        s_info.filtered         = 1.0f; /* 静止时合成加速度约 1 g */
        s_info.threshold        = 0.0f;
        s_info.win_min          = 0.0f;
        s_info.win_max          = 0.0f;
        s_info.win_cnt          = 0U;
        s_info.thr_valid        = 0U; /* 还没学到阈值：先不计步 */
        s_info.phase            = 0U;
        s_info.still            = 1U;
        s_total                 = 0U;
        s_still                 = 1U;
}

/**
 * @brief  计步算法主循环：低通滤波，动态阈值，峰值检测
 * @param  d       本次传感器数据（用合成加速度幅值）
 * @param  now_ms  当前时刻(ms)
 * @retval 1 = 这一拍计到一步；0 = 没有
 */
uint8_t app_steps_update(const MPU6050_Data* d, uint32_t now_ms)
{
        /* 上一次峰值（进入高位）的时刻，用于判断一直不回落 */
        static uint32_t last_peak_ms = 0U;
        /* 合成加速度幅值 */
        float mag;
        /* 峰值幅度 */
        float amp;
        /* 本拍是否计到一步 */
        uint8_t stepped = 0U;

        if (d == NULL)
        {
                return 0U;
        }

        /* 合成幅值（g）*/
        mag = sqrtf((d->accel_x * d->accel_x) +
                    (d->accel_y * d->accel_y) +
                    (d->accel_z * d->accel_z));

        /* 一阶低通 */
        s_info.filtered += APP_STEPS_LPF_ALPHA * (mag - s_info.filtered);

        /* 窗口统计 */
        if (s_info.win_cnt == 0U)
        {
                s_info.win_min = s_info.filtered;
                s_info.win_max = s_info.filtered;
                s_info.win_cnt = 1U;
        }
        else
        {
                if (s_info.filtered < s_info.win_min)
                {
                        s_info.win_min = s_info.filtered;
                }
                if (s_info.filtered > s_info.win_max)
                {
                        s_info.win_max = s_info.filtered;
                }
                s_info.win_cnt++;
        }

        if (s_info.win_cnt >= APP_STEPS_WIN_SAMPLES)
        {
                amp = s_info.win_max - s_info.win_min;

                if (amp >= APP_STEPS_MIN_AMP_G)
                {
                        /* 这一轮确实有抬脚峰，阈值取窗口中点 */
                        s_info.threshold = (s_info.win_max + s_info.win_min) * 0.5f;
                        s_info.thr_valid = 1U;
                        s_info.still     = 0U;
                }
                else
                {
                        /* 幅度不够，保持上一次的阈值 */
                        s_info.still = 1U;
                }

                s_info.win_min = s_info.filtered;
                s_info.win_max = s_info.filtered;
                s_info.win_cnt = 0U;
        }

        s_still = s_info.still;

        /* 峰值检测，跨过阈值算一步，必须回落到阈值以下才解锁下一拍 */
        if ((s_info.thr_valid != 0U) && (s_info.still == 0U))
        {
                if (s_info.phase == 0U)
                {
                        /* 相位 0：等上升沿） */
                        if (s_info.filtered > s_info.threshold)
                        {
                                s_info.phase = 1U;
                                last_peak_ms = now_ms;
                        }
                }
                else if (s_info.filtered <= s_info.threshold)
                {
                        /* 相位 1：回落过阈值，在回落时计数 */
                        /* 距上一步的间隔(ms) */
                        uint32_t interval = now_ms - s_info.last_step_ms;

                        s_info.phase = 0U;

                        if (interval >= APP_STEPS_MIN_INTERVAL_MS)
                        {
                                if (s_info.last_step_ms != 0U)
                                {
                                        s_info.last_interval_ms = interval;
                                }
                                s_info.last_step_ms = now_ms;
                                s_info.accepted++;

                                taskENTER_CRITICAL();
                                s_total++;
                                taskEXIT_CRITICAL();

                                stepped = 1U;
                        }
                        else
                        {
                                s_info.rejected++; /* 走得太快，判成抖动 */
                        }
                }
                else if ((now_ms - last_peak_ms) > APP_STEPS_PEAK_TIMEOUT_MS)
                {
                        /* 一直不回落 */
                        s_info.phase = 0U;
                        s_info.abandoned++;
                }
        }
        else if (s_info.phase != 0U)
        {
                /* 刚进入静止 / 阈值失效，清掉半路状态 */
                s_info.phase = 0U;
        }

        s_info.total = s_total;

        return stepped;
}

/**
 * @brief  读当前步数（临界区内取值）
 */
uint32_t app_steps_get(void)
{
        /* 步数 */
        uint32_t v;

        taskENTER_CRITICAL();
        v = s_total;
        taskEXIT_CRITICAL();

        return v;
}

/**
 * @brief  直接设置步数
 * @param  steps 新的步数
 */
void app_steps_set(uint32_t steps)
{
        taskENTER_CRITICAL();
        s_total = steps;
        taskEXIT_CRITICAL();

        s_info.total = steps;
}

/**
 * @brief  取计步诊断信息
 * @param  out 输出结构体，为 NULL 时什么都不做
 */
void app_steps_info(AppStepsInfo_t* out)
{
        if (out != NULL)
        {
                *out = s_info;
        }
}

/**
 * @brief  计步器是否判定为静止
 * @retval 1 = 静止
 */
uint8_t app_steps_is_still(void)
{
        return s_still;
}
