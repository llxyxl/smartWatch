#ifndef SMARTWATCH_UI_DISPLAY_H
#define SMARTWATCH_UI_DISPLAY_H

#include "mpu6050.h"
#include "ssd1306.h"
#include "stdio.h"

typedef struct
{
        const MPU6050_Data* sensor;       /* 最近一帧传感器数据指针   */
        uint8_t sensor_valid;             /* 1 = 传感器数据有效  */
} AppUiModel_t;

void app_ui_render(const AppUiModel_t* m);
void ui_line(uint8_t row, const char* s);
void ui_clear_rows(void);
void fmt_fix(char* dst, size_t n, const char* tag, float v,
                    unsigned dec, unsigned width, const char* tail);
void view_attitude(const AppUiModel_t* m);
void ui_view(const AppUiModel_t* m);

#endif //SMARTWATCH_UI_DISPLAY_H
