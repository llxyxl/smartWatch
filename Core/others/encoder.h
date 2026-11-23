#ifndef SMARTWATCH_ENCODER_H
#define SMARTWATCH_ENCODER_H

#include "FreeRTOS.h"
#include "cmsis_os.h"
#include "stm32f1xx_hal.h"

#define APP_INPUT_ENC_DIV 4        /* 每 4 个原始计数算一格，EC11 4 倍频 */
#define APP_INPUT_ENC_INVERT 0     /* 旋转方向反转开关，0 = 不反转，装反了改成 1  */
#define APP_INPUT_DEBOUNCE_N 2U    /* 同一电平连续出现 2 次才认为稳定 */
#define APP_INPUT_SHORT_MIN_MS 30U /* 稳定后至少按住 30 ms 才算一次短按            */
#define APP_INPUT_LONG_MS 1000U    /* 按住 >= 1000 ms 算长按      */

#define BTN_NONE 0U  /* 无事件 */
#define BTN_SHORT 1U /* 短按  */
#define BTN_LONG 2U  /* 长按   */

/* 菜单任务的输入消息：编码器增量+按键事件 */
typedef struct
{
        int16_t delta;    /* 本次编码器增量 */
        uint8_t button;   /* 按键事件码 BTN_NONE / BTN_SHORT / BTN_LONG  */
        uint8_t reserved; /* 保留/对齐字节 */
} MenuMsg;

void app_input_init(void);

void app_input_button_isr(void);

int16_t app_input_encoder_delta(void);

uint8_t app_input_button_scan(void);

uint8_t app_input_button_pressed(void);

int32_t app_input_encoder_raw(void);

#endif //SMARTWATCH_ENCODER_H
