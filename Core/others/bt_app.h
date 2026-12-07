#ifndef SMARTWATCH_BT_APP_H
#define SMARTWATCH_BT_APP_H

#include "bluetooth.h"
#include "bt_proto.h"
#include "usart.h"
#include "step.h"
#include "alarm.h"
#include "time_store.h"
#include "fault.h"
#include "i2c.h"

#define BT_APP_TIME_SRC_NONE 0U   /* 还没有基准                          */
#define BT_APP_TIME_SRC_HOST 1U   /* 主机 0x01 对时 / 板上 TIME SET 设的  */
#define BT_APP_TIME_SRC_FLASH 2U  /* 掉电复位后从 Flash 恢复的            */
#define BT_APP_TIME_SRC_PRESET 3U /* 复位后从预设时间点起步的             */

#define BT_APP_TEXT_PERIOD_MS 4500U /* 文本发送周期：4.5 s                */
#define BT_APP_TEXT_LINE_MAX 48U    /* 单行文本缓冲（含结尾 '\0'）       */

/* 超过这个时间没有收到任何帧，认为链路断开 */
#define BT_APP_LINK_TIMEOUT_MS 2000U

/* 状态帧每隔多少个 100 ms 上传节拍补发一次（10 x 100ms = 1 s） */
#define BT_APP_UPLOAD_DIV 10U

/* 固件版本*/
#define BT_APP_FW_VERSION 0x10U

#define BT_APP_MODE_FRAME 0U        /* 发送格式：16 进制帧（默认）       */
#define BT_APP_MODE_TEXT 1U         /* 发送格式：人可读文本行            */

#define APP_TIME_PRESET_YEAR 26U /* 年 = 2026 - 2000  */
#define APP_TIME_PRESET_MON 10U  /* 月               */
#define APP_TIME_PRESET_DAY 2U   /* 日                */
#define APP_TIME_PRESET_HOUR 19U /* 时                */
#define APP_TIME_PRESET_MIN 30U  /* 分                */
#define APP_TIME_PRESET_SEC 0U   /* 秒                */

/* 诊断帧数据长度 */
#define BT_APP_DIAG_LEN 20U

/**
 * @brief  业务层统计（一部分来自各服务层，便于 DEBUG 页面统一显示）
 */
typedef struct
{
        uint32_t rx_frames;    /* 收到的合法帧数                      */
        uint32_t bad_frames;   /* 长度/字段非法的帧数                 */
        uint32_t unknown_cmds; /* 未知命令号数量                      */
        uint32_t time_syncs;   /* 对时成功次数                        */

        uint32_t upload_on;    /* 上传开关被改成"开"的次数            */
        uint32_t upload_off;   /* 上传开关被改成"关"的次数            */

        uint32_t alarm_hits;   /* 闹钟命中次数                        */

        uint32_t time_saves;     /* 本次上电累计写入 Flash 的记录条数 */
        uint32_t time_erases;    /* 本次上电累计擦页次数              */
        uint32_t time_save_errs; /* 物理层写失败次数                  */
        uint32_t time_bad;       /* 开机扫描时判废的记录条数          */
        uint32_t time_restores;  /* 掉电复位后从 Flash 恢复成功的次数 */
        uint32_t time_presets;   /* 用预设时间起步的次数              */

        uint32_t time_brownouts;      /* PVD 中断次数：电压跌破阈值的次数 */
        uint32_t time_brownout_saves; /* 其中确实新增了一条记录的次数      */

        uint32_t sensor_sent;  /* 已上传的传感器帧数                  */
        uint32_t step_sent;    /* 已上报的步数帧数                    */
        uint32_t text_sent; /* 已发出的人可读文本行数                  */
        uint32_t text_cmds; /* 收到的文本命令行数（含未知命令）        */
        uint32_t text_bad;  /* 不认识的文本命令行数                    */
} BtAppStats_t;

/* 业务层初始化*/
void BtApp_Init(void);

void BtApp_OnFrame(uint8_t cmd, const uint8_t* data, uint8_t len);

void BtApp_OnRxText(const uint8_t* buf, uint16_t len);

void BtApp_SendSensorFrame(const MPU6050_Data* d);

void BtApp_SendStepFrame(uint32_t steps);

void BtApp_SendStatus(void);

uint8_t BtApp_GetTime(BtTime_t* t);

uint8_t BtApp_SetTime(const BtTime_t* t);

uint8_t BtApp_GetRemoteData(MPU6050_Data* out);

uint32_t BtApp_GetSteps(void);

uint8_t BtApp_GetAlarm(uint8_t* hour, uint8_t* min);

uint8_t BtApp_SetAlarm(uint8_t hour, uint8_t min);

void BtApp_SetUpload(uint8_t enable);

uint8_t BtApp_GetUpload(void);

uint8_t BtApp_LinkOk(uint32_t now_ms);

void BtApp_SetSteps(uint32_t steps);

void BtApp_OnUploadTick(void);

void BtApp_SendTextNow(void);

void BtApp_SetTextMode(uint8_t mode);

uint8_t BtApp_GetTextMode(void);

uint8_t BtApp_OnHousekeeping(void);

uint8_t BtApp_GetEpochNow(uint32_t* epoch_now);

uint8_t BtApp_GetAlarmActive(void);

uint8_t BtApp_GetTimeSource(void);

uint8_t BtApp_GetTimeOrigin(void);

uint8_t BtApp_GetStoreInfo(uint32_t* saves, uint32_t* erases, uint32_t* age_s);

void BtApp_OnBrownout(void);

uint8_t BtApp_BootTime(uint8_t power_on_reset);

const BtAppStats_t* BtApp_GetStats(void);

void BtApp_SendDiag(void);

#endif