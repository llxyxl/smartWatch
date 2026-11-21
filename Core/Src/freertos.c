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
/* Definitions for taskDisplay */
osThreadId_t taskDisplayHandle;
const osThreadAttr_t taskDisplay_attributes = {
  .name = "taskDisplay",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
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
void vtask_Display(void *argument);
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

  /* creation of taskDisplay */
  taskDisplayHandle = osThreadNew(vtask_Display, NULL, &taskDisplay_attributes);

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

                        // TODO 计步更新
                        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);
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
        /* 事件标志返回值 */
        uint32_t flags;
        /* 传感器数据 */
        MPU6050_Data sensor;
        /* 1 = 已经拿到过有效传感器数据 */
        uint8_t sensor_valid = 0U;
        /* 传给 UI 的一帧数据模型 */
        AppUiModel_t model;
  /* Infinite loop */
        for(;;)
          {
                flags = osEventFlagsWait(evtSystemFlagsHandle,
                  EVT_DISPLAY_DIRTY,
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

                if (xQueuePeek(queueSensorDataHandle, &sensor, 0) == pdTRUE)
                {
                        sensor_valid = 1U;
                }
                model.sensor       = &sensor;
                model.sensor_valid = sensor_valid;

                if (bsp_i2c_lock(100U) != 0U)
                {
                        app_ui_render(&model);
                        bsp_i2c_unlock();
                }
          }
  /* USER CODE END vtask_Display */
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

/**TODO 步数设置
 * @brief  直接设置步数
 * @param  steps 新的步数
 */
void app_steps_set(uint32_t steps)
{

}

/**
 * @brief  在指定行写一行文本
 */
static void ui_line(uint8_t row, const char* s)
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
static void ui_clear_rows(void)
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
static void fmt_fix(char* dst, size_t n, const char* tag, float v,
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
 * @brief  ATTITUDE 页：pitch / roll / yaw（度）
 */
static void view_attitude(const AppUiModel_t* m)
{
        /* 行文本缓冲 */
        char buf[40];

        ui_line(0U, "ATTITUDE");

        if ((m->sensor != NULL) && (m->sensor_valid != 0U))
        {
                fmt_fix(buf, sizeof(buf), "PITCH", m->sensor->pitch, 1U, 7U, "");
                ui_line(1U, buf);
                fmt_fix(buf, sizeof(buf), "ROLL ", m->sensor->roll, 1U, 7U, "");
                ui_line(3U, buf);
                fmt_fix(buf, sizeof(buf), "YAW  ", m->sensor->yaw, 1U, 7U, "");
                ui_line(5U, buf);
        }
        else
        {
                ui_line(1U, "PITCH      --");
                ui_line(3U, "ROLL       --");
                ui_line(5U, "YAW        --");
        }
}

/**
 * @brief  根据输入的模型绘制对应内容
 */
static void ui_view(const AppUiModel_t* m)
{
        ui_clear_rows();

        view_attitude(m);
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

/* USER CODE END Application */

