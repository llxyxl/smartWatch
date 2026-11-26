#include "ui_display.h"
#include "view.h"
#include "ssd1306.h"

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
static uint8_t s_item_cur = 0U;
/* 当前亮度档（0 .. APP_UI_BRIGHT_LEVELS-1） */
static uint8_t s_bright_level = APP_UI_BRIGHT_DEFAULT;
/* 进入亮度编辑前的档位 */
static uint8_t s_bright_saved = APP_UI_BRIGHT_DEFAULT;
/* 1 = 亮度改过 */
static uint8_t s_bright_dirty = 1U;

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
static void ui_cursor_row(uint8_t row, const char* mark, const char* name)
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
                // TODO 通过编码器进行时间编辑
        }
        else if ((it->kind == APP_UI_ITEM_EDIT) && (it->view == APP_UI_VIEW_ALARM_EDIT))
        {
                /* 已有闹钟就从它开始编辑，没有就取当前时间 */
                // TODO 通过编码器进行闹钟设置
        }
        else if ((it->kind == APP_UI_ITEM_EDIT) && (it->view == APP_UI_VIEW_BRIGHTNESS))
        {
                // TODO 通过编码器设置亮度
        }

        s_level = APP_UI_LEVEL_ITEM;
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
                                // TODO 恢复出场设置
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
                // TODO 时间编辑
                return APP_UI_ACT_NONE;
        }
        if (it->view == APP_UI_VIEW_ALARM_EDIT)
        {
                // TODO 闹钟编辑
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
        // TODO 后续加入闹钟设置，蜂鸣器设置，debug页的初始化
}