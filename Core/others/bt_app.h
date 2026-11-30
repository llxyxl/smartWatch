#ifndef SMARTWATCH_BT_APP_H
#define SMARTWATCH_BT_APP_H

#include "bluetooth.h"
#include "bt_proto.h"
#include "usart.h"
#include "step.h"
#include "alarm.h"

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

/**
 * @brief  业务层统计（一部分来自各服务层，便于 DEBUG 页面统一显示）
 */
typedef struct
{
        uint32_t rx_frames;    /* 收到的合法帧数                      */
        uint32_t bad_frames;   /* 长度/字段非法的帧数                 */
        uint32_t unknown_cmds; /* 未知命令号数量                      */

        uint32_t upload_on;    /* 上传开关被改成"开"的次数            */
        uint32_t upload_off;   /* 上传开关被改成"关"的次数            */

        uint32_t alarm_hits;   /* 闹钟命中次数                        */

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

#endif