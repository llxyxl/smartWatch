#ifndef SMARTWATCH_UI_DISPLAY_H
#define SMARTWATCH_UI_DISPLAY_H

#include "mpu6050.h"
#include "stdio.h"
#include "encoder.h"
#include "bt_app.h"
#include "alarm.h"
#include "fault.h"

/* 取静态数组的元素个数 */
#define APP_UI_TBL_SIZE(t) ((uint8_t)(sizeof(t) / sizeof((t)[0])))

/* 列表可见行数 */
#define APP_UI_LIST_ROWS 5U

/* 一级菜单项数 */
#define APP_UI_ROOT_COUNT ((uint8_t)APP_UI_TBL_SIZE(s_roots))

/* 第 i 项在屏幕上的行号（从 1 开始） */
#define APP_UI_LIST_ROW(i) ((uint8_t)(1U + (i)))

#define APP_UI_BRIGHT_LEVELS 4U  /* 亮度总档数（0..3），映射到 SSD1306 对比度 0x81 的值     */
#define APP_UI_BRIGHT_DEFAULT 3U /* 默认档 = 3（最亮），上电/复位后使用*/

#define APP_UI_AF_HOUR 0U  /* 闹钟编辑字段 0：时               */
#define APP_UI_AF_MIN 1U   /* 闹钟编辑字段 1：分               */
#define APP_UI_AF_COUNT 2U /* 闹钟编辑字段总数                 */

/* 闹钟命中后横幅显示时长（ms） */
#define APP_UI_ALARM_BANNER_MS 5000U
/* 闹钟设置页没有历史值时的默认时间：07:00 */
#define APP_UI_ALARM_DEF_HOUR 7U
#define APP_UI_ALARM_DEF_MIN 0U

#define APP_UI_TF_YEAR 0U  /* 字段 0：年（存储的是 年 - 2000） */
#define APP_UI_TF_MON 1U   /* 字段 1：月                      */
#define APP_UI_TF_DAY 2U   /* 字段 2：日                      */
#define APP_UI_TF_HOUR 3U  /* 字段 3：时                      */
#define APP_UI_TF_MIN 4U   /* 字段 4：分                      */
#define APP_UI_TF_COUNT 5U /* 字段总数                         */

/* DEBUG 页自动翻页周期（ms） */
#define APP_UI_DEBUG_SWAP_MS 2000U

/* 当前界面层级 */
typedef enum
{
        APP_UI_LEVEL_ROOT = 0, /* 一级菜单：转 = 移动光标，按 = 进入二级菜单 */
        APP_UI_LEVEL_SUB,      /* 二级菜单：转 = 移动条目，按 = 进入具体页面，长按 = 返回 */
        APP_UI_LEVEL_ITEM      /* 具体页面：转 = 改字段/翻子页，短按 = 确认，长按 = 返回 */
} AppUiLevel_t;

/* 菜单项类型 */
typedef enum
{
        APP_UI_ITEM_INFO = 0, /* 只显示信息的页面 */
        APP_UI_ITEM_EDIT,     /* 可编辑页面  */
        APP_UI_ITEM_TOGGLE,   /* 可切换开关 */
        APP_UI_ITEM_ACTION    /* 执行动作 */
} AppUiItemKind_t;

/* 页面项枚举 */
typedef enum
{
        APP_UI_VIEW_TIME_NOW = 0, /* 当前时间：时:分                   */
        APP_UI_VIEW_TIME_DATE,    /* 日期：年-月-日                   */
        APP_UI_VIEW_STEP_STAT,    /* 步数统计（total/accepted/still） */
        APP_UI_VIEW_ATTITUDE,     /* 姿态角：pitch / roll / yaw       */
        APP_UI_VIEW_ACCEL,        /* 三轴加速度 ax / ay / az（g）     */
        APP_UI_VIEW_TEMP,         /* 片内温度（℃）                    */
        APP_UI_VIEW_SPORT_STEPS,  /* 运动-步数页                      */
        APP_UI_VIEW_SPORT_DIST,   /* 运动-距离页                         */
        APP_UI_VIEW_SPORT_KCAL,   /* 运动-消耗页                          */
        APP_UI_VIEW_TIME_EDIT,    /* 时间设置页                          */
        APP_UI_VIEW_ALARM_EDIT,   /* 闹钟设置页（时/分）                 */
        APP_UI_VIEW_BT_PAIR,      /* 蓝牙配对信息页                   */
        APP_UI_VIEW_BRIGHTNESS,   /* 亮度调节页（0..3 档）            */
        APP_UI_VIEW_FACTORY,      /* 恢复出厂设置页（长按确认）        */
        APP_UI_VIEW_VBAT,         /* 电池电压页                       */
        APP_UI_VIEW_FW_VER,       /* 固件版本页                       */
        APP_UI_VIEW_BT_MAC,       /* 蓝牙 MAC 地址页                  */
        APP_UI_VIEW_DEBUG,        /* 调试总页                        */
        APP_UI_VIEW_BT_MODE,      /* 蓝牙发送格式页：帧 / 文本行       */
        APP_UI_VIEW_COUNT         /* 页面总数                            */
} AppUiView_t;

typedef struct
{
        const BtTime_t* time;             /* 当前时间结构指针 */
        uint8_t time_valid;               /* 1 = 时间有效   */
        const MPU6050_Data* sensor;       /* 最近一帧传感器数据指针   */
        uint8_t sensor_valid;             /* 1 = 传感器数据有效  */
        uint32_t steps;                   /* 累计步数  */
        uint8_t still;                    /* 1 = 计步器判定静止   */
        uint8_t upload_on;                /* 上传开关状态：1 = 开 */
        uint8_t link_ok;                  /* 蓝牙链路在线：2 s 内收到过主机帧 */
        uint8_t alarm_set;                /* 1 = 已设置闹钟 */
        uint8_t alarm_hour;               /* 闹钟小时 0..23 */
        uint8_t alarm_min;                /* 闹钟分钟 0..59  */
        uint32_t uptime_s;                /* 运行秒数               */
        const faultStats_t* stats;          /* 统计快照指针     */
        const AppStepsInfo_t* steps_info; /* 计步器内部状态指针   */
} AppUiModel_t;

/* 菜单项：描述菜单里的一行以及按下后去哪儿*/
typedef struct
{
        /* AppUiItemKind_t：INFO 只显示 / EDIT 可编辑 / TOGGLE 可切换 / ACTION 执行动作 */
        uint8_t kind;
        /* AppUiView_t：按下后进入（或切换）的页面 */
        uint8_t view;
        /* 列表上显示的名字 */
        const char* name;
} AppUiItem_t;

/* 二级菜单 */
typedef struct
{
        /* 二级菜单标题 */
        const char* title;
        /* 本子菜单的项数组 */
        const AppUiItem_t* items;
        /* items[] 里的项数 */
        uint8_t count;
} AppUiSub_t;

/* 一级菜单的一行*/
typedef struct
{
        /* 根菜单显示名 */
        const char* name;
        /* 指向 s_subs[] 的下标 */
        uint8_t sub;
} AppUiRoot_t;

typedef enum
{
        APP_UI_ACT_NONE = 0,     /* 什么都不用做 */
        APP_UI_ACT_TOGGLE_UPLOAD /* 请切换上传开关 */
} AppUiAction_t;

void app_ui_render(const AppUiModel_t* m);
void ui_line(uint8_t row, const char* s);
void ui_clear_rows(void);
void fmt_fix(char* dst, size_t n, const char* tag, float v,
                    unsigned dec, unsigned width, const char* tail);

void ui_view(const AppUiModel_t* m);

void app_ui_init(void);

void ui_cursor_row(uint8_t row, const char* mark, const char* name);

AppUiAction_t app_ui_on_input(const MenuMsg* msg);

void ui_field_text(char* dst, uint8_t cur, uint8_t idx, unsigned int value);

const char* ui_fault_kind_name(uint8_t kind);

#endif //SMARTWATCH_UI_DISPLAY_H
