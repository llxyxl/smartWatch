#include "time_store.h"

#include <string.h>

extern volatile faultStats_t g_stats;

static uint8_t s_inited      = 0U;
static uint8_t s_valid       = 0U; /* RAM 里有合法的最新记录      */
static uint8_t s_active_page = 0U; /* 最新记录所在页 = 继续追加的页 */
static uint8_t s_next_slot   = 0U; /* 追加点（该页内下一个空槽）    */
static uint32_t s_seq        = 0U; /* 最新记录的序号                */
static uint32_t s_epoch      = 0U; /* 最新记录的时间                */
static uint8_t s_flags       = 0U; /* 最新记录的 flags（谁写的）    */

/* 上电时锁存的复位原因位 */
static uint8_t s_boot_flags = 0U;
/* 对外状态快照，TimeStore_GetInfo() 返回它的一份拷贝 */
static TimeStoreInfo_t s_info;

/**
 * @brief  页号，是该页在 Flash 中的起始绝对地址
 * @param  page 页号（0 = 第一页，1 = 第二页）
 * @retval 该页起始地址
 */
static uint32_t page_addr(uint8_t page)
{
        return TIME_STORE_BASE_ADDR + ((uint32_t)page * TIME_STORE_PAGE_SIZE);
}

/**
 * @brief  页号 + 槽号，是该槽在 Flash 中的绝对地址
 * @param  page 页号 0..1
 * @param  slot 槽号 0..TIME_STORE_SLOTS-1
 * @retval 绝对地址 = 页起始 + 槽号 * 16
 */
static uint32_t slot_addr(uint8_t page, uint8_t slot)
{
        return page_addr(page) + ((uint32_t)slot * TIME_STORE_REC_SIZE);
}

/**
 * @brief  从字节流按小端读一个 uint16
 * @param  p 源缓冲（至少 2 字节）
 */
static uint16_t rd_u16(const uint8_t* p)
{
        return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

/**
 * @brief  从字节流按小端读一个 uint32
 * @param  p 源缓冲（至少 4 字节）
 */
static uint32_t rd_u32(const uint8_t* p)
{
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/**
 * @brief  按小端把 uint16 写进字节流
 * @param  p 目标缓冲（至少 2 字节）
 * @param  v 待写入的值
 */
static void wr_u16(uint8_t* p, uint16_t v)
{
        p[0] = (uint8_t)(v & 0xFFU);
        p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

/**
 * @brief  按小端把 uint32 写进字节流
 * @param  p 目标缓冲（至少 4 字节）
 * @param  v 待写入的值
 */
static void wr_u32(uint8_t* p, uint32_t v)
{
        p[0] = (uint8_t)(v & 0xFFU);
        p[1] = (uint8_t)((v >> 8) & 0xFFU);
        p[2] = (uint8_t)((v >> 16) & 0xFFU);
        p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

/**
 * @brief  CRC16-CCITT（poly 0x1021，初值 0xFFFF）
 */
static uint16_t crc16(const uint8_t* p, uint8_t len)
{
        uint16_t crc = 0xFFFFU; /* CRC寄存器初值 */
        /* 遍历输入字节的下标 */
        uint8_t i;
        /* 每个字节要处理的 8 个 bit 的下标 */
        uint8_t b;

        for (i = 0U; i < len; i++)
        {
                crc ^= (uint16_t)((uint16_t)p[i] << 8);
                for (b = 0U; b < 8U; b++)
                {
                        if ((crc & 0x8000U) != 0U)
                        {
                                crc = (uint16_t)((crc << 1) ^ 0x1021U);
                        }
                        else
                        {
                                crc = (uint16_t)(crc << 1);
                        }
                }
        }

        return crc;
}

/**
 * @brief  记录是否整条都是 0xFF（空白Flash）
 */
static uint8_t rec_is_erased(const uint8_t* r)
{
        /* 逐字节检查是否仍然全是 0xFF */
        uint8_t i;

        for (i = 0U; i < TIME_STORE_REC_SIZE; i++)
        {
                if (r[i] != 0xFFU)
                {
                        return 0U;
                }
        }

        return 1U;
}

/**
 * @brief  记录是否合法：magic + 版本 + CRC + 尾部标记全对
 */
static uint8_t rec_is_valid(const uint8_t* r)
{
        if (rd_u16(&r[TIME_STORE_OFF_MAGIC]) != TIME_STORE_MAGIC)
        {
                return 0U;
        }
        if (r[TIME_STORE_OFF_VER] != TIME_STORE_VERSION)
        {
                return 0U;
        }
        if (rd_u16(&r[TIME_STORE_OFF_TAIL]) != TIME_STORE_TAIL)
        {
                return 0U;
        }
        if (rd_u16(&r[TIME_STORE_OFF_CRC]) != crc16(r, TIME_STORE_CRC_LEN))
        {
                return 0U;
        }

        return 1U;
}

/**
 * @brief  组一条记录
 * @param  flags 记录里的 flags 字节（TIME_STORE_FLAG_xxx，bit0 = 掉电即时保存）
 */
static void rec_encode(uint8_t* r, uint32_t seq, uint32_t epoch, uint8_t flags)
{
        memset(r, 0, TIME_STORE_REC_SIZE);

        wr_u16(&r[TIME_STORE_OFF_MAGIC], TIME_STORE_MAGIC);
        r[TIME_STORE_OFF_VER]   = TIME_STORE_VERSION;
        r[TIME_STORE_OFF_FLAGS] = flags;
        wr_u32(&r[TIME_STORE_OFF_SEQ], seq);
        wr_u32(&r[TIME_STORE_OFF_EPOCH], epoch);
        wr_u16(&r[TIME_STORE_OFF_CRC], crc16(r, TIME_STORE_CRC_LEN));
        wr_u16(&r[TIME_STORE_OFF_TAIL], TIME_STORE_TAIL);
}

/**
 * @brief  往指定槽写一条记录并回读校验
 * @param  flags 写进记录的 flags 字节
 * @retval 1 = 写入且回读一致
 */
static uint8_t rec_program(uint8_t page, uint8_t slot, uint32_t seq, uint32_t epoch, uint8_t flags)
{
        /* 待写入的 16 字节记录缓冲 */
        uint8_t rec[TIME_STORE_REC_SIZE];
        /* 回读缓冲，写完立刻读回来核对，确认真的保存了 */
        uint8_t back[TIME_STORE_REC_SIZE];
        /* 该槽在 Flash 里的绝对地址 */
        uint32_t addr = slot_addr(page, slot);

        rec_encode(rec, seq, epoch, flags);

        if (TimeStore_FlashWrite(addr, rec, TIME_STORE_HEAD_LEN) == 0U)
        {
                return 0U;
        }
        if (TimeStore_FlashWrite(addr + TIME_STORE_HEAD_LEN,
                                 &rec[TIME_STORE_HEAD_LEN],
                                 (uint16_t)(TIME_STORE_REC_SIZE - TIME_STORE_HEAD_LEN)) == 0U)
        {
                return 0U;
        }

        if (TimeStore_FlashRead(addr, back, TIME_STORE_REC_SIZE) == 0U)
        {
                return 0U;
        }
        if (rec_is_valid(back) == 0U)
        {
                return 0U;
        }
        if (rd_u32(&back[TIME_STORE_OFF_SEQ]) != seq)
        {
                return 0U;
        }

        return (rd_u32(&back[TIME_STORE_OFF_EPOCH]) == epoch) ? 1U : 0U;
}

/**
 * @brief  一页的扫描结果
 */
typedef struct
{
        uint8_t has_valid; /* 1 = 找到过合法记录                       */
        uint8_t used;      /* 非空槽数量（含判废的）                   */
        uint8_t next_slot; /* 追加点 = 最后一个非空槽 + 1              */
        uint8_t bad;       /* 判废条数（magic/CRC/尾部坏）             */
        uint8_t flags;     /* 最大 seq 那条记录的 flags                */
        uint32_t seq;      /* 本页最大 seq                             */
        uint32_t epoch;    /* 该 seq 对应的时间                        */
} TsPageScan_t;

/**
 * @brief  扫一页：找最大 seq 的合法记录，并算出追加点
 */
static void scan_page(uint8_t page, TsPageScan_t* out)
{
        /* 槽号 0..TIME_STORE_SLOTS-1 */
        uint8_t slot;
        /* 最后一个非空槽的下一位 = 追加点 */
        uint8_t last_used = 0U;

        out->has_valid = 0U;
        out->used      = 0U;
        out->bad       = 0U;
        out->flags     = 0U;
        out->seq       = 0U;
        out->epoch     = 0U;

        for (slot = 0U; slot < (uint8_t)TIME_STORE_SLOTS; slot++)
        {
                /* 当前槽读出来的 16 字节原始内容 */
                uint8_t rec[TIME_STORE_REC_SIZE];

                TimeStore_FlashRead(slot_addr(page, slot), rec, TIME_STORE_REC_SIZE);

                if (rec_is_erased(rec) != 0U)
                {
                        continue;
                }

                out->used++;
                last_used = (uint8_t)(slot + 1U);

                if (rec_is_valid(rec) != 0U)
                {
                        /* 本条记录的序号：与本页已见过的最大 seq比较 */
                        uint32_t seq = rd_u32(&rec[TIME_STORE_OFF_SEQ]);

                        if ((out->has_valid == 0U) || (seq > out->seq))
                        {
                                out->seq       = seq;
                                out->epoch     = rd_u32(&rec[TIME_STORE_OFF_EPOCH]);
                                out->flags     = rec[TIME_STORE_OFF_FLAGS];
                                out->has_valid = 1U;
                        }
                }
                else
                {
                        out->bad++;
                }
        }

        out->next_slot = last_used;
}

/**
 * @brief  把 RAM 里的活状态同步进快照
 */
static void info_sync(void)
{
        s_info.inited      = s_inited;
        s_info.valid       = s_valid;
        s_info.active_page = s_active_page;
        s_info.next_slot   = s_next_slot;
        s_info.seq         = s_seq;
        s_info.epoch       = s_epoch;
        s_info.flags       = s_flags;
}

/**
 * @brief  扫描两页，选出最新记录所在页，并算出下一条该写哪个槽
 * @retval 1 = 找到至少一条合法记录；0 = 空白 Flash
 */
uint8_t TimeStore_Init(void)
{
        /* 页 0 的扫描结果 */
        TsPageScan_t p0;
        /* 页 1 的扫描结果 */
        TsPageScan_t p1;
        /* 最终选定的继续追加页（0 或 1） */
        uint8_t active;
        /* 页 0 是否含合法记录 */
        uint8_t a_valid;
        /* 页 1 是否含合法记录 */
        uint8_t b_valid;

        memset(&s_info, 0, sizeof(s_info));

        scan_page(0U, &p0);
        scan_page(1U, &p1);

        a_valid = p0.has_valid;
        b_valid = p1.has_valid;

        s_info.bad_records = (uint32_t)p0.bad + (uint32_t)p1.bad;

        if ((a_valid == 0U) && (b_valid == 0U))
        {
                /* 空白 Flash / 从没写过，从页 0 开头开始 */
                s_valid       = 0U;
                s_epoch       = 0U;
                s_seq         = 0U;
                s_flags       = 0U;
                s_active_page = 0U;
                s_next_slot   = 0U;
        }
        else
        {
                /* 谁的 seq 大谁是最新，这里不能用 epoch 比大小，复位后从预设时间起步时时钟会往回走，epoch 大的反而是旧的 */
                if (a_valid == 0U)
                {
                        active = 1U;
                }
                else if (b_valid == 0U)
                {
                        active = 0U;
                }
                else if (p1.seq > p0.seq)
                {
                        active = 1U;
                }
                else
                {
                        active = 0U;
                }

                s_valid       = 1U;
                s_active_page = active;
                s_next_slot   = (active == 0U) ? p0.next_slot : p1.next_slot;
                s_seq         = (active == 0U) ? p0.seq : p1.seq;
                s_epoch       = (active == 0U) ? p0.epoch : p1.epoch;
                s_flags       = (active == 0U) ? p0.flags : p1.flags;
        }

        s_inited = 1U;
        info_sync();

        return s_valid;
}

/**
 * @brief  取最新记录里的时间
 * @param  epoch 输出：自 2000-01-01 的秒数（0 也是合法值）
 * @retval 1 = 取到值；0 = 还没有记录，或 epoch 传了 NULL
 */
uint8_t TimeStore_Load(uint32_t* epoch)
{
        if (s_inited == 0U)
        {
                TimeStore_Init();
        }

        if ((s_valid == 0U) || (epoch == NULL))
        {
                return 0U;
        }

        *epoch = s_epoch;

        return 1U;
}

/**
 * @brief  追加保存一条时间记录（等价于 flags = 0 的 TimeStore_SaveFlags）
 * @param  epoch 要保存的时间（自 2000-01-01 的秒数）
 * @retval 1 = 成功（包括 值与上次完全相同、无需写）；0 = 物理层写失败
 */
uint8_t TimeStore_Save(uint32_t epoch)
{
        return TimeStore_SaveFlags(epoch, 0U);
}

/**
 * @brief  追加保存一条记录，并给这条记录打上 flags（bit0 = 掉电即时保存）
 * @param  epoch 要保存的时间
 * @param  flags TIME_STORE_FLAG_xxx（0 = 普通周期快照）
 * @retval 1 = 成功；0 = 两页槽位都试完仍写不进去（write_errs 会累加）
 */
uint8_t TimeStore_SaveFlags(uint32_t epoch, uint8_t flags)
{
        /* 循环保护计数器：最多走页数 × 每页槽数次 */
        uint16_t guard;

        if (s_inited == 0U)
        {
                TimeStore_Init();
        }

        /* 值和 flags 都没变才算不用写，同一秒里已经有一条普通快照时，掉电（flags 不同）仍然要写进去，否则谁写的就丢了。 */
        if ((s_valid != 0U) && (s_epoch == epoch) && (s_flags == flags))
        {
                return 1U; /* 值没变：不浪费槽位 */
        }

        /* 一页 64 个槽，最多走两页（当前页写满，擦另一页，从它开头写） */
        for (guard = 0U; guard < (uint16_t)(TIME_STORE_PAGES * TIME_STORE_SLOTS); guard++)
        {
                if (s_next_slot >= (uint8_t)TIME_STORE_SLOTS)
                {
                        /* 另一页 */
                        uint8_t other = (uint8_t)(1U - s_active_page);

                        if (TimeStore_FlashErasePage(page_addr(other)) == 0U)
                        {
                                s_info.write_errs++;
                                return 0U;
                        }

                        s_info.erases++;
                        s_active_page = other;
                        s_next_slot   = 0U;
                }

                if (rec_program(s_active_page, s_next_slot, s_seq + 1U, epoch, flags) != 0U)
                {
                        s_seq++;
                        s_next_slot++;
                        s_epoch = epoch;
                        s_flags = flags;
                        s_valid = 1U;
                        s_info.saves++;
                        info_sync();
                        return 1U;
                }

                /* 这个槽写不了，历史上写坏过或不是空白，跳过它往后一格 */
                s_info.write_errs++;
                s_next_slot++;
        }

        return 0U;
}

/**
 * @brief  节流入口，距上次保存满 TIME_STORE_INTERVAL_S 秒（或 force=1）才真写
 * @param  epoch_now 当前时间（自 2000-01-01 的秒数）
 * @param  force     1 = 立刻落盘（对时成功 / 板上设完时间 / 时钟往回跳）
 */
void TimeStore_Tick(uint32_t epoch_now, uint8_t force)
{
        if (s_inited == 0U)
        {
                TimeStore_Init();
        }

        if (force == 0U)
        {
                if (s_valid != 0U)
                {
                        if ((epoch_now >= s_epoch) && ((epoch_now - s_epoch) < TIME_STORE_INTERVAL_S))
                        {
                                return; /* 还没到间隔 */
                        }
                }
        }

        TimeStore_Save(epoch_now);
}

/**
 * @brief  取一份状态快照
 * @param  out 输出结构体（传 NULL 时直接返回）
 */
void TimeStore_GetInfo(TimeStoreInfo_t* out)
{
        if (out == NULL)
        {
                return;
        }

        info_sync();
        *out = s_info;
}

/**
 * @brief  上电时间起点，掉电复位用 Flash 里的时间，其它复位用预设时间
 */
void TimeStore_time_boot(void)
{
        BtApp_BootTime((uint8_t)(((s_boot_flags & APP_RESET_FLAG_POR) != 0U) ? 1U : 0U));
}

/**
 * @brief  使能 PVD（2.9 V 阈值）和 PVD 中断，电压跌落时保存时间
 */
void TimeStore_brownout_init(void)
{
        PWR_PVDTypeDef cfg;

        __HAL_RCC_PWR_CLK_ENABLE();

        cfg.PVDLevel = PWR_PVDLEVEL_7;
        cfg.Mode     = PWR_PVD_MODE_IT_RISING;
        HAL_PWR_ConfigPVD(&cfg);
        HAL_PWR_EnablePVD();

        __HAL_PWR_PVD_EXTI_CLEAR_FLAG();

        HAL_NVIC_SetPriority(PVD_IRQn, 10U, 0U);
        HAL_NVIC_EnableIRQ(PVD_IRQn);
}

/**
 * @brief  PVD 中断服务程序，清标志后立刻保存时间
 */
void TimeStore_BrownOut_isr(void)
{
        /* 确认是否是PVD触发的中断，防止误入 */
        if (__HAL_PWR_PVD_EXTI_GET_FLAG() == 0U)
        {
                return;
        }

        /* 处理前先清除标志，防止重复进入 */
        __HAL_PWR_PVD_EXTI_CLEAR_FLAG();

        /* 二次确认电压是否仍然低，防抖动 */
        if (__HAL_PWR_GET_FLAG(PWR_FLAG_PVDO) == 0U)
        {
                return;
        }

        BtApp_OnBrownout();
}


void TimeStore_SnapResetFlags(void)
{
        uint32_t flags = 0U;

        if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST)  != RESET) flags |= 0x01U;
        if (__HAL_RCC_GET_FLAG(RCC_FLAG_WWDGRST)  != RESET) flags |= 0x02U;
        if (__HAL_RCC_GET_FLAG(RCC_FLAG_SFTRST)   != RESET) flags |= 0x04U;
        if (__HAL_RCC_GET_FLAG(RCC_FLAG_PORRST)   != RESET) flags |= 0x08U;
        if (__HAL_RCC_GET_FLAG(RCC_FLAG_LPWRRST)  != RESET) flags |= 0x10U;

        s_boot_flags = (uint8_t)flags;
        g_stats.reset_flags = flags;
        __HAL_RCC_CLEAR_RESET_FLAGS();
}