/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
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
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "bluetooth.h"
#include "bt_app.h"
#include "mpu6050.h"
#include "ssd1306.h"
#include "usart.h"
#include "ui_display.h"
#include "encoder.h"
#include "step.h"
#include "alarm.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for taskSensor */
osThreadId_t taskSensorHandle;
const osThreadAttr_t taskSensor_attributes = {
  .name = "taskSensor",
  .stack_size = 192 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};
/* Definitions for taskBtRx */
osThreadId_t taskBtRxHandle;
const osThreadAttr_t taskBtRx_attributes = {
  .name = "taskBtRx",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityHigh,
};
/* Definitions for taskBtTx */
osThreadId_t taskBtTxHandle;
const osThreadAttr_t taskBtTx_attributes = {
  .name = "taskBtTx",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal,
};
/* Definitions for taskMenu */
osThreadId_t taskMenuHandle;
const osThreadAttr_t taskMenu_attributes = {
  .name = "taskMenu",
  .stack_size = 160 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for taskDisplay */
osThreadId_t taskDisplayHandle;
const osThreadAttr_t taskDisplay_attributes = {
  .name = "taskDisplay",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for taskMonitor */
osThreadId_t taskMonitorHandle;
const osThreadAttr_t taskMonitor_attributes = {
  .name = "taskMonitor",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for queueBtTxFrame */
osMessageQueueId_t queueBtTxFrameHandle;
const osMessageQueueAttr_t queueBtTxFrame_attributes = {
  .name = "queueBtTxFrame"
};
/* Definitions for queueSensorData */
osMessageQueueId_t queueSensorDataHandle;
const osMessageQueueAttr_t queueSensorData_attributes = {
  .name = "queueSensorData"
};
/* Definitions for queueMenuMsg */
osMessageQueueId_t queueMenuMsgHandle;
const osMessageQueueAttr_t queueMenuMsg_attributes = {
  .name = "queueMenuMsg"
};
/* Definitions for queueBtCmd */
osMessageQueueId_t queueBtCmdHandle;
const osMessageQueueAttr_t queueBtCmd_attributes = {
  .name = "queueBtCmd"
};
/* Definitions for swTimerBtUpload */
osTimerId_t swTimerBtUploadHandle;
const osTimerAttr_t swTimerBtUpload_attributes = {
  .name = "swTimerBtUpload"
};
/* Definitions for mutexI2C */
osMutexId_t mutexI2CHandle;
const osMutexAttr_t mutexI2C_attributes = {
  .name = "mutexI2C"
};
/* Definitions for semUartTxDone */
osSemaphoreId_t semUartTxDoneHandle;
const osSemaphoreAttr_t semUartTxDone_attributes = {
  .name = "semUartTxDone"
};
/* Definitions for evtSystemFlags */
osEventFlagsId_t evtSystemFlagsHandle;
const osEventFlagsAttr_t evtSystemFlags_attributes = {
  .name = "evtSystemFlags"
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void vtask_Sensor(void *argument);
void vtask_BtRx(void *argument);
void vtask_BtTx(void *argument);
void vtask_Menu(void *argument);
void vtask_Display(void *argument);
void vtask_Monitor(void *argument);
void TimerBtUpload_Callback(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* Hook prototypes */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName);
void vApplicationMallocFailedHook(void);

/* USER CODE BEGIN 4 */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName)
{
   /* Run time stack overflow checking is performed if
   configCHECK_FOR_STACK_OVERFLOW is defined to 1 or 2. This hook function is
   called if a stack overflow is detected. */
}
/* USER CODE END 4 */

/* USER CODE BEGIN 5 */
void vApplicationMallocFailedHook(void)
{
   /* vApplicationMallocFailedHook() will only be called if
   configUSE_MALLOC_FAILED_HOOK is set to 1 in FreeRTOSConfig.h. It is a hook
   function that will get called if a call to pvPortMalloc() fails.
   pvPortMalloc() is called internally by the kernel whenever a task, queue,
   timer or semaphore is created. It is also called by various parts of the
   demo application. If heap_1.c or heap_2.c are used, then the size of the
   heap available to pvPortMalloc() is defined by configTOTAL_HEAP_SIZE in
   FreeRTOSConfig.h, and the xPortGetFreeHeapSize() API function can be used
   to query the size of free heap space that remains (although it does not
   provide information on how the remaining heap might be fragmented). */
}
/* USER CODE END 5 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */
  /* Create the mutex(es) */
  /* creation of mutexI2C */
  mutexI2CHandle = osMutexNew(&mutexI2C_attributes);

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* Create the semaphores(s) */
  /* creation of semUartTxDone */
  semUartTxDoneHandle = osSemaphoreNew(1, 0, &semUartTxDone_attributes);

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* Create the timer(s) */
  /* creation of swTimerBtUpload */
  swTimerBtUploadHandle = osTimerNew(TimerBtUpload_Callback, osTimerPeriodic, NULL, &swTimerBtUpload_attributes);

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of queueBtTxFrame */
  queueBtTxFrameHandle = osMessageQueueNew (8, 64, &queueBtTxFrame_attributes);

  /* creation of queueSensorData */
  queueSensorDataHandle = osMessageQueueNew (1, 40, &queueSensorData_attributes);

  /* creation of queueMenuMsg */
  queueMenuMsgHandle = osMessageQueueNew (16, 4, &queueMenuMsg_attributes);

  /* creation of queueBtCmd */
  queueBtCmdHandle = osMessageQueueNew (16, 32, &queueBtCmd_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* creation of taskSensor */
  taskSensorHandle = osThreadNew(vtask_Sensor, NULL, &taskSensor_attributes);

  /* creation of taskBtRx */
  taskBtRxHandle = osThreadNew(vtask_BtRx, NULL, &taskBtRx_attributes);

  /* creation of taskBtTx */
  taskBtTxHandle = osThreadNew(vtask_BtTx, NULL, &taskBtTx_attributes);

  /* creation of taskMenu */
  taskMenuHandle = osThreadNew(vtask_Menu, NULL, &taskMenu_attributes);

  /* creation of taskDisplay */
  taskDisplayHandle = osThreadNew(vtask_Display, NULL, &taskDisplay_attributes);

  /* creation of taskMonitor */
  taskMonitorHandle = osThreadNew(vtask_Monitor, NULL, &taskMonitor_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* creation of evtSystemFlags */
  evtSystemFlagsHandle = osEventFlagsNew(&evtSystemFlags_attributes);

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  /* Infinite loop */
  for(;;)
  {
    osDelay(1);
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_vtask_Sensor */
/**
* @brief Function implementing the taskSensor thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_vtask_Sensor */
void vtask_Sensor(void *argument)
{
  /* USER CODE BEGIN vtask_Sensor */
        /* 上次唤醒时刻 */
        TickType_t xLastWakeTime = xTaskGetTickCount();
        /* 本次读到的传感器原始数据 */
        MPU6050_Data data;

        for (;;)
        {
                if (bsp_i2c_lock(50U) != 0U)
                {
                        MPU6050_ReadAll(&data);
                        bsp_i2c_unlock();

                        if (app_steps_update(&data, (uint32_t)HAL_GetTick()) != 0U)
                        {
                                osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);
                        }
                        xQueueOverwrite(queueSensorDataHandle, &data);
                }

                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(20));
        }
  /* USER CODE END vtask_Sensor */
}

/* USER CODE BEGIN Header_vtask_BtRx */
/**
* @brief Function implementing the taskBtRx thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_vtask_BtRx */
void vtask_BtRx(void *argument)
{
  /* USER CODE BEGIN vtask_BtRx */
  /* Infinite loop */
        for (;;)
        {
                Bluetooth_ProcessReceived();
        }
  /* USER CODE END vtask_BtRx */
}

/* USER CODE BEGIN Header_vtask_BtTx */
/**
* @brief Function implementing the taskBtTx thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_vtask_BtTx */
void vtask_BtTx(void *argument)
{
  /* USER CODE BEGIN vtask_BtTx */
  /* Infinite loop */
        /* 事件标志返回值 */
        uint32_t flags;
        /* UART 泵循环计数 */
        uint8_t n;
          for(;;)
          {
                  flags = osEventFlagsWait(evtSystemFlagsHandle, EVT_UPLOAD_TICK,
                           osFlagsWaitAny, pdMS_TO_TICKS(200));
                  if ((flags & EVT_UPLOAD_TICK) != 0U)
                  {
                          osEventFlagsClear(evtSystemFlagsHandle, EVT_UPLOAD_TICK);

                          BtApp_OnUploadTick();
                  }

                  for (n = 0U; n < 4U; n++)
                  {
                          if (bsp_uart_tx_pump(BSP_UART_TX_WAIT_MS) == 0U)
                          {
                                  break;
                          }
                  }
          }
  /* USER CODE END vtask_BtTx */
}

/* USER CODE BEGIN Header_vtask_Menu */
/**
* @brief Function implementing the taskMenu thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_vtask_Menu */
void vtask_Menu(void *argument)
{
  /* USER CODE BEGIN vtask_Menu */
  /* Infinite loop */
        /* 本次输入消息（编码器增量 + 按键事件） */
        MenuMsg msg;
        for(;;)
        {
                /* 等待20ms，如果有输入，不等直接执行下面 */
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));

                msg.delta    = app_input_encoder_delta();
                msg.button   = app_input_button_scan();
                msg.reserved = 0U;

                if ((msg.delta != 0) || (msg.button != BTN_NONE))
                {
                        osMessageQueuePut(queueMenuMsgHandle, &msg, 0U, 0U);
                        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);
                }
        }
  /* USER CODE END vtask_Menu */
}

/* USER CODE BEGIN Header_vtask_Display */
/**
* @brief Function implementing the taskDisplay thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_vtask_Display */
void vtask_Display(void *argument)
{
  /* USER CODE BEGIN vtask_Display */
  /* Infinite loop */
        /* 传给 UI 的一帧数据模型 */
        AppUiModel_t model;
        /* 传感器快照 */
        MPU6050_Data sensor;
        /* 本次要处理/丢弃的菜单消息 */
        MenuMsg msg;
        /* 事件标志返回值 */
        uint32_t flags;
        /* 1 = 已经拿到过有效传感器数据 */
        uint8_t sensor_valid = 0U;
        memset(&sensor, 0, sizeof(sensor));

        for (;;)
        {
                flags = osEventFlagsWait(evtSystemFlagsHandle,
                                         EVT_DISPLAY_DIRTY| EVT_ALARM_HIT,
                                         osFlagsWaitAny, pdMS_TO_TICKS(200));
                /* CMSIS-RTOS2 超时/出错时返回 osFlagsErrorXxx（bit31 = 1，超时 = 0xFFFFFFFE），
		   其 bit2/bit3 也是 1，会被下面两个 if 误判成事件发生，所以必须先清零，否则熄屏不触发。 */
                if ((flags & osFlagsError) != 0U)
                {
                        flags = 0U;
                }

                if ((flags & EVT_DISPLAY_DIRTY) != 0U)
                {
                        osEventFlagsClear(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);
                }

                if ((flags & EVT_ALARM_HIT) != 0U)
                {
                        osEventFlagsClear(evtSystemFlagsHandle, EVT_ALARM_HIT);
                        app_alarm_banner();
                }

                while (osMessageQueueGet(queueMenuMsgHandle, &msg, NULL, 0U) == osOK)
                {
                        /* 闹钟响铃期间：任何一次按键/转动都先停铃（这一分钟内不再响） */
                        if (app_alarm_GetAlarmActive() != 0U)
                        {
                                app_alarm_stop();
                        }

                        if (app_ui_on_input(&msg) == APP_UI_ACT_TOGGLE_UPLOAD)
                        {
                                BtApp_SetUpload((uint8_t)((BtApp_GetUpload() == 0U) ? 1U : 0U));
                        }
                }
                /* 闹钟振铃节拍：响一下停一下 */
                app_alarm_beep_tick((uint32_t)HAL_GetTick());

                if (xQueuePeek(queueSensorDataHandle, &sensor, 0) == pdTRUE)
                {
                        sensor_valid = 1U;
                }

                model.sensor       = &sensor;
                model.sensor_valid = sensor_valid;
                model.alarm_set    = BtApp_GetAlarm(&model.alarm_hour, &model.alarm_min);

                if (bsp_i2c_lock(100U) != 0U)
                {
                        app_ui_render(&model);
                        bsp_i2c_unlock();
                }
        }
  /* USER CODE END vtask_Display */
}

/* USER CODE BEGIN Header_vtask_Monitor */
/**
* @brief Function implementing the taskMonitor thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_vtask_Monitor */
void vtask_Monitor(void *argument)
{
  /* USER CODE BEGIN vtask_Monitor */
  /* Infinite loop */
        /* 上次唤醒时刻 */
        TickType_t xLastWakeTime = xTaskGetTickCount();
        for(;;)
        {
                if (BtApp_OnHousekeeping() != 0U)
                {
                        osEventFlagsSet(evtSystemFlagsHandle, EVT_ALARM_HIT);
                }
                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
        }
  /* USER CODE END vtask_Monitor */
}

/* TimerBtUpload_Callback function */
void TimerBtUpload_Callback(void *argument)
{
  /* USER CODE BEGIN TimerBtUpload_Callback */
        osEventFlagsSet(evtSystemFlagsHandle, EVT_UPLOAD_TICK);
  /* USER CODE END TimerBtUpload_Callback */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

