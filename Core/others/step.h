#ifndef SMARTWATCH_STEP_H
#define SMARTWATCH_STEP_H

#include "mpu6050.h"
#include "FreeRTOS.h"

/* 可调参数 */
/* 计步采样周期 20ms */
#define APP_STEPS_SAMPLE_PERIOD_MS 20U
/* 一阶低通系数，越小越平滑、越迟钝 */
#define APP_STEPS_LPF_ALPHA 0.10f
/* 每50个点更新一次计步的阈值 */
#define APP_STEPS_WIN_SAMPLES 50U
/* 窗口幅度门限（g）：max - min 小于它说明这一轮没有抬脚，判为静止 */
#define APP_STEPS_MIN_AMP_G 0.15f
/* 最小步间隔（ms） */
#define APP_STEPS_MIN_INTERVAL_MS 200U
/* 一步的峰值到高点后的回落等待时间，超时说明这不是一步 */
#define APP_STEPS_PEAK_TIMEOUT_MS 600U

/**
 * @brief 计步器内部状态
 */
typedef struct
{
        uint32_t total;            /* 累计步数                        */
        uint32_t accepted;         /* 通过最小间隔检查、计入的步数      */
        uint32_t rejected;         /* 间隔太短被拦掉的候选步            */
        uint32_t abandoned;        /* 相位超时未回落被放弃的次数        */
        uint32_t last_step_ms;     /* 上一步时刻                        */
        uint32_t last_interval_ms; /* 上两步间隔（ms，0 = 还没有）      */
        float filtered;            /* 一阶低通后的合成幅值（g）         */
        float threshold;           /* 当前动态阈值（g，窗口中点）       */
        float win_min;             /* 本窗口 filtered 最小值（g）       */
        float win_max;             /* 本窗口 filtered 最大值（g）       */
        uint16_t win_cnt;          /* 本窗口已采样点数                 */
        uint8_t thr_valid;         /* 1 = 阈值已学到（可以计步）        */
        uint8_t phase;             /* 0 = 等上升沿，1 = 等回落          */
        uint8_t still;             /* 1 = 本窗口幅度不足，判静止        */
} AppStepsInfo_t;

void app_steps_init(void);

uint8_t app_steps_update(const MPU6050_Data* d, uint32_t now_ms);

uint32_t app_steps_get(void);

void app_steps_set(uint32_t steps);

void app_steps_info(AppStepsInfo_t* out);

uint8_t app_steps_is_still(void);

#endif //SMARTWATCH_STEP_H
