#include "ui_display.h"


/**
 * @brief  在指定行写一行文本
 */
void ui_line(uint8_t row, const char* s)
{
        /* 行文本缓冲 */
        char line[22];
        /* 列下标 */
        uint8_t i;

        for (i = 0U; (i < 21U) && (s[i] != '\0'); i++)
        {
                line[i] = s[i];
        }
        for (; i < 21U; i++)
        {
                line[i] = ' ';
        }
        line[21] = '\0';

        ssd1306_SetCursor(0U, row);
        ssd1306_WriteString(line);
}

/**
 * @brief  清空列表区所有行（切页前先擦干净，避免残留）
 */
void ui_clear_rows(void)
{
        /* 行号 */
        uint8_t r;

        for (r = 0U; r <= 6U; r++)
        {
                ui_line((uint8_t)r, "");
        }
}

/**
 * @brief  把浮点值格式化成对齐的定长文本（带前缀标签和符号）
 * @param  dst 输出缓冲
 * @param  n   dst 容量
 * @param  tag 前缀标签（可为 NULL）
 * @param  v   待格式化的原始值
 * @param  dec 小数位数
 * @param  width 数值部分的显示宽度
 * @param  tail 后缀字符串(单位)
 */
void fmt_fix(char* dst, size_t n, const char* tag, float v,
                    unsigned dec, unsigned width, const char* tail)
{
        /* 数值部分的文本 */
        char num[16];
        long scale = (dec == 3U) ? 1000L : 10L;
        long s     = (long)((v * (float)scale) + ((v >= 0.0f) ? 0.5f : -0.5f));
        long ip    = s / scale;
        long fp    = s % scale;
        /* 符号字符串，正负号 */
        const char* sign = "";

        if (fp < 0)
        {
                fp = -fp;
        }

        if ((s < 0) && (ip == 0))
        {
                sign = "-";
        }

        if (dec == 3U)
        {
                snprintf(num, sizeof(num), "%s%ld.%03ld", sign, ip, fp);
        }
        else
        {
                snprintf(num, sizeof(num), "%s%ld.%ld", sign, ip, fp);
        }

        if (width == 5U)
        {
                snprintf(dst, n, "%s%5s%s", tag, num, tail);
        }
        else
        {
                snprintf(dst, n, "%s%7s%s", tag, num, tail);
        }
}

/**
 * @brief  ATTITUDE 页：pitch / roll / yaw（度）
 */
void view_attitude(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "ATTITUDE");

        if ((m->sensor != NULL) && (m->sensor_valid != 0U))
        {
                fmt_fix(buf, sizeof(buf), "PITCH", m->sensor->pitch, 1U, 7U, "");
                ui_line(1U, buf);
                fmt_fix(buf, sizeof(buf), "ROLL ", m->sensor->roll, 1U, 7U, "");
                ui_line(3U, buf);
                fmt_fix(buf, sizeof(buf), "YAW  ", m->sensor->yaw, 1U, 7U, "");
                ui_line(5U, buf);
        }
        else
        {
                ui_line(1U, "PITCH      --");
                ui_line(3U, "ROLL       --");
                ui_line(5U, "YAW        --");
        }
}

/**
 * @brief  根据输入的模型绘制对应内容
 */
void ui_view(const AppUiModel_t* m)
{
        ui_clear_rows();

        view_attitude(m);
}


/**
 * @brief  渲染入口
 * @param  m 一帧所需的全部数据
 */
void app_ui_render(const AppUiModel_t* m)
{
        if (m != NULL)
        {
                ui_view(m);
        }
        ssd1306_UpdateScreen();
}