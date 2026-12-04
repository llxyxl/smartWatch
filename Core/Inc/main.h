/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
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
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "mpu6050.h"
/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */
#define EVT_UPLOAD_TICK (1UL << 0)  /* 上传节拍 */
#define EVT_HOUSEKEEPING (1UL << 1) /* 心跳 */

#define EVT_DISPLAY_DIRTY (1UL << 2) /* 界面需要重绘 */
#define EVT_ALARM_HIT (1UL << 3)     /* 闹钟到达 */

/* 各项事件位 */
#define EVT_ALIVE_SENSOR (1UL << 8)  /* taskSensor  */
#define EVT_ALIVE_DISPLAY (1UL << 9) /* taskDisplay */
#define EVT_ALIVE_MENU (1UL << 10)   /* taskMenu    */
#define EVT_ALIVE_BTRX (1UL << 11)   /* taskBtRx    */
#define EVT_ALIVE_BTTX (1UL << 12)   /* taskBtTx    */

#define EVT_ALIVE_ALL (EVT_ALIVE_SENSOR | EVT_ALIVE_DISPLAY | \
                       EVT_ALIVE_MENU | EVT_ALIVE_BTRX | EVT_ALIVE_BTTX) /* 所有事件位 */


#define APP_TICK_PERIOD_MS 100U   /* swTimerBtUpload     */
#define APP_HOUSEKEEPING_MS 1000U /* swTimerHousekeeping */
/**
 * @brief  直接设定累计步数
 */
void app_steps_set(uint32_t steps);
/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
