#ifndef APP_FAULT_H
#define APP_FAULT_H

#include <stdint.h>

#define MONITOR_TASK_MAX 6U  /* 监控槽位数：monitor/sensor/display/menu/BtRx/BtTx 六个线程 */
#define MONITOR_NAME_MAX 12U /* 任务名字符串长度（含结束符 '\0'） */

/* 全系统统计快照 */
typedef struct
{
        uint32_t uart_err;      /* USART 错误中断次数（PE/FE/NE/ORE/DMA 错误）        */
        uint32_t uart_rearm;    /* 接收重新武装（停止+重启 DMA）成功次数              */
        uint32_t rx_bytes;      /* 累计接收字节数                                    */
        uint32_t rx_lost_bytes; /* 流缓冲溢出丢掉的字节数                            */
        uint32_t tx_frames;     /* 成功发完的帧数                                    */
        uint32_t tx_timeout;    /* 等 TX DMA 完成超时次数                            */
        uint32_t tx_drop;       /* 队列满丢帧次数                                    */
        uint32_t tx_err;        /* 发送 HAL 出错次数                                 */

        uint32_t rx_frames;   /* 解析成功的完整帧数                                */
        uint32_t rx_errors;   /* 坏帧数（校验和/长度/STX-ETX 非法）                */
        uint32_t rx_noise;    /* 等 STX 期间丢掉的噪声字节数                        */
        uint32_t rx_resync;   /* 出错后重新同步（丢到下一个 STX）的次数             */
        uint32_t rx_timeouts; /* 帧没收完超时、强制复位的次数                       */

        uint32_t i2c_err;     /* I2C 操作失败次数                                  */
        uint32_t i2c_recover; /* I2C 总线恢复次数                                  */
        uint32_t i2c_lock_to; /* 获取 I2C 互斥量超时次数                            */

        uint32_t mpu_read_err; /* MPU6050 读失败累计次数                            */
        uint8_t mpu_online;    /* 1 = MPU6050 在线                                    */

        uint32_t cmd_frames;  /* 收到的合法命令帧数                                */
        uint8_t last_cmd;     /* 最近一条命令号                                  */
        uint32_t last_cmd_ms; /* 最近一条命令到达时刻                                */

        uint16_t alive_mask;                                        /* 各任务心跳位或出来的掩码 */
        uint32_t stack_free[MONITOR_TASK_MAX];                  /* 各任务剩余栈水位（字）      */
        char task_name[MONITOR_TASK_MAX][MONITOR_NAME_MAX]; /* 各槽位任务名  */
        uint32_t heap_free;                                         /* FreeRTOS 堆当前剩余字节  */
        uint32_t heap_min;                                          /* 堆历史最小剩余  */

        uint32_t hk_count;   /* 心跳次数  */
        uint32_t wdt_feeds;  /* 喂狗次数  */
        uint32_t wdt_blocks; /* 因任务未全心跳而推迟喂狗的次数 */

        uint32_t reset_flags;                /* 上电锁存的 RCC->CSR 复位原因位（1=IWDG 2=WWDG 4=SW 8=POR 0x10=LPWR） */
        uint8_t create_failed;               /* 1 = 有线程/队列/信号量创建失败                     */
        uint8_t ovf_hit;                     /* 1 = 发生过栈溢出  */
        uint8_t malloc_failed;               /* 1 = 发生过堆分配失败 */
        char ovf_task[MONITOR_NAME_MAX]; /* 溢出回调记录下来的任务名 */
        uint32_t uptime_s;                   /* 上电以来运行秒数  */
} faultStats_t;

/**
 * @brief  故障类型（写进 BKP，DEBUG 页和文本上报都用它）
 * @note   1..4 是 Cortex-M3 的四个 fault；5 是 Error_Handler（HAL/初始化失败）
 */
#define FAULT_KIND_NONE  0U /* 没有现场                 */
#define FAULT_KIND_HARD  1U /* HardFault                */
#define FAULT_KIND_MEM   2U /* MemManage（现在升级到 Hard） */
#define FAULT_KIND_BUS   3U /* BusFault（现在升级到 Hard）  */
#define FAULT_KIND_USAGE 4U /* UsageFault（现在升级到 Hard）*/
#define FAULT_KIND_INIT  5U /* Error_Handler            */

/* BKP 里的有效标记：改这个值等于让旧记录失效 */
#define FAULT_MAGIC 0xA5C3U

/**
 * @brief  复位后读回来的故障现场快照
 */
typedef struct
{
        uint8_t  valid; /* 1 = BKP 里有有效现场（上次启动前崩过） */
        uint8_t  kind;  /* APP_FAULT_KIND_xxx                     */
        uint32_t cfsr;  /* SCB->CFSR：配置/用法/总线/存储管理状态   */
        uint32_t hfsr;  /* SCB->HFSR：HardFault 状态               */
        uint32_t bfar;  /* SCB->BFAR：总线故障地址（BFARVALID 才准）*/
        uint32_t pc;    /* 出错指令地址（从异常栈帧里取）           */
} FaultInfo_t;

/**
 * @brief  尽早初始化：开 BKP 时钟并解除备份域写保护
 * @note   放在 HAL_MspInit() 的 USER CODE BEGIN MspInit 1 里调用（PWR 时钟在它上一行已经开好），
 *         这样任何 MX_xxx_Init() 里出的错也能记录（Error_Handler 会写 BKP）。
 */
void Fault_EarlyInit(void);

/**
 * @brief  从 BKP 读回上次的现场，填进内部快照
 * @note   放在 main() 的 USER CODE BEGIN 2 最前面（早于业务层初始化），
 *         这样 AppMonitor / BtApp 一跑起来就能读到。
 */
void Fault_Load(void);

/**
 * @brief  取故障现场快照（永不为 NULL）
 */
const FaultInfo_t* AppFault_GetInfo(void);

/**
 * @brief  丢掉 BKP 里的现场（调试用；也会把内部快照清成"无故障"）
 */
void Fault_Clear(void);

/**
 * @brief  Error_Handler 专用：记一笔 KIND_INIT 后软复位，不返回
 * @note   只记录"初始化阶段失败"这个事实：现场里 CFSR/HFSR/BFAR/PC 都是 0，
 *         具体是哪个外设要看调试器断在 Error_Handler 的调用点。
 */
void Fault_ReportInitError(void);

/**
 * @brief  异常入口：记录现场并 NVIC_SystemReset()，不返回
 * @param  frame 异常栈帧（R0,R1,R2,R3,R12,LR,PC,xPSR 各一个字），由 naked stub 传进来
 * @param  kind  APP_FAULT_KIND_xxx
 * @note   只给 stm32f1xx_it.c 里的汇编 stub 调用，别在任务里调它（会复位）。
 */
void fault_entry(uint32_t* frame, uint32_t kind);

const faultStats_t* Monitor_GetStats(void);

#endif /* APP_FAULT_H */
