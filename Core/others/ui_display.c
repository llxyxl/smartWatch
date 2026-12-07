#include "ui_display.h"
#include "view.h"
#include "ssd1306.h"

extern uint8_t alarm_edit_hour;
extern uint8_t alarm_edit_min;
extern uint32_t alarm_until;
extern uint8_t beep_on;
extern uint32_t beep_next_ms;

/* 时间设置页的编辑缓冲（按确认后一次性提交） */
BtTime_t time_edit;

/* 当前菜单层级：ROOT 一级 / SUB 二级 / ITEM 具体页面 */
static AppUiLevel_t s_level = APP_UI_LEVEL_ROOT;
/* 一级菜单光标位置 */
static uint8_t s_root_cur = 0U;
/* 当前二级菜单下标（s_subs[] 的下标） */
static uint8_t s_sub_idx = 0U;
/* 二级菜单光标位置 */
static uint8_t s_sub_cur = 0U;
/* 列表滚动窗口第一行对应的项下标 */
static uint8_t s_list_top = 0U;
/* 具体页面里的字段光标 */
uint8_t s_item_cur = 0U;
/* 当前亮度档（0 .. APP_UI_BRIGHT_LEVELS-1） */
static uint8_t s_bright_level = APP_UI_BRIGHT_DEFAULT;
/* 进入亮度编辑前的档位 */
static uint8_t s_bright_saved = APP_UI_BRIGHT_DEFAULT;
/* 1 = 亮度改过 */
static uint8_t s_bright_dirty = 1U;
/* DEBUG 页当前子页下标 */
uint8_t debug_sub = 0U;
/* DEBUG 页上次翻页时刻(ms) */
static uint32_t s_debug_swap_ms = 0U;

/* 1.TIME 的项表 */
static const AppUiItem_t s_items_time[] = {
        {APP_UI_ITEM_INFO, APP_UI_VIEW_TIME_NOW, "NOW"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_TIME_DATE, "DATE"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_STEP_STAT, "STEPS"},
};

/* 2.SENSOR 的项表 */
static const AppUiItem_t s_items_sensor[] = {
        {APP_UI_ITEM_INFO, APP_UI_VIEW_ATTITUDE, "ATTITUDE"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_ACCEL, "ACCEL"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_TEMP, "TEMP"},
};

/* 3.SPORT 的项表 */
static const AppUiItem_t s_items_sport[] = {
        {APP_UI_ITEM_INFO, APP_UI_VIEW_SPORT_STEPS, "STEPS"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_SPORT_DIST, "DIST"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_SPORT_KCAL, "KCAL"},
};

/* 4.SETTINGS 的项表（EDIT / TOGGLE / ACTION 三种可操作项） */
static const AppUiItem_t s_items_setting[] = {
        {APP_UI_ITEM_EDIT, APP_UI_VIEW_TIME_EDIT, "TIME SET"},
        {APP_UI_ITEM_EDIT, APP_UI_VIEW_ALARM_EDIT, "ALARM SET"},
        {APP_UI_ITEM_TOGGLE, APP_UI_VIEW_BT_PAIR, "BT PAIR"},
        {APP_UI_ITEM_EDIT, APP_UI_VIEW_BRIGHTNESS, "BRIGHTNESS"},
        {APP_UI_ITEM_TOGGLE, APP_UI_VIEW_BT_MODE, "BT MODE"},
        {APP_UI_ITEM_ACTION, APP_UI_VIEW_FACTORY, "FACTORY RST"},
};

/* 5.SYSTEM 的项表 */
static const AppUiItem_t s_items_system[] = {
        {APP_UI_ITEM_INFO, APP_UI_VIEW_VBAT, "VBAT"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_FW_VER, "FW VER"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_BT_MAC, "BT MAC"},
        {APP_UI_ITEM_INFO, APP_UI_VIEW_DEBUG, "DEBUG"},
};

/* 二级菜单表 */
static const AppUiSub_t s_subs[] = {
        {"TIME", s_items_time, APP_UI_TBL_SIZE(s_items_time)},
        {"SENSOR", s_items_sensor, APP_UI_TBL_SIZE(s_items_sensor)},
        {"SPORT", s_items_sport, APP_UI_TBL_SIZE(s_items_sport)},
        {"SETTINGS", s_items_setting, APP_UI_TBL_SIZE(s_items_setting)},
        {"SYSTEM", s_items_system, APP_UI_TBL_SIZE(s_items_system)},
};

/* 一级菜单表 */
static const AppUiRoot_t s_roots[] = {
        {"1.TIME", 0U},
        {"2.SENSOR", 1U},
        {"3.SPORT", 2U},
        {"4.SETTINGS", 3U},
        {"5.SYSTEM", 4U},
};

/* 编译期断言：根菜单项数必须与二级菜单表项数一致 */
typedef char assert_menu_table_size[((sizeof(s_roots) / sizeof(s_roots[0])) == (sizeof(s_subs) / sizeof(s_subs[0]))) ? 1 : -1];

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
 * @brief  在指定行画光标+项名
 */
void ui_cursor_row(uint8_t row, const char* mark, const char* name)
{
        /* 拼好的整行文本 */
        char buf[24];

        snprintf(buf, sizeof(buf), "%s%s", mark, name);
        ui_line(row, buf);
}

/**
 * @brief  画一级菜单列表
 */
static void ui_root_list(uint8_t cur, uint8_t top)
{
        /* 行下标 */
        uint8_t i;

        for (i = 0U; i < APP_UI_LIST_ROWS; i++)
        {
                uint8_t idx = (uint8_t)(top + i);

                if (idx >= APP_UI_ROOT_COUNT)
                {
                        ui_line((uint8_t)i, "");
                }
                else
                {
                        ui_cursor_row((uint8_t)i, (idx == cur) ? ">" : " ", s_roots[idx].name);
                }
        }
}

/**
 * @brief  画二级菜单列表
 */
static void ui_sub_list(const AppUiSub_t* sub, uint8_t cur, uint8_t top)
{
        /* 行文本缓冲 */
        char buf[40];
        /* 行下标 */
        uint8_t i;

        snprintf(buf, sizeof(buf), "%s %u/%u", sub->title,
                 (unsigned int)(cur + 1U), (unsigned int)sub->count);
        ui_line(0U, buf);

        for (i = 0U; i < APP_UI_LIST_ROWS; i++)
        {
                uint8_t idx = (uint8_t)(top + i);

                if (idx >= sub->count)
                {
                        ui_line(APP_UI_LIST_ROW(i), "");
                }
                else
                {
                        ui_cursor_row(APP_UI_LIST_ROW(i), (idx == cur) ? ">" : " ", sub->items[idx].name);
                }
        }
}

/**
 * @brief  按当前层级 s_level 选对应绘制函数（一级/二级列表或具体页面）
 */
void ui_view(const AppUiModel_t* m)
{
        ui_clear_rows();

        switch (s_level)
        {
                case APP_UI_LEVEL_ROOT:
                        ui_root_list(s_root_cur, s_list_top);
                        break;

                case APP_UI_LEVEL_SUB:
                        ui_sub_list(&s_subs[s_sub_idx], s_sub_cur, s_list_top);
                        break;

                case APP_UI_LEVEL_ITEM:
                default:
                        switch ((AppUiView_t)s_subs[s_sub_idx].items[s_sub_cur].view)
                        {
                                case APP_UI_VIEW_TIME_NOW:
                                        view_time_now(m);
                                        break;
                                case APP_UI_VIEW_TIME_DATE:
                                        view_time_date(m);
                                        break;
                                case APP_UI_VIEW_STEP_STAT:
                                        view_step_stat(m);
                                        break;
                                case APP_UI_VIEW_ATTITUDE:
                                        view_attitude(m);
                                        break;
                                case APP_UI_VIEW_ACCEL:
                                        view_accel(m);
                                        break;
                                case APP_UI_VIEW_TEMP:
                                        view_temp(m);
                                        break;
                                case APP_UI_VIEW_SPORT_STEPS:
                                        view_sport_steps(m);
                                        break;
                                case APP_UI_VIEW_SPORT_DIST:
                                        view_sport_dist(m);
                                        break;
                                case APP_UI_VIEW_SPORT_KCAL:
                                        view_sport_kcal(m);
                                        break;
                                case APP_UI_VIEW_TIME_EDIT:
                                        view_time_edit();
                                        break;
                                case APP_UI_VIEW_ALARM_EDIT:
                                        view_alarm_edit();
                                        break;
                                case APP_UI_VIEW_BT_PAIR:
                                        view_bt_pair(m);
                                        break;
                                case APP_UI_VIEW_BT_MODE:
                                        view_bt_mode(m);
                                        break;
                                case APP_UI_VIEW_BRIGHTNESS:
                                        view_brightness();
                                        break;
                                case APP_UI_VIEW_FACTORY:
                                        view_factory();
                                        break;
                                case APP_UI_VIEW_VBAT:
                                        view_vbat();
                                        break;
                                case APP_UI_VIEW_FW_VER:
                                        view_fw_ver(m);
                                        break;
                                case APP_UI_VIEW_BT_MAC:
                                        view_bt_mac();
                                        break;

                                case APP_UI_VIEW_DEBUG:
                                default:
                                        view_debug(m);
                                        break;
                        }
                        break;
        }
}

/**
 * @brief  亮度档 -> 面板对比度寄存器(0x81)的值
 */
static uint8_t ui_bright_value(uint8_t level)
{
        /* 档位表：越靠后越亮 */
        static const uint8_t tab[APP_UI_BRIGHT_LEVELS] = {0x2F, 0x6F, 0x9F, 0xCF};

        /* 如果越界，那么就赋为最大亮度 */
        if (level >= APP_UI_BRIGHT_LEVELS)
        {
                level = (uint8_t)(APP_UI_BRIGHT_LEVELS - 1U);
        }

        return tab[level];
}

/**
 * @brief  当前是否停在 DEBUG 页（1 = 是）
 */
static uint8_t ui_debug_active(void)
{
        if (s_level != APP_UI_LEVEL_ITEM)
        {
                return 0U;
        }

        return (s_subs[s_sub_idx].items[s_sub_cur].view == APP_UI_VIEW_DEBUG) ? 1U : 0U;
}

/**
 * @brief  故障类型 -> 屏上的短名字（DEBUG 7/7 页用）
 */
const char* ui_fault_kind_name(uint8_t kind)
{
        /* 下标就是 APP_FAULT_KIND_xxx */
        static const char* const names[] = {"NONE", "HARD", "MEM", "BUS", "USAGE", "INIT"};

        if (kind >= APP_UI_TBL_SIZE(names))
        {
                return "?";
        }

        return names[kind];
}

/**
 * @brief  渲染入口
 * @param  m 一帧所需的全部数据
 */
void app_ui_render(const AppUiModel_t* m)
{
        uint32_t now = HAL_GetTick();
        /* 闹钟横幅文本 */
        char banner[24];

        if (s_bright_dirty != 0U)
        {
                s_bright_dirty = 0U;
                ssd1306_SetContrast(ui_bright_value(s_bright_level));
        }

        if (m != NULL)
        {
                ui_view(m);
        }

        if ((BtApp_GetAlarmActive() != 0U) ||
            ((alarm_until != 0U) && ((int32_t)(now - alarm_until) < 0)))
        {
                if ((m != NULL) && (m->alarm_set != 0U))
                {
                        snprintf(banner, sizeof(banner), "** ALARM %02u:%02u **",
                                 (unsigned int)m->alarm_hour,
                                 (unsigned int)m->alarm_min);
                }
                else
                {
                        snprintf(banner, sizeof(banner), "** ALARM **");
                }
                ui_line(7U, banner);
                /* 出声交给 taskDisplay 里的 app_alarm_beep_tick()，渲染函数不再阻塞 */
        }
        else
        {
                alarm_until = 0U;
                ui_line(7U, "");
        }
        if (ui_debug_active() != 0U)
        {
                if ((now - s_debug_swap_ms) >= APP_UI_DEBUG_SWAP_MS)
                {
                        s_debug_swap_ms = now;
                        debug_sub     = (uint8_t)((debug_sub + 1U) % 7U);
                }
        }
        else
        {
                debug_sub     = 0U;
                s_debug_swap_ms = now;
        }
        ssd1306_UpdateScreen();
}

/* 光标移动 delta 格，结果对 count 取模回卷到 [0, count-1]；count == 0 时返回 0 */
static uint8_t ui_cursor_move(uint8_t cur, int32_t delta, uint8_t count)
{
        /* 移动后的光标位置 */
        int32_t v;

        if (count == 0U)
        {
                return 0U;
        }

        v = ((int32_t)cur + delta) % (int32_t)count;
        if (v < 0)
        {
                v += (int32_t)count;
        }

        return (uint8_t)v;
}

/**
 * @brief  让列表滚动窗口跟随光标：光标越出窗口时把窗口顶行挪过来
 */
static void ui_window_follow(uint8_t cur, uint8_t count)
{
        if (count <= APP_UI_LIST_ROWS)
        {
                s_list_top = 0U;
                return;
        }

        if (cur < s_list_top)
        {
                s_list_top = cur;
        }
        else if (cur >= (uint8_t)(s_list_top + APP_UI_LIST_ROWS))
        {
                s_list_top = (uint8_t)(cur - APP_UI_LIST_ROWS + 1U);
        }
}

/**
 * @brief  进入某个项时的初始化：按项类型准备编辑缓冲 / 备份旧值
 */
static void ui_item_begin(const AppUiItem_t* it)
{
        s_item_cur = 0U;

        if ((it->kind == APP_UI_ITEM_EDIT) && (it->view == APP_UI_VIEW_TIME_EDIT))
        {
                if (BtApp_GetTime(&time_edit) == 0U)
                {
                        memset(&time_edit, 0, sizeof(time_edit));
                        time_edit.mon = 1U;
                        time_edit.day = 1U;
                }
        }
        else if ((it->kind == APP_UI_ITEM_EDIT) && (it->view == APP_UI_VIEW_ALARM_EDIT))
        {
                /* 已有闹钟就从已有开始编辑，没有就取当前时间 */
                if (BtApp_GetAlarm(&alarm_edit_hour, &alarm_edit_min) == 0U)
                {
                        /* 当前时间快照 */
                        BtTime_t now_t;

                        if (BtApp_GetTime(&now_t) != 0U)
                        {
                                alarm_edit_hour = now_t.hour;
                                alarm_edit_min  = now_t.min;
                        }
                        else
                        {
                                alarm_edit_hour = APP_UI_ALARM_DEF_HOUR;
                                alarm_edit_min  = APP_UI_ALARM_DEF_MIN;
                        }
                }
        }
        else if ((it->kind == APP_UI_ITEM_EDIT) && (it->view == APP_UI_VIEW_BRIGHTNESS))
        {
                s_item_cur     = s_bright_level;
                s_bright_saved = s_bright_level;
        }

        s_level = APP_UI_LEVEL_ITEM;
}

/**
 * @brief  写时间编辑里第 f 个字段（超范围会自动回绕）
 */
static void ui_time_field_set(uint8_t f, uint32_t v)
{
        switch (f)
        {
                case APP_UI_TF_YEAR:
                        time_edit.year = (uint8_t)v;
                        break;
                case APP_UI_TF_MON:
                        time_edit.mon = (uint8_t)v;
                        break;
                case APP_UI_TF_DAY:
                        time_edit.day = (uint8_t)v;
                        break;
                case APP_UI_TF_HOUR:
                        time_edit.hour = (uint8_t)v;
                        break;
                case APP_UI_TF_MIN:
                        time_edit.min = (uint8_t)v;
                        break;
                default:
                        break;
        }
}

/**
 * @brief  取时间编辑里第 f 个字段的当前值
 */
static uint32_t ui_time_field_get(uint8_t f)
{
        switch (f)
        {
                case APP_UI_TF_YEAR:
                        return (uint32_t)time_edit.year;
                case APP_UI_TF_MON:
                        return (uint32_t)time_edit.mon;
                case APP_UI_TF_DAY:
                        return (uint32_t)time_edit.day;
                case APP_UI_TF_HOUR:
                        return (uint32_t)time_edit.hour;
                case APP_UI_TF_MIN:
                        return (uint32_t)time_edit.min;
                default:
                        return 0U;
        }
}

/**
 * @brief  是否闰年
 */
static uint8_t ui_is_leap(uint32_t year)
{
        if (((year % 4U) == 0U) && ((year % 100U) != 0U))
        {
                return 1U;
        }

        return ((year % 400U) == 0U) ? 1U : 0U;
}

/**
 * @brief  某年某月的天数
 */
static uint8_t ui_days_in_month(uint32_t year, uint8_t mon)
{
        /* 每月天数，下标 1..12；2 月由闰年判断修正 */
        static const uint8_t d[13] = {0U, 31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};

        if ((mon < 1U) || (mon > 12U))
        {
                return 31U;
        }

        if ((mon == 2U) && (ui_is_leap(year) != 0U))
        {
                return 29U;
        }

        return d[mon];
}


/**
 * @brief  第 f 个字段的上限
 */
static uint32_t ui_time_field_max(uint8_t f)
{
        switch (f)
        {
                case APP_UI_TF_YEAR:
                        return 99U;
                case APP_UI_TF_MON:
                        return 12U;
                case APP_UI_TF_DAY:
                        return (uint32_t)ui_days_in_month(2000U + (uint32_t)time_edit.year,
                                                          time_edit.mon);
                case APP_UI_TF_HOUR:
                        return 23U;
                default:
                        return 59U;
        }
}


/**
 * @brief  编码器转动时加减第 f 个字段
 */
static void ui_time_field_step(uint8_t f, int32_t delta)
{
        uint32_t v  = ui_time_field_get(f);
        uint32_t lo = (f == APP_UI_TF_YEAR) ? 0U : (((f == APP_UI_TF_MON) || (f == APP_UI_TF_DAY)) ? 1U : 0U);
        uint32_t hi = ui_time_field_max(f);
        int32_t nv  = (int32_t)v + delta;

        if (nv < (int32_t)lo)
        {
                nv = (int32_t)lo;
        }
        if (nv > (int32_t)hi)
        {
                nv = (int32_t)hi;
        }
        ui_time_field_set(f, (uint32_t)nv);

        if ((f == APP_UI_TF_YEAR) || (f == APP_UI_TF_MON))
        {
                uint8_t dmax = ui_days_in_month(2000U + (uint32_t)time_edit.year, time_edit.mon);

                if (time_edit.day > dmax)
                {
                        time_edit.day = dmax;
                }
        }
}

/**
 * @brief  恢复出厂：清亮度档、计步、时间存储、上传开关等运行状态
 */
static void ui_do_factory_reset(void)
{
        app_steps_set(0U);
        BtApp_SetUpload(1U);
        s_bright_level = APP_UI_BRIGHT_DEFAULT;
        s_bright_dirty = 1U;
}


/**
 * @brief  信息/编辑页处理一次输入，返回状态机要执行的动作
 * @param  it  当前项（决定按下后的行为）
 * @param  msg 编码器增量 + 按键事件
 * @retval AppUiAction_t：none 继续停留 / back 回上一级 / 其它动作给调用者
 */
static AppUiAction_t ui_item_input(const AppUiItem_t* it, const MenuMsg* msg)
{
        if (it->kind == APP_UI_ITEM_INFO)
        {
                if ((msg->button == BTN_SHORT) || (msg->button == BTN_LONG))
                {
                        s_level = APP_UI_LEVEL_SUB;
                }
                return APP_UI_ACT_NONE;
        }

        if (it->kind == APP_UI_ITEM_TOGGLE)
        {
                if ((it->view == APP_UI_VIEW_BT_MODE) && (msg->button == BTN_SHORT))
                {
                        BtApp_SetTextMode((uint8_t)((BtApp_GetTextMode() == 0U) ? 1U : 0U));
                        return APP_UI_ACT_NONE;
                }

                if (msg->button == BTN_SHORT)
                {
                        return APP_UI_ACT_TOGGLE_UPLOAD;
                }
                if (msg->button == BTN_LONG)
                {
                        s_level = APP_UI_LEVEL_SUB;
                }
                return APP_UI_ACT_NONE;
        }

        if (it->kind == APP_UI_ITEM_ACTION)
        {
                if (msg->delta != 0)
                {
                        s_item_cur = ui_cursor_move(s_item_cur, (int32_t)msg->delta, 2U);
                }
                if (msg->button == BTN_SHORT)
                {
                        if (s_item_cur != 0U)
                        {
                                ui_do_factory_reset();
                        }
                        s_level = APP_UI_LEVEL_SUB;
                }
                if (msg->button == BTN_LONG)
                {
                        s_level = APP_UI_LEVEL_SUB;
                }
                return APP_UI_ACT_NONE;
        }

        if (it->view == APP_UI_VIEW_TIME_EDIT)
        {
                if (msg->delta != 0)
                {
                        ui_time_field_step((uint8_t)s_item_cur, (int32_t)msg->delta);
                }
                if (msg->button == BTN_SHORT)
                {
                        if ((s_item_cur + 1U) >= APP_UI_TF_COUNT)
                        {
                                time_edit.sec      = 0U;
                                time_edit.week     = 0U;
                                time_edit.reserved = 0U;
                                BtApp_SetTime(&time_edit);
                                s_level = APP_UI_LEVEL_SUB;
                        }
                        else
                        {
                                s_item_cur = (uint8_t)(s_item_cur + 1U);
                        }
                }
                if (msg->button == BTN_LONG)
                {
                        s_level = APP_UI_LEVEL_SUB;
                }
                return APP_UI_ACT_NONE;
        }
        if (it->view == APP_UI_VIEW_ALARM_EDIT)
        {
                if (msg->delta != 0)
                {
                        /* 时 0..23 / 分 0..59，转到底自动绕回，设起来更快 */
                        int32_t hi = (s_item_cur == APP_UI_AF_HOUR) ? 23 : 59;
                        int32_t v  = (s_item_cur == APP_UI_AF_HOUR) ? (int32_t)alarm_edit_hour
                                                                    : (int32_t)alarm_edit_min;

                        v += (int32_t)msg->delta;
                        if (v < 0)
                        {
                                v = hi;
                        }
                        if (v > hi)
                        {
                                v = 0;
                        }

                        if (s_item_cur == APP_UI_AF_HOUR)
                        {
                                alarm_edit_hour = (uint8_t)v;
                        }
                        else
                        {
                                alarm_edit_min = (uint8_t)v;
                        }
                }
                if (msg->button == BTN_SHORT)
                {
                        if ((s_item_cur + 1U) >= APP_UI_AF_COUNT)
                        {
                                BtApp_SetAlarm(alarm_edit_hour, alarm_edit_min);
                                s_level = APP_UI_LEVEL_SUB; /* 提交后回 SETTINGS 列表 */
                        }
                        else
                        {
                                s_item_cur = (uint8_t)(s_item_cur + 1U);
                        }
                }
                if (msg->button == BTN_LONG)
                {
                        s_level = APP_UI_LEVEL_SUB; /* 长按放弃本次修改 */
                }
                return APP_UI_ACT_NONE;
        }
        if (msg->delta != 0)
        {
                s_item_cur = ui_cursor_move(s_item_cur, (int32_t)msg->delta, APP_UI_BRIGHT_LEVELS);
                if (s_bright_level != s_item_cur)
                {
                        s_bright_level = s_item_cur;
                        s_bright_dirty = 1U;
                }
        }
        if (msg->button == BTN_SHORT)
        {
                s_bright_level = s_item_cur;
                s_bright_dirty = 1U;
                s_level        = APP_UI_LEVEL_SUB;
        }
        if (msg->button == BTN_LONG)
        {
                s_bright_level = s_bright_saved;
                s_bright_dirty = 1U;
                s_level        = APP_UI_LEVEL_SUB;
        }

        return APP_UI_ACT_NONE;
}



/**
 * @brief  菜单状态机：把一次输入翻译成层级切换 / 页面动作
 * @param  msg 编码器增量 + 按键事件
 * @retval 需要执行的动作
 */
AppUiAction_t app_ui_on_input(const MenuMsg* msg)
{
        if (msg == NULL)
        {
                return APP_UI_ACT_NONE;
        }

        switch (s_level)
        {
                case APP_UI_LEVEL_ROOT:
                        if (msg->delta != 0)
                        {
                                s_root_cur = ui_cursor_move(s_root_cur, (int32_t)msg->delta, APP_UI_ROOT_COUNT);
                                ui_window_follow(s_root_cur, APP_UI_ROOT_COUNT);
                        }
                        if (msg->button == BTN_SHORT)
                        {
                                s_sub_idx  = s_roots[s_root_cur].sub;
                                s_sub_cur  = 0U;
                                s_list_top = 0U;
                                s_level    = APP_UI_LEVEL_SUB;
                        }
                        break;

                case APP_UI_LEVEL_SUB:
                {
                        const AppUiSub_t* sub = &s_subs[s_sub_idx];

                        if (msg->delta != 0)
                        {
                                s_sub_cur = ui_cursor_move(s_sub_cur, (int32_t)msg->delta, sub->count);
                                ui_window_follow(s_sub_cur, sub->count);
                        }
                        if (msg->button == BTN_SHORT)
                        {
                                ui_item_begin(&sub->items[s_sub_cur]);
                        }
                        if (msg->button == BTN_LONG)
                        {
                                s_level    = APP_UI_LEVEL_ROOT;
                                s_list_top = 0U;
                        }
                        break;
                }

                case APP_UI_LEVEL_ITEM:
                default:
                        return ui_item_input(&s_subs[s_sub_idx].items[s_sub_cur], msg);
        }

        return APP_UI_ACT_NONE;
}


/**
 * @brief  UI 初始化：层级/光标/亮度回默认并强制重画
 */
void app_ui_init(void)
{
        s_level           = APP_UI_LEVEL_ROOT;
        s_root_cur        = 0U;
        s_sub_idx         = 0U;
        s_sub_cur         = 0U;
        s_list_top        = 0U;
        s_item_cur        = 0U;
        alarm_until     = 0U;
        alarm_edit_hour = 0U;
        alarm_edit_min  = 0U;
        beep_on         = 0U;
        beep_next_ms    = 0U;
        debug_sub       = 0U;
        s_debug_swap_ms   = HAL_GetTick();

        /* 蜂鸣器 PB1：低电平响，上电先给高电平，避免一开机就长鸣 */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);

        memset(&time_edit, 0, sizeof(time_edit));
}

/**
 * @brief  把时间编辑的第 idx 个字段渲染成文本，光标所在字段加标记
 */
void ui_field_text(char* dst, uint8_t cur, uint8_t idx, unsigned int value)
{
        dst[0] = (idx == cur) ? '[' : ' ';
        dst[1] = (char)('0' + ((value / 10U) % 10U));
        dst[2] = (char)('0' + (value % 10U));
        dst[3] = (idx == cur) ? ']' : ' ';
        dst[4] = '\0';
}