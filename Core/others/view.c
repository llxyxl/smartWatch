#include "view.h"

// TODO 各个视图函数等待实现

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
 * @brief  NOW 页：当前时间/日期
 */
void view_time_now(const AppUiModel_t* m)
{

}

/**
 * @brief  DATE 页：年月日 + 星期
 */
void view_time_date(const AppUiModel_t* m)
{

}

/**
 * @brief  STEPS 页：计步统计
 */
void view_step_stat(const AppUiModel_t* m)
{

}

/**
 * @brief  ACCEL 页：三轴加速度（g）
 */
void view_accel(const AppUiModel_t* m)
{

}

/**
 * @brief  TEMP 页：芯片温度（degC）
 */
void view_temp(const AppUiModel_t* m)
{

}


/**
 * @brief  SPORT-STEPS 页：步数
 */
void view_sport_steps(const AppUiModel_t* m)
{

}

/**
 * @brief  DIST 页：总距离 = 步数 x 步幅
 */
void view_sport_dist(const AppUiModel_t* m)
{

}

/**
 * @brief  KCAL 页：按步数估算消耗
 */
void view_sport_kcal(const AppUiModel_t* m)
{

}

/**
 * @brief  TIME SET 页：年/月/日/时/分 5 个字段 + 光标
 */
void view_time_edit(void)
{

}

/**
 * @brief  ALARM SET 页：时 / 分 两个字段 + 光标，短按到最后一格才提交
 */
void view_alarm_edit(void)
{

}

/**
 * @brief  BT MODE 页：上传格式与文本内容开关
 */
void view_bt_mode(const AppUiModel_t* m)
{

}

/**
 * @brief  BRIGHTNESS 页：亮度档编辑 + 亮度条，确认后写面板对比度寄存器
 */
void view_brightness(void)
{

}

/**
 * @brief  FACTORY RST 页：提示需长按确认，确认后清运行状态
 */
void view_factory(void)
{

}

/**
 * @brief  VBAT 页：电池电压（ADC 采样换算，mV）
 */
void view_vbat(void)
{

}

/**
 * @brief  FW VER 页：固件版本号(BT_APP_FW_VERSION) + 编译日期/时间
 */
void view_fw_ver(const AppUiModel_t* m)
{

}

/**
 * @brief  BT MAC 页：显示蓝牙 MAC
 */
void view_bt_mac(void)
{
        ui_line(0U, "BT MAC");
        ui_line(3U, "00:26:01:02:FC:56");
}

/**
 * @brief  DEBUG 页：7 个子页轮播
 */
void view_debug(const AppUiModel_t* m)
{

}

/**
 * @brief  BT PAIR 页：显示链路是否在线、上传开关状态
 */
void view_bt_pair(const AppUiModel_t* m)
{

}