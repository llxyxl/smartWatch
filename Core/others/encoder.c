#include "encoder.h"

#include "ui_display.h"

extern TaskHandle_t taskMenuHandle;
/* 编码器接口定时器 TIM3 */
extern TIM_HandleTypeDef htim3;

/* 编码器累计余数，不足一格的计数留到下次 */
static int32_t s_enc_acc = 0;
/* 编码器上电以来的累计原始计数 */
static int32_t s_enc_total = 0;

/* 上一次采到的按键原始电平 */
static uint8_t s_raw_prev = 0U;
/* 去抖稳定后的按键电平（1 = 按下） */
static uint8_t s_stable = 0U;
/* 去抖计数：同一电平连续出现的次数 */
static uint8_t s_cnt = 0U;
/* 1 = 本次长按已经上报过 BTN_LONG */
static uint8_t s_long_sent = 0U;
/* 本次按下的时刻(ms) */
static uint32_t s_press_ms = 0U;

/**
 * @brief  输入模块初始化：以当前电平作为初始状态，复位并启动编码器定时器
 */
void input_init(void)
{
        /* 上电时按键电平（避免开机被误判成一次按/放） */
        uint8_t level = input_button_pressed();

        s_raw_prev  = level;
        s_stable    = level;
        s_cnt       = INPUT_DEBOUNCE_N;
        s_long_sent = 0U;
        s_press_ms  = HAL_GetTick();
        s_enc_acc   = 0;
        s_enc_total = 0;
        __HAL_TIM_SET_COUNTER(&htim3, 0U);
        if (HAL_TIM_Encoder_Start(&htim3, TIM_CHANNEL_ALL) != HAL_OK)
        {
        }
}

/**
 * @brief  按键 EXTI 中断服务，立刻唤醒 taskMenu 去扫描
 */
void input_button_isr(void)
{
        /* 是否需要在中断返回时切任务 */
        BaseType_t woken = pdFALSE;

        if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
        {
                return;
        }

        if (taskMenuHandle != NULL)
        {
                vTaskNotifyGiveFromISR((TaskHandle_t)taskMenuHandle, &woken);
                portYIELD_FROM_ISR(woken);
        }
}

/**
 * @brief  取编码器转过的格数
 * @retval 正/负格数，不足一格的余数留到下次
 */
int16_t input_encoder_delta(void)
{
        /* 本次读到的原始计数增量 */
        int32_t raw;
        /* 分频后的格数 */
        int32_t out;

        raw = (int32_t)(int16_t)__HAL_TIM_GET_COUNTER(&htim3);
        __HAL_TIM_SET_COUNTER(&htim3, 0U);

        s_enc_total += raw;

        s_enc_acc += raw;
        out = s_enc_acc / INPUT_ENC_DIV;
        s_enc_acc -= out * (int32_t)INPUT_ENC_DIV;
        /* 防止编码器A/B相装反 */
#if (INPUT_ENC_INVERT != 0)
        out = -out;
#endif

        return (int16_t)out;
}

void display_encode_input(int16_t out,uint8_t evt)
{
        char out_buf[10];
        snprintf(out_buf,10,"out:%d",out);
        char evt_buf[10];
        snprintf(evt_buf,10,"evt:%u",evt);
        ui_line(10,out_buf);
        ui_line(30,evt_buf);
}

/**
 * @brief  按键扫描，去抖 + 短按/长按识别
 * @retval BTN_NONE / BTN_SHORT / BTN_LONG
 */
uint8_t input_button_scan(void)
{
        /* 当前时刻(ms) */
        uint32_t now = HAL_GetTick();
        /* 本次要上报的按键事件 */
        uint8_t evt = BTN_NONE;
        /* 本次采到的原始电平 */
        uint8_t raw = input_button_pressed();

        if (raw != s_raw_prev) /* 电平改变，重新记录 */
        {
                s_raw_prev = raw;
                s_cnt      = 0U;
        }
        else if (s_cnt < INPUT_DEBOUNCE_N) /* 电平不变，计数+1 */
        {
                s_cnt++;
        }

        if ((s_cnt >= INPUT_DEBOUNCE_N) && (raw != s_stable)) /* 连续两次以上才认为是稳定状态 */
        {
                s_stable = raw;

                if (raw != 0U)
                {
                        s_press_ms  = now;
                        s_long_sent = 0U;
                }
                else
                {
                        /* 按下持续时长(ms)：松开时用它区分短按 */
                        uint32_t dur = now - s_press_ms;

                        if ((s_long_sent == 0U) &&
                            (dur >= INPUT_SHORT_MIN_MS) &&
                            (dur < INPUT_LONG_MS))
                        {
                                evt = BTN_SHORT;
                        }
                }
        }

        if ((s_stable != 0U) && (s_long_sent == 0U) &&
            ((now - s_press_ms) >= INPUT_LONG_MS))
        {
                s_long_sent = 1U;
                evt         = BTN_LONG;
        }

        return evt;
}

/**
 * @brief  读按键原始电平
 * @retval 1 = 按下（PB10 为低），0 = 松开
 */
uint8_t input_button_pressed(void)
{
        return (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_10) == GPIO_PIN_RESET) ? 1U : 0U;
}

/**
 * @brief  编码器上电以来的累计原始计数
 */
int32_t input_encoder_raw(void)
{
        return s_enc_total;
}