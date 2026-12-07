#include "view.h"

extern uint8_t s_item_cur;
extern uint8_t alarm_edit_hour;
extern uint8_t alarm_edit_min;
extern BtTime_t time_edit;
extern uint8_t debug_sub;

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
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "TIME NOW");

        switch (BtApp_GetTimeSource())
        {
                case BT_APP_TIME_SRC_FLASH:
                        ui_line(2U, ((BtApp_GetTimeOrigin() & TIME_STORE_FLAG_BROWNOUT) != 0U)
                                        ? "SRC FLASH PVD"
                                        : "SRC FLASH");
                        break;
                case BT_APP_TIME_SRC_PRESET:
                        ui_line(2U, "SRC PRESET");
                        break;
                case BT_APP_TIME_SRC_HOST:
                        ui_line(2U, "SRC HOST");
                        break;
                default:
                        ui_line(2U, "");
                        break;
        }
        {
                /* 累计保存时间条数 */
                uint32_t saves = 0U;
                /* 累计擦页次数 */
                uint32_t erases = 0U;
                /* 最新记录距现在的秒数 */
                uint32_t age = 0U;

                if (BtApp_GetStoreInfo(&saves, &erases, &age) != 0U)
                {
                        unsigned long n = (unsigned long)(saves % 1000U);

                        if (age < 60U)
                        {
                                snprintf(buf, sizeof(buf), "SAV %lu  AGE %lus",
                                         n, (unsigned long)age);
                        }
                        else if (age < 3600U)
                        {
                                snprintf(buf, sizeof(buf), "SAV %lu  AGE %lum",
                                         n, (unsigned long)(age / 60U));
                        }
                        else
                        {
                                snprintf(buf, sizeof(buf), "SAV %lu  AGE %luh",
                                         n, (unsigned long)(age / 3600U));
                        }
                }
                else
                {
                        snprintf(buf, sizeof(buf), "STORE EMPTY (NO SYNC)");
                }

                ui_line(4U, buf);
        }

        if ((m->time != NULL) && (m->time_valid != 0U))
        {
                snprintf(buf, sizeof(buf), "%02u:%02u:%02u",
                         (unsigned int)m->time->hour,
                         (unsigned int)m->time->min,
                         (unsigned int)m->time->sec);
                ui_line(1U, buf);

                snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
                         (unsigned int)(2000U + (unsigned int)m->time->year),
                         (unsigned int)m->time->mon,
                         (unsigned int)m->time->day);
                ui_line(3U, buf);

                ui_line(5U, "NO RTC (BY DESIGN)");
        }
        else
        {
                ui_line(1U, "TIME NOT SYNCED");
                ui_line(3U, "WAIT HOST 0x01");
                ui_line(5U, "USE 1.TIME>TIME SET");
        }
}


/**
 * @brief  DATE 页：年月日 + 星期
 */
void view_time_date(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "DATE");

        if ((m->time != NULL) && (m->time_valid != 0U))
        {
                snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
                         (unsigned int)(2000U + (unsigned int)m->time->year),
                         (unsigned int)m->time->mon,
                         (unsigned int)m->time->day);
                ui_line(1U, buf);
        }
        else
        {
                ui_line(1U, "---- -- --");
        }

        ui_line(3U, "");
        ui_line(5U, "");
}


/**
 * @brief  STEPS 页：计步统计
 */
void view_step_stat(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "STEP STAT");

        snprintf(buf, sizeof(buf), "TOTAL %lu", (unsigned long)m->steps);
        ui_line(1U, buf);

        if (m->steps_info != NULL)
        {
                snprintf(buf, sizeof(buf), "OK %lu REJ %lu",
                         (unsigned long)m->steps_info->accepted,
                         (unsigned long)m->steps_info->rejected);
                ui_line(3U, buf);

                snprintf(buf, sizeof(buf), "GAP %lu ms",
                         (unsigned long)m->steps_info->last_interval_ms);
                ui_line(5U, buf);
        }
        else
        {
                ui_line(3U, "");
                ui_line(5U, "");
        }
}


/**
 * @brief  ACCEL 页：三轴加速度（g）
 */
void view_accel(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "ACCEL g");

        if ((m->sensor != NULL) && (m->sensor_valid != 0U))
        {
                fmt_fix(buf, sizeof(buf), "X ", m->sensor->accel_x, 3U, 7U, "");
                ui_line(1U, buf);
                fmt_fix(buf, sizeof(buf), "Y ", m->sensor->accel_y, 3U, 7U, "");
                ui_line(3U, buf);
                fmt_fix(buf, sizeof(buf), "Z ", m->sensor->accel_z, 3U, 7U, "");
                ui_line(5U, buf);
        }
        else
        {
                ui_line(1U, "X      --");
                ui_line(3U, "Y      --");
                ui_line(5U, "Z      --");
        }
}


/**
 * @brief  TEMP 页：芯片温度（degC）
 */
void view_temp(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "TEMP");

        if ((m->sensor != NULL) && (m->sensor_valid != 0U))
        {
                fmt_fix(buf, sizeof(buf), "", m->sensor->temp, 1U, 5U, " C");
                ui_line(1U, buf);
        }
        else
        {
                ui_line(1U, "  --.- C");
        }

        snprintf(buf, sizeof(buf), "%s %s", MPU6050_ChipName(mpu6050_diag.who_am_i),
                 (mpu6050_diag.init_result == 0U) ? "OK" : "FAIL");
        ui_line(3U, buf);

        ui_line(5U, "");
}


/**
 * @brief  SPORT-STEPS 页：步数
 */
void view_sport_steps(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "SPORT STEPS");

        snprintf(buf, sizeof(buf), "%lu", (unsigned long)m->steps);
        ui_line(1U, buf);

        ui_line(3U, (m->still != 0U) ? "STATE STILL" : "STATE MOVING");
        ui_line(5U, "SINCE BOOT/SYNC");
}


/**
 * @brief  DIST 页：总距离 = 步数 x 步幅
 */
void view_sport_dist(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];
        /* 总距离（厘米） */
        uint32_t cm = m->steps * APP_UI_STRIDE_CM;

        ui_line(0U, "SPORT DIST");

        snprintf(buf, sizeof(buf), "%lu.%02lu m",
                 (unsigned long)(cm / 100U), (unsigned long)((cm % 100U) / 10U));
        ui_line(1U, buf);

        snprintf(buf, sizeof(buf), "%lu cm/step", (unsigned long)APP_UI_STRIDE_CM);
        ui_line(3U, buf);

        snprintf(buf, sizeof(buf), "FROM %lu STEPS", (unsigned long)m->steps);
        ui_line(5U, buf);
}


/**
 * @brief  KCAL 页：按步数估算消耗
 */
void view_sport_kcal(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];
        uint32_t c100 = (m->steps * APP_UI_KCAL_PER_STEP_MILLI) / 10U;

        ui_line(0U, "SPORT KCAL");

        snprintf(buf, sizeof(buf), "%lu.%02lu kcal",
                 (unsigned long)(c100 / 100U), (unsigned long)(c100 % 100U));
        ui_line(1U, buf);

        snprintf(buf, sizeof(buf), "FROM %lu STEPS", (unsigned long)m->steps);
        ui_line(3U, buf);

        ui_line(5U, "ESTIMATE ONLY");
}


/**
 * @brief  TIME SET 页：年/月/日/时/分 5 个字段 + 光标，确认后 BtApp_SetTime()
 */
void view_time_edit(void)
{
        /* 提示行缓冲 */
        char buf[40];
        /* 年字段文本 */
        char f0[5];
        /* 月字段文本 */
        char f1[5];
        /* 日字段文本 */
        char f2[5];
        /* 时字段文本 */
        char f3[5];
        /* 分字段文本 */
        char f4[5];
        /* 光标所在字段 */
        uint8_t cur = s_item_cur;

        ui_line(0U, "TIME SET");

        ui_field_text(f0, cur, APP_UI_TF_YEAR, (unsigned int)time_edit.year);
        ui_field_text(f1, cur, APP_UI_TF_MON, (unsigned int)time_edit.mon);
        ui_field_text(f2, cur, APP_UI_TF_DAY, (unsigned int)time_edit.day);
        snprintf(buf, sizeof(buf), "%s-%s-%s", f0, f1, f2);
        ui_line(1U, buf);

        ui_field_text(f3, cur, APP_UI_TF_HOUR, (unsigned int)time_edit.hour);
        ui_field_text(f4, cur, APP_UI_TF_MIN, (unsigned int)time_edit.min);
        snprintf(buf, sizeof(buf), "%s:%s", f3, f4);
        ui_line(3U, buf);

        snprintf(buf, sizeof(buf), "FIELD %u/%u", (unsigned int)(cur + 1U),
                 (unsigned int)APP_UI_TF_COUNT);
        ui_line(5U, buf);
}


/**
 * @brief  ALARM SET 页：时 / 分 两个字段 + 光标，短按到最后一格才提交
 */
void view_alarm_edit(void)
{
        /* 行文本缓冲 */
        char buf[40];
        /* 时字段文本 */
        char f0[5];
        /* 分字段文本 */
        char f1[5];
        /* 光标所在字段 */
        uint8_t cur = s_item_cur;
        /* 已生效闹钟的时 */
        uint8_t set_hour = 0U;
        /* 已生效闹钟的分 */
        uint8_t set_min = 0U;

        ui_line(0U, "ALARM SET");

        ui_field_text(f0, cur, APP_UI_AF_HOUR, (unsigned int)alarm_edit_hour);
        ui_field_text(f1, cur, APP_UI_AF_MIN, (unsigned int)alarm_edit_min);
        snprintf(buf, sizeof(buf), "    %s : %s", f0, f1);
        ui_line(2U, buf);

        snprintf(buf, sizeof(buf), "FIELD %u/%u", (unsigned int)(cur + 1U),
                 (unsigned int)APP_UI_AF_COUNT);
        ui_line(4U, buf);

        if (BtApp_GetAlarm(&set_hour, &set_min) != 0U)
        {
                snprintf(buf, sizeof(buf), "ARMED %02u:%02u",
                         (unsigned int)set_hour, (unsigned int)set_min);
        }
        else
        {
                snprintf(buf, sizeof(buf), "NOT SET");
        }
        ui_line(5U, buf);

        ui_line(6U, "SHORT=OK LONG=QUIT");
}

/**
 * @brief  BT MODE 页：上传格式与文本内容开关
 */
void view_bt_mode(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];
        /* 文本行周期(ms) */
        uint32_t period = BT_APP_TEXT_PERIOD_MS;

        ui_line(0U, "BT MODE");

        snprintf(buf, sizeof(buf), "FORMAT %s",
                 (BtApp_GetTextMode() == BT_APP_MODE_TEXT) ? "TEXT" : "HEX");
        ui_line(1U, buf);

        snprintf(buf, sizeof(buf), "SEND   %lu.%lu s",
                 (unsigned long)(period / 1000U),
                 (unsigned long)((period % 1000U) / 100U));
        ui_line(3U, buf);

        snprintf(buf, sizeof(buf), "UPLOAD %s LINK %s",
                 (m->upload_on != 0U) ? "ON" : "OFF",
                 (m->link_ok != 0U) ? "ON" : "OFF");
        ui_line(5U, buf);
}


/**
 * @brief  BRIGHTNESS 页：亮度档编辑 + 亮度条，确认后写面板对比度寄存器
 */
void view_brightness(void)
{
        /* 行文本缓冲 */
        char buf[40];
        /* 亮度条（10 格） */
        char bar[11];
        /* 循环下标 */
        uint8_t i;
        uint8_t n  = (uint8_t)s_item_cur;
        uint8_t on = (uint8_t)(((uint32_t)(n + 1U) * 10U) / (uint32_t)APP_UI_BRIGHT_LEVELS);

        for (i = 0U; i < 10U; i++)
        {
                bar[i] = (i < on) ? '#' : '-';
        }
        bar[10] = '\0';

        ui_line(0U, "BRIGHTNESS");

        snprintf(buf, sizeof(buf), "LEVEL %u/%u",
                 (unsigned int)(n + 1U), (unsigned int)APP_UI_BRIGHT_LEVELS);
        ui_line(1U, buf);

        snprintf(buf, sizeof(buf), "[%s]", bar);
        ui_line(3U, buf);

        ui_line(5U, "LIVE PREVIEW");
}


/**
 * @brief  FACTORY RST 页：提示需长按确认，确认后清运行状态
 */
void view_factory(void)
{
        ui_line(0U, "FACTORY RESET?");

        ui_cursor_row(1U, (s_item_cur == 0U) ? ">" : " ", "CANCEL");
        ui_cursor_row(3U, (s_item_cur != 0U) ? ">" : " ", "ERASE ALL");

        ui_line(5U, "STEPS/UP/BRIGHT");
}

/**
 * @brief  VBAT 页：电池电压（ADC 采样换算，mV）
 */
void view_vbat(void)
{
        ui_line(0U, "VBAT");
        ui_line(1U, "N/A");
        ui_line(3U, "NO ADC CHANNEL");
        ui_line(5U, "NEED HW DIVIDER");
}

/**
 * @brief  FW VER 页：固件版本号(BT_APP_FW_VERSION)
 */
void view_fw_ver(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "FIRMWARE");

        snprintf(buf, sizeof(buf), "BT APP 0x%02X", (unsigned int)BT_APP_FW_VERSION);
        ui_line(1U, buf);

        snprintf(buf, sizeof(buf), "UPTIME %lu s", (unsigned long)m->uptime_s);
        ui_line(3U, buf);

        ui_line(5U, "PROTO 0x01-0x06");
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
        /* 行文本缓冲 */
        char buf[24];
        /* 故障现场快照（永不为 NULL） */
        const FaultInfo_t* f = AppFault_GetInfo();

        if (m->stats == NULL)
        {
                return;
        }

        ui_line(1U, "");
        ui_line(3U, "");
        ui_line(5U, "");

        switch (debug_sub)
        {
                case 0U:
                        ui_line(0U, "DEBUG 1/7 UP(s)");
                        snprintf(buf, sizeof(buf), "%lu", (unsigned long)m->uptime_s);
                        ui_line(2U, buf);

                        snprintf(buf, sizeof(buf), "HEAP %lu/%lu",
                                 (unsigned long)m->stats->heap_free,
                                 (unsigned long)m->stats->heap_min);
                        ui_line(4U, buf);

                        snprintf(buf, sizeof(buf), "STK %lu %lu %lu",
                                 (unsigned long)m->stats->stack_free[0],
                                 (unsigned long)m->stats->stack_free[1],
                                 (unsigned long)m->stats->stack_free[2]);
                        ui_line(6U, buf);
                        break;

                case 1U:
                        ui_line(0U, "DEBUG 2/7");
                        snprintf(buf, sizeof(buf), "LOST%lu ER%lu",
                                 (unsigned long)m->stats->rx_lost_bytes,
                                 (unsigned long)m->stats->rx_errors);
                        ui_line(2U, buf);

                        snprintf(buf, sizeof(buf), "DR%lu TO%lu",
                                 (unsigned long)m->stats->tx_drop,
                                 (unsigned long)m->stats->tx_timeout);
                        ui_line(4U, buf);

                        snprintf(buf, sizeof(buf), "UE%lu RS%lu",
                                 (unsigned long)m->stats->uart_err,
                                 (unsigned long)m->stats->rx_resync);
                        ui_line(6U, buf);
                        break;

                case 2U:
                        ui_line(0U, "DEBUG 3/7");
                        snprintf(buf, sizeof(buf), "STK2 %lu %lu %lu",
                                 (unsigned long)m->stats->stack_free[3],
                                 (unsigned long)m->stats->stack_free[4],
                                 (unsigned long)m->stats->stack_free[5]);
                        ui_line(2U, buf);

                        snprintf(buf, sizeof(buf), "MPUE%lu ALV%04X",
                                 (unsigned long)m->stats->mpu_read_err,
                                 (unsigned int)m->stats->alive_mask);
                        ui_line(4U, buf);

                        snprintf(buf, sizeof(buf), "RSF%02X CMD%lu/%02X",
                                 (unsigned int)(m->stats->reset_flags & 0xFFU),
                                 (unsigned long)m->stats->cmd_frames,
                                 (unsigned int)m->stats->last_cmd);
                        ui_line(6U, buf);
                        break;

                case 4U:
                        ui_line(0U, "DEBUG 5/7 TS");
                        snprintf(buf, sizeof(buf), "SAV%lu ERS%lu BAD%lu",
                                 (unsigned long)BtApp_GetStats()->time_saves,
                                 (unsigned long)BtApp_GetStats()->time_erases,
                                 (unsigned long)BtApp_GetStats()->time_bad);
                        ui_line(2U, buf);

                        snprintf(buf, sizeof(buf), "WER%lu RST%lu PRE%lu",
                                 (unsigned long)BtApp_GetStats()->time_save_errs,
                                 (unsigned long)BtApp_GetStats()->time_restores,
                                 (unsigned long)BtApp_GetStats()->time_presets);
                        ui_line(4U, buf);

                        snprintf(buf, sizeof(buf), "BRN%lu OK%lu ORG %s",
                                 (unsigned long)BtApp_GetStats()->time_brownouts,
                                 (unsigned long)BtApp_GetStats()->time_brownout_saves,
                                 ((BtApp_GetTimeOrigin() & TIME_STORE_FLAG_BROWNOUT) != 0U) ? "PVD" : "TICK");
                        ui_line(6U, buf);
                        break;

                case 5U:
                        /* 上次复位前的故障现场（前半）：状态寄存器 + 出错指令地址 */
                        ui_line(0U, "DEBUG 6/7 HF");
                        if (f->valid == 0U)
                        {
                                ui_line(2U, "NO FAULT");
                                ui_line(4U, "");
                                ui_line(6U, "");
                                break;
                        }

                        snprintf(buf, sizeof(buf), "CFSR %08lX", (unsigned long)f->cfsr);
                        ui_line(2U, buf);

                        snprintf(buf, sizeof(buf), "HFSR %08lX", (unsigned long)f->hfsr);
                        ui_line(4U, buf);

                        snprintf(buf, sizeof(buf), "PC   %08lX", (unsigned long)f->pc);
                        ui_line(6U, buf);
                        break;

                case 6U:
                        /* 上次复位前的故障现场（后半）：故障地址、类型、本次复位来源 */
                        ui_line(0U, "DEBUG 7/7 HF");
                        if (f->valid != 0U)
                        {
                                snprintf(buf, sizeof(buf), "BFAR %08lX", (unsigned long)f->bfar);
                                ui_line(2U, buf);

                                snprintf(buf, sizeof(buf), "KIND %s", ui_fault_kind_name(f->kind));
                                ui_line(4U, buf);
                        }
                        else
                        {
                                ui_line(2U, "NO FAULT");
                                ui_line(4U, "");
                        }

                        /* RSF 低 8 位里的 0x04 = RCC_FLAG_SFTRST：本次就是故障软复位 */
                        snprintf(buf, sizeof(buf), "RSF %02X %s",
                                 (unsigned int)(m->stats->reset_flags & 0xFFU),
                                 ((m->stats->reset_flags & 0x04U) != 0U) ? "SW" : "HW");
                        ui_line(6U, buf);
                        break;

                default:
                        ui_line(0U, "DEBUG 4/7 RAW");
                        snprintf(buf, sizeof(buf), "RXB%lu NSE%lu",
                                 (unsigned long)m->stats->rx_bytes,
                                 (unsigned long)m->stats->rx_noise);
                        ui_line(2U, buf);

                        snprintf(buf, sizeof(buf), "REA%lu TXE%lu RXO%lu",
                                 (unsigned long)m->stats->uart_rearm,
                                 (unsigned long)m->stats->tx_err,
                                 (unsigned long)m->stats->rx_timeouts);
                        ui_line(4U, buf);

                        snprintf(buf, sizeof(buf), "WF%lu WB%lu HK%lu",
                                 (unsigned long)m->stats->wdt_feeds,
                                 (unsigned long)m->stats->wdt_blocks,
                                 (unsigned long)m->stats->hk_count);
                        ui_line(6U, buf);
                        break;
        }
}


/**
 * @brief  BT PAIR 页：显示链路是否在线、上传开关状态
 */
void view_bt_pair(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "BT PAIR");

        snprintf(buf, sizeof(buf), "UPLOAD %s", (m->upload_on != 0U) ? "ON" : "OFF");
        ui_line(1U, buf);

        snprintf(buf, sizeof(buf), "LINK   %s", (m->link_ok != 0U) ? "ONLINE" : "OFFLINE");
        ui_line(3U, buf);

        ui_line(5U, "MODULE DOES PAIRING");
}