/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    usart.c
  * @brief   This file provides code for the configuration
  *          of the USART instances.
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
/* Includes ------------------------------------------------------------------*/
#include "usart.h"

/* USER CODE BEGIN 0 */
static uint8_t s_dma_rx[BSP_UART_RX_DMA_SIZE]; /* DMA 循环接收缓冲 */

extern osMessageQueueId_t queueBtTxFrameHandle; /* 待发帧队列 */
extern osSemaphoreId_t semUartTxDoneHandle;     /* 发送完成二值信号量 */

static StreamBufferHandle_t s_rx_stream = NULL; /* 接收流缓冲  */

static volatile uint16_t s_pos = 0U; /* 已从 DMA 环里搬走的写指针位置 */

static volatile uint8_t s_rearm_req = 0U; /* 1 = 中断报告过阻塞性错误，要求任务重新武装接收   */
static volatile uint8_t s_rx_lost   = 0U; /* 1 = 本次发生流缓冲溢出丢字节，协议层需重新同步   */

static BspUartStats_t s_stats; /* 本层统计 */
/* USER CODE END 0 */

UART_HandleTypeDef huart1;
DMA_HandleTypeDef hdma_usart1_rx;
DMA_HandleTypeDef hdma_usart1_tx;

/* USART1 init function */

void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

void HAL_UART_MspInit(UART_HandleTypeDef* uartHandle)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(uartHandle->Instance==USART1)
  {
  /* USER CODE BEGIN USART1_MspInit 0 */

  /* USER CODE END USART1_MspInit 0 */
    /* USART1 clock enable */
    __HAL_RCC_USART1_CLK_ENABLE();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    /**USART1 GPIO Configuration
    PA9     ------> USART1_TX
    PA10     ------> USART1_RX
    */
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* USART1 DMA Init */
    /* USART1_RX Init */
    hdma_usart1_rx.Instance = DMA1_Channel5;
    hdma_usart1_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_usart1_rx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_rx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_rx.Init.Mode = DMA_CIRCULAR;
    hdma_usart1_rx.Init.Priority = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_usart1_rx) != HAL_OK)
    {
      Error_Handler();
    }

    __HAL_LINKDMA(uartHandle,hdmarx,hdma_usart1_rx);

    /* USART1_TX Init */
    hdma_usart1_tx.Instance = DMA1_Channel4;
    hdma_usart1_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
    hdma_usart1_tx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_tx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_tx.Init.Mode = DMA_NORMAL;
    hdma_usart1_tx.Init.Priority = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_usart1_tx) != HAL_OK)
    {
      Error_Handler();
    }

    __HAL_LINKDMA(uartHandle,hdmatx,hdma_usart1_tx);

    /* USART1 interrupt Init */
    HAL_NVIC_SetPriority(USART1_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
  /* USER CODE BEGIN USART1_MspInit 1 */

  /* USER CODE END USART1_MspInit 1 */
  }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef* uartHandle)
{

  if(uartHandle->Instance==USART1)
  {
  /* USER CODE BEGIN USART1_MspDeInit 0 */

  /* USER CODE END USART1_MspDeInit 0 */
    /* Peripheral clock disable */
    __HAL_RCC_USART1_CLK_DISABLE();

    /**USART1 GPIO Configuration
    PA9     ------> USART1_TX
    PA10     ------> USART1_RX
    */
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9|GPIO_PIN_10);

    /* USART1 DMA DeInit */
    HAL_DMA_DeInit(uartHandle->hdmarx);
    HAL_DMA_DeInit(uartHandle->hdmatx);

    /* USART1 interrupt Deinit */
    HAL_NVIC_DisableIRQ(USART1_IRQn);
  /* USER CODE BEGIN USART1_MspDeInit 1 */

  /* USER CODE END USART1_MspDeInit 1 */
  }
}

/* USER CODE BEGIN 1 */
/**
 * @brief 把uart数据送到streambuffer
 * @param src 源数据地址
 * @param n 数据长度
 * @param isr 是否中断
 * @param woken 是否要确保中断退出返回到被唤醒的高优先级任务
 */
static void push_bytes(const uint8_t* src, uint16_t n, uint8_t isr, BaseType_t* woken)
{
        /* 用于接收xStreamBufferSendFromISR的返回值，记录实际写入到流缓冲区的字节数 */
        size_t sent;

        if (n == 0U)
        {
                return;
        }

        if (isr != 0U)
        {
                sent = xStreamBufferSendFromISR(s_rx_stream, src, (size_t)n, woken);
        }
        else
        {
                sent = xStreamBufferSend(s_rx_stream, src, (size_t)n, 0U);
        }

        s_stats.rx_bytes += (uint32_t)sent;

        if (sent < (size_t)n)
        {
                s_stats.rx_lost_bytes += (uint32_t)((size_t)n - sent);
                s_rx_lost = 1U;
        }
}

static void rx_drain(uint16_t pos, uint8_t isr, BaseType_t* woken)
{
        uint16_t p;
        uint16_t end;

        if (s_rx_stream == NULL)
        {
                return;
        }

        p   = s_pos;
        end = (uint16_t)(pos % BSP_UART_RX_DMA_SIZE);

        if (end == p)
        {
                return;
        }

        if (end > p)
        {
                push_bytes(&s_dma_rx[p], (uint16_t)(end - p), isr, woken);
        }
        else
        {
                push_bytes(&s_dma_rx[p], (uint16_t)(BSP_UART_RX_DMA_SIZE - p), isr, woken);
                if (end > 0U)
                {
                        push_bytes(&s_dma_rx[0], end, isr, woken);
                }
        }

        s_pos = end;
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef* huart, uint16_t Size)
{
        BaseType_t woken = pdFALSE;

        if (huart->Instance != USART1)
        {
                return;
        }

        rx_drain(Size, 1U, &woken);

        portYIELD_FROM_ISR(woken);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef* huart)
{
        if (huart->Instance != USART1)
        {
                return;
        }

        s_stats.uart_err++;
        s_rearm_req      = 1U;
        huart->ErrorCode = HAL_UART_ERROR_NONE;
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef* huart)
{
        if (huart->Instance != USART1)
        {
                return;
        }

        osSemaphoreRelease(semUartTxDoneHandle);
}

void bsp_uart_init(void)
{
        s_pos                 = 0U;
        s_rearm_req           = 0U;
        s_rx_lost             = 0U;
        s_stats.uart_err      = 0U;
        s_stats.uart_rearm    = 0U;
        s_stats.rx_bytes      = 0U;
        s_stats.rx_lost_bytes = 0U;
        s_stats.tx_frames     = 0U;
        s_stats.tx_timeout    = 0U;
        s_stats.tx_drop       = 0U;
        s_stats.tx_err        = 0U;

        s_rx_stream = xStreamBufferCreate(BSP_UART_RX_STREAM_SIZE, 1U);
        configASSERT(s_rx_stream != NULL);

        __HAL_UART_CLEAR_OREFLAG(&huart1);
        if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, s_dma_rx, (uint16_t)BSP_UART_RX_DMA_SIZE) != HAL_OK)
        {
                s_stats.uart_err++;
        }
}

/* 如果有阻塞性错误，那么重启接收 */
uint8_t bsp_uart_take_rearm_req(void)
{
        uint8_t v;

        taskENTER_CRITICAL();
        v           = s_rearm_req;
        s_rearm_req = 0U;
        taskEXIT_CRITICAL();

        return v;
}

/* 重启接收 */
void bsp_uart_rearm(void)
{
        if (huart1.RxState != HAL_UART_STATE_READY) /* 如果不是空闲，先终止 */
        {
                HAL_UART_AbortReceive(&huart1);
        }

        __HAL_UART_CLEAR_OREFLAG(&huart1); /* 清除溢出标志 */

        s_pos = 0U; /* 复位接收标志 */

        if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, s_dma_rx, (uint16_t)BSP_UART_RX_DMA_SIZE) == HAL_OK) /* 重新启动 */
        {
                s_stats.uart_rearm++;
        }
        else
        {
                s_stats.uart_err++;
        }
}

uint8_t bsp_uart_take_rx_lost(void)
{
        uint8_t v;

        taskENTER_CRITICAL();
        v         = s_rx_lost;
        s_rx_lost = 0U;
        taskEXIT_CRITICAL();

        return v;
}

/* 从streambuffer中读取uart数据 */
size_t bsp_uart_read(uint8_t* dst, size_t max_len, uint32_t timeout_ms)
{
        if ((s_rx_stream == NULL) || (dst == NULL) || (max_len == 0U))
        {
                return 0U;
        }
        taskENTER_CRITICAL();
        rx_drain((uint16_t)(BSP_UART_RX_DMA_SIZE -
                            __HAL_DMA_GET_COUNTER(&hdma_usart1_rx)),
                 0U, NULL);
        taskEXIT_CRITICAL();

        return xStreamBufferReceive(s_rx_stream, dst, max_len, pdMS_TO_TICKS(timeout_ms));
}

const BspUartStats_t* bsp_uart_stats(void)
{
        return &s_stats;
}

uint8_t bsp_uart_tx_submit(const uint8_t* frame, uint16_t len)
{
        BspUartTxItem_t item;

        if ((frame == NULL) || (len == 0U) || (len > BSP_UART_TX_ITEM_MAX))
        {
                s_stats.tx_drop++;
                return 0U;
        }

        item.len = len;
        memcpy(item.data, frame, (size_t)len);

        if (osMessageQueuePut(queueBtTxFrameHandle, &item, 0U, 0U) != osOK)
        {
                s_stats.tx_drop++;
                return 0U;
        }

        return 1U;
}

/* 通过DMA用蓝牙发送数据 */
uint8_t bsp_uart_tx_pump(uint32_t wait_ms)
{
        BspUartTxItem_t item;

        if (osMessageQueueGet(queueBtTxFrameHandle, &item, NULL, 0U) != osOK)
        {
                return 0U;
        }

        if ((item.len == 0U) || (item.len > BSP_UART_TX_ITEM_MAX))
        {
                s_stats.tx_drop++;
                return 1U;
        }

        /* 清除掉残留的计数，这是一个最大值为1，初始值为0的计数信号量 */
        osSemaphoreAcquire(semUartTxDoneHandle, 0U);

        if (HAL_UART_Transmit_DMA(&huart1, item.data, item.len) != HAL_OK)
        {
                s_stats.tx_err++;
                return 1U;
        }

        s_stats.tx_frames++;

        /* 发送完成会触发回调，信号量被释放，这里就可以返回ok */
        if (osSemaphoreAcquire(semUartTxDoneHandle, pdMS_TO_TICKS(wait_ms)) != osOK)
        {
                s_stats.tx_timeout++;
                HAL_UART_AbortTransmit(&huart1);
                osSemaphoreAcquire(semUartTxDoneHandle, 0U);
        }

        return 1U;
}


/* USER CODE END 1 */

