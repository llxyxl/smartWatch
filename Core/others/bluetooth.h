#ifndef __BLUETOOTH_H
#define __BLUETOOTH_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "mpu6050.h"

// 自定义帧格式
/* 帧头：一帧的起始字节 */
#define FRAME_STX 0xAA
/* 帧尾：校验和之后、CR LF 之前的结束字节 */
#define FRAME_ETX 0x55

#define BT_CMD_DATA_MAX 30
typedef struct
{
        uint8_t cmd;                   /* 命令码 CMD_xxx      */
        uint8_t len;                   /* data[] 的有效字节数 */
        uint8_t data[BT_CMD_DATA_MAX]; /* 命令数据区          */
} BtCmdMsg_t;                          /* sizeof = 32 */

// 指令码
/* 上位机 -> 板：对时，DATA = 紧凑时间 BtTime_t */
#define CMD_SYNC_TIME 0x01
/* 板 -> 上位机：步数，DATA = uint32（小端） */
#define CMD_STEP_DATA 0x02
/* 板 -> 上位机：传感器数据，DATA = 10 个 int16（大端） */
#define CMD_SENSOR_DATA 0x03
/* 上位机 -> 板：设置闹钟，DATA = hour, min */
#define CMD_SET_ALARM 0x04
/* 板 -> 上位机：设备状态帧，DATA = 4 字节 */
#define CMD_DEV_STATUS 0x05
/* 主机查询诊断计数器（设备向上位机回 20 字节） */
#define CMD_HOST_DIAG 0x06

/* 时间信息 */
typedef struct
{
        uint8_t year;     /* 年 - 2000 */
        uint8_t mon;      /* 1..12     */
        uint8_t day;      /* 1..31     */
        uint8_t hour;     /* 0..23     */
        uint8_t min;      /* 0..59     */
        uint8_t sec;      /* 0..59     */
        uint8_t week;     /* 星期 0..6 */
        uint8_t reserved; /* 填充，保证 8 字节 */
} BtTime_t;

void Bluetooth_ProcessReceived(void);

void Bluetooth_Init(void);

#endif
