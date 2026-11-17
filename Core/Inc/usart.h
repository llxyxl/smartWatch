/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    usart.h
  * @brief   This file contains all the function prototypes for
  *          the usart.c file
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __USART_H__
#define __USART_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#include <string.h>

#include "FreeRTOS.h"
#include "cmsis_os.h"
#include "queue.h"
#include "stream_buffer.h"
#include "task.h"
/* USER CODE END Includes */

extern UART_HandleTypeDef huart1;

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

void MX_USART1_UART_Init(void);

/* USER CODE BEGIN Prototypes */
#define BSP_UART_RX_DMA_SIZE 256U    /* DMA 循环接收缓冲大小（字节） */
#define BSP_UART_RX_STREAM_SIZE 512U /* 接收流缓冲大小（字节） */
#define BSP_UART_TX_ITEM_MAX 62U     /* 队列项里 data[] 的容量    */
#define BSP_UART_TX_WAIT_MS 50U      /* 等一次 TX DMA 完成的超时（ms）*/

/* 串口链路层统计 */
typedef struct
{
        uint32_t uart_err;      /* USART 错误中断次数 */
        uint32_t uart_rearm;    /* 重新武装接收成功次数 */
        uint32_t rx_bytes;      /* 累计收到的字节数         */
        uint32_t rx_lost_bytes; /* 因流缓冲溢出而丢掉的字节数 */
        uint32_t tx_frames;     /* 成功发送完成的帧数 */
        uint32_t tx_timeout;    /* 等待 TX DMA 完成超时的次数  */
        uint32_t tx_drop;       /* 入队失败被丢弃的帧数  */
        uint32_t tx_err;        /* 发送过程中 HAL 返回错误的次数   */
} BspUartStats_t;

/* 发送队列的一项 */
typedef struct
{
        uint16_t len;                       /* 实际有效字节数 */
        uint8_t data[BSP_UART_TX_ITEM_MAX]; /* 帧内容 */
} BspUartTxItem_t;

void bsp_uart_init(void);

uint8_t bsp_uart_take_rearm_req(void);

void bsp_uart_rearm(void);

uint8_t bsp_uart_take_rx_lost(void);

size_t bsp_uart_read(uint8_t* dst, size_t max_len, uint32_t timeout_ms);

const BspUartStats_t* bsp_uart_stats(void);

uint8_t bsp_uart_tx_submit(const uint8_t* frame, uint16_t len);

uint8_t bsp_uart_tx_pump(uint32_t wait_ms);
/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif

#endif /* __USART_H__ */

