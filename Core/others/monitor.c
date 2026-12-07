#include "monitor.h"

extern volatile faultStats_t g_stats;

extern osThreadId_t taskSensorHandle;
extern osThreadId_t taskBtRxHandle;
extern osThreadId_t taskBtTxHandle;
extern osThreadId_t taskMenuHandle;
extern osThreadId_t taskDisplayHandle;
extern osThreadId_t taskMonitorHandle;
extern osMessageQueueId_t queueBtCmdHandle;
extern osEventFlagsId_t evtSystemFlagsHandle;

/**
 * @brief  栈溢出钩子回调：记录任务名并置致命标志
 */
void Monitor_HookStackOverflow(const char* task_name)
{
        g_stats.ovf_hit = 1U;

        if (task_name != NULL)
        {
                strncpy((char*)g_stats.ovf_task, task_name, MONITOR_NAME_MAX - 1U);
                g_stats.ovf_task[MONITOR_NAME_MAX - 1U] = '\0';
        }
}

/**
 * @brief  堆分配失败钩子回调：置致命标志
 */
void Monitor_HookMallocFailed(void)
{
        g_stats.malloc_failed = 1U;
}

/**
 * @brief  记录"某个 RTOS 对象创建失败（返回 NULL）"
 */
void Monitor_HookCreateFailed(void)
{
        g_stats.create_failed = 1U;
}

/**
 * @brief  记录一个任务的剩余栈水位
 * @param  idx  g_stats 里的槽位下标
 * @param  name 任务名
 * @param  h    CMSIS-RTOS2 线程句柄
 */
static void snap_stack(uint8_t idx, const char* name, osThreadId_t h)
{
        /* 剩余栈（字），句柄为 NULL 时填 0xFFFFFFFF 表示无效 */
        uint32_t hi = (h != NULL) ? (uint32_t)uxTaskGetStackHighWaterMark((TaskHandle_t)h)
                                  : 0xFFFFFFFFU;

        g_stats.stack_free[idx] = hi;
        strncpy((char*)g_stats.task_name[idx], name, MONITOR_NAME_MAX - 1U);
        g_stats.task_name[idx][MONITOR_NAME_MAX - 1U] = '\0';
}

/**
 * @brief  每秒刷新统计快照
 * @retval 1 = 5 个任务心跳位都齐，0 = 有任务掉线
 */
uint8_t Monitor_Snapshot(void)
{
        const BspUartStats_t* u = bsp_uart_stats();
        const BspI2cStats_t* i  = bsp_i2c_stats();
        const BtProtoStats_t* p = bt_proto_stats();
        BtCmdMsg_t msg;
        /* 事件标志返回值 */
        uint32_t flags;
        /* 当前剩余堆（字节） */
        uint32_t heap_free;

        g_stats.uart_err      = u->uart_err;
        g_stats.uart_rearm    = u->uart_rearm;
        g_stats.rx_bytes      = u->rx_bytes;
        g_stats.rx_lost_bytes = u->rx_lost_bytes;
        g_stats.tx_frames     = u->tx_frames;
        g_stats.tx_timeout    = u->tx_timeout;
        g_stats.tx_drop       = u->tx_drop;
        g_stats.tx_err        = u->tx_err;

        g_stats.rx_frames   = p->rx_frames;
        g_stats.rx_errors   = p->rx_errors;
        g_stats.rx_noise    = p->rx_noise;
        g_stats.rx_resync   = p->rx_resync;
        g_stats.rx_timeouts = p->rx_timeouts;

        g_stats.i2c_err     = i->err;
        g_stats.i2c_recover = i->recover;
        g_stats.i2c_lock_to = i->lock_to;

        g_stats.mpu_read_err = MPU6050_GetReadErrors();
        g_stats.mpu_online   = (mpu6050_diag.init_result == 0U) ? 1U : 0U;

        heap_free         = (uint32_t)xPortGetFreeHeapSize();
        g_stats.heap_free = heap_free;
        if (heap_free < g_stats.heap_min)
        {
                g_stats.heap_min = heap_free;
        }

        snap_stack(0U, "taskSensor", taskSensorHandle);
        snap_stack(1U, "taskDisplay", taskDisplayHandle);
        snap_stack(2U, "taskMenu", taskMenuHandle);
        snap_stack(3U, "taskBtRx", taskBtRxHandle);
        snap_stack(4U, "taskBtTx", taskBtTxHandle);
        snap_stack(5U, "taskMonitor", taskMonitorHandle);

        g_stats.uptime_s = HAL_GetTick() / 1000U;

        while (osMessageQueueGet(queueBtCmdHandle, &msg, NULL, 0U) == osOK)
        {
                g_stats.cmd_frames++;
                g_stats.last_cmd    = msg.cmd;
                g_stats.last_cmd_ms = HAL_GetTick();
        }

        flags              = osEventFlagsGet(evtSystemFlagsHandle);
        g_stats.alive_mask = (uint16_t)(flags & EVT_ALIVE_ALL);
        osEventFlagsClear(evtSystemFlagsHandle, EVT_ALIVE_ALL);

        return ((g_stats.alive_mask == (uint16_t)EVT_ALIVE_ALL) ? 1U : 0U);
}

/**
 * @brief  是否发生过致命错误，包括栈溢出/堆分配/freertos对象创建失败
 */
uint8_t Monitor_HasFatal(void)
{
        return ((g_stats.ovf_hit != 0U) || (g_stats.malloc_failed != 0U) ||
                (g_stats.create_failed != 0U))
                   ? 1U
                   : 0U;
}

/**
 * @brief  初始化 DWT 周期计数器（CPU 占用率统计用）
 */
void Monitor_RunTimeInit(void)
{
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
        DWT->CYCCNT = 0U;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
 * @brief  读 DWT 周期计数
 */
uint32_t Monitor_RunTimeGet(void)
{
        return DWT->CYCCNT;
}

/**
 * @brief  监控模块初始化，记录复位原因+初始化掉电(PVD)检测
 */
void Monitor_Init(void)
{
        memset((void*)&g_stats, 0, sizeof(g_stats));

        g_stats.heap_free  = (uint32_t)xPortGetFreeHeapSize();
        g_stats.heap_min   = g_stats.heap_free;
        g_stats.mpu_online = (mpu6050_diag.init_result == 0U) ? 1U : 0U;

        TimeStore_SnapResetFlags();
        TimeStore_time_boot();
        TimeStore_brownout_init();
}
