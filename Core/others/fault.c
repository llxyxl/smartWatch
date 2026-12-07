#include "fault.h"

#include <string.h>

#include "main.h"

/* 全局统计快照 */
volatile faultStats_t g_stats;

/* BKP 的 DR1..DR10 在结构体里是连续排列的，用下标访问省分支 */
#define FAULT_BKP(i) (((volatile uint32_t*)&BKP->DR1)[(i)])

/* 各字段在 BKP 里的起始下标（DR1 记为 0） */
#define FAULT_DR_MAGIC 0U /* DR1     : APP_FAULT_MAGIC            */
#define FAULT_DR_KIND 1U  /* DR2     : 故障类型                    */
#define FAULT_DR_CFSR 2U  /* DR3-DR4 : CFSR                        */
#define FAULT_DR_HFSR 4U  /* DR5-DR6 : HFSR                        */
#define FAULT_DR_BFAR 6U  /* DR7-DR8 : BFAR                        */
#define FAULT_DR_PC 8U    /* DR9-DR10: 出错指令地址                */

/* 复位后读回来的快照；全程序只读 */
static FaultInfo_t s_info;

/**
 * @brief  写一个 16 位 BKP 数据寄存器（F1 的 DRx 只有低 16 位有效）
 */
static void bkp_write16(uint8_t idx, uint16_t v)
{
        FAULT_BKP(idx) = (uint32_t)v;
}

/**
 * @brief  读一个 16 位 BKP 数据寄存器
 */
static uint16_t bkp_read16(uint8_t idx)
{
        return (uint16_t)(FAULT_BKP(idx) & 0xFFFFU);
}

/**
 * @brief  写一个 32 位值（高 16 位进 idx，低 16 位进 idx+1）
 */
static void bkp_write32(uint8_t idx, uint32_t v)
{
        bkp_write16(idx, (uint16_t)(v >> 16));
        bkp_write16((uint8_t)(idx + 1U), (uint16_t)(v & 0xFFFFU));
}

/**
 * @brief  读一个 32 位值（按 bkp_write32 的顺序拼回来）
 */
static uint32_t bkp_read32(uint8_t idx)
{
        return (((uint32_t)bkp_read16(idx)) << 16) |
               ((uint32_t)bkp_read16((uint8_t)(idx + 1U)));
}

void Fault_EarlyInit(void)
{
        /* PWR 时钟在 HAL_MspInit() 里已经开过（__HAL_RCC_PWR_CLK_ENABLE()），
     这里只补 BKP 时钟和备份域写保护位 */
        __HAL_RCC_BKP_CLK_ENABLE();

        /* DBP = 1：只有上电复位才会清零，软复位/看门狗复位都保留，
     所以 fault 里可以直接写 BKP，不必再解锁 */
        HAL_PWR_EnableBkUpAccess();
}

void Fault_Load(void)
{
        memset(&s_info, 0, sizeof(s_info));

        if (bkp_read16(FAULT_DR_MAGIC) != FAULT_MAGIC)
        {
                return; /* 没记录过（冷启动）或记录被 AppFault_Clear() 作废 */
        }

        s_info.kind = (uint8_t)(bkp_read16(FAULT_DR_KIND) & 0xFFU);
        s_info.cfsr = bkp_read32(FAULT_DR_CFSR);
        s_info.hfsr = bkp_read32(FAULT_DR_HFSR);
        s_info.bfar = bkp_read32(FAULT_DR_BFAR);
        s_info.pc   = bkp_read32(FAULT_DR_PC);

        s_info.valid = 1U;
}

const FaultInfo_t* AppFault_GetInfo(void)
{
        return &s_info;
}

void Fault_Clear(void)
{
        bkp_write16(FAULT_DR_MAGIC, 0U);
        memset(&s_info, 0, sizeof(s_info));
}

/**
 * @brief  统一出口：写 BKP -> 软复位（本函数不返回）
 * @param  kind 故障类型
 * @param  cfsr/hfsr/bfar/pc 现场
 * @note   先写数据、最后写 magic：写到一半掉电时不会被误当成有效现场。
 */
static void fault_save_and_reset(uint32_t kind, uint32_t cfsr, uint32_t hfsr,
                                 uint32_t bfar, uint32_t pc)
{
        /* fault 里再进中断没意义，而且复位马上就来 */
        __disable_irq();

        /* 防御性再置一次 DBP（掉电后第一次运行时 DBP 还是 0，
     虽然正常情况下 AppFault_EarlyInit() 已经置过了） */
        PWR->CR |= PWR_CR_DBP;

        bkp_write16(FAULT_DR_KIND, (uint16_t)(kind & 0xFFU));
        bkp_write32(FAULT_DR_CFSR, cfsr);
        bkp_write32(FAULT_DR_HFSR, hfsr);
        bkp_write32(FAULT_DR_BFAR, bfar);
        bkp_write32(FAULT_DR_PC, pc);
        bkp_write16(FAULT_DR_MAGIC, FAULT_MAGIC);

        NVIC_SystemReset();

        /* 正常情况下走不到这里；万一复位没生效就停住，交给 IWDG（8 s）兜底 */
        for (;;)
        {
        }
}

void fault_entry(uint32_t* frame, uint32_t kind)
{
        uint32_t pc = 0U;

        /* 异常栈帧：frame[0..3]=R0-R3, [4]=R12, [5]=LR, [6]=PC, [7]=xPSR */
        if (frame != NULL)
        {
                pc = frame[6];
        }

        fault_save_and_reset(kind, SCB->CFSR, SCB->HFSR, SCB->BFAR, pc);
}

void Fault_ReportInitError(void)
{
        /* 初始化阶段失败时没有异常栈帧，也没有 CFSR/HFSR/BFAR 可读，
     只留一个"类型 = INIT"的记录 */
        fault_save_and_reset(FAULT_KIND_INIT, 0U, 0U, 0U, 0U);
}

/**
 * @brief  取统计快照指针
 */
const faultStats_t* Monitor_GetStats(void)
{
        return (const faultStats_t*)&g_stats;
}
