#ifndef TIME_STORE_H
#define TIME_STORE_H

#include <stdint.h>
#include "bt_app.h"
#include "fault.h"

#define TIME_STORE_BASE_ADDR 0x0800F800UL /* 64 KB Flash 的最后两页，页 62 (0x0800F800) 与页 63 (0x0800FC00) */
#define TIME_STORE_PAGE_SIZE 1024U        /* 一页 1 KB                                        */
#define TIME_STORE_PAGES 2U               /* 乒乓页数：base 与 base+1KB 两页轮流追加/擦除     */

/* 定时落盘间隔（秒） */
#define TIME_STORE_INTERVAL_S 300U

#define TIME_STORE_MAGIC 0x5A17U /* 空白 Flash 是 0xFFFF，用来区分有记录    */
#define TIME_STORE_TAIL 0x3C5AU  /* 尾部标记，最后写，表示这条写完整了     */
#define TIME_STORE_VERSION 1U
#define TIME_STORE_REC_SIZE 16U /* 单条记录 16 字节 = 8 个半字 */

/* 一页放多少条：1024 / 16 = 64 */
#define TIME_STORE_SLOTS (TIME_STORE_PAGE_SIZE / TIME_STORE_REC_SIZE)

/* 记录内字段偏移 */
#define TIME_STORE_OFF_MAGIC 0U /* magic：0x5A17，空白 Flash 是 0xFFFF 用于区分有记录 */
#define TIME_STORE_OFF_VER 2U   /* version：记录格式版本     */
#define TIME_STORE_OFF_FLAGS 3U /* flags：谁写的 */
#define TIME_STORE_OFF_SEQ 4U   /* seq：递增序号   */
#define TIME_STORE_OFF_EPOCH 8U /* epoch：自 2000-01-01 00:00:00 的秒数（4 字节）        */
#define TIME_STORE_OFF_CRC 12U  /* crc16：magic..epoch（12 字节）的校验（2 字节）       */
#define TIME_STORE_OFF_TAIL 14U /* tail：尾部标记 0x3C5A，最后写，用于判断记录是否有效      */

#define TIME_STORE_CRC_LEN 12U  /* CRC 覆盖范围：magic..epoch 共 12 字节 */
#define TIME_STORE_HEAD_LEN 14U /* 尾部标记之前有 14 字节*/

#define TIME_STORE_FLAG_BROWNOUT 0x01U

/* 上电复位标志位 */
#define APP_RESET_FLAG_POR 0x08U

/* 状态快照 */
typedef struct
{
        uint8_t inited;       /* 1 = 已经扫描过存储区                     */
        uint8_t valid;        /* 1 = 找到过合法记录                       */
        uint8_t active_page;  /* 当前正在追加的页 0或1                     */
        uint8_t next_slot;    /* 下一条要写的槽号，满页时 = TIME_STORE_SLOTS */
        uint8_t flags;        /* 最新记录的 flags                          */
        uint32_t seq;         /* 最新记录的序号                           */
        uint32_t epoch;       /* 最新记录里的 epoch                     */
        uint32_t saves;       /* 本模块累计写入的记录条数                 */
        uint32_t erases;      /* 累计擦页次数                             */
        uint32_t bad_records; /* 扫描时判废的记录条数                      */
        uint32_t write_errs;  /* 物理层返回失败次数                       */
} TimeStoreInfo_t;

uint8_t TimeStore_FlashRead(uint32_t addr, void* dst, uint16_t len);
uint8_t TimeStore_FlashWrite(uint32_t addr, const void* src, uint16_t len);
uint8_t TimeStore_FlashErasePage(uint32_t page_addr);

/**
 * @brief  扫描两页，最新记录/下一页写哪儿
 * @retval 1 = 找到至少一条合法记录
 */
uint8_t TimeStore_Init(void);

/**
 * @brief  取最新记录里的时间
 * @param  epoch 输出，自 2000-01-01 00:00:00 的秒数
 * @retval 1 = 有效，0 = 存储区里还没有记录
 */
uint8_t TimeStore_Load(uint32_t* epoch);

/**
 * @brief  追加保存一条记录（页满会自动擦另一页并切换过去）
 * @param  epoch 要保存的时间
 * @retval 1 = 成功，0 = 物理层写失败
 */
uint8_t TimeStore_Save(uint32_t epoch);

/**
 * @brief  同 TimeStore_Save()，但给这一条记录打上 flags
 * @param  epoch 要保存的时间
 * @param  flags TIME_STORE_FLAG_xxx（0 = 普通）
 * @retval 1 = 成功，0 = 物理层写失败
 */
uint8_t TimeStore_SaveFlags(uint32_t epoch, uint8_t flags);

/**
 * @brief  保存时间
 * @param  epoch_now 当前时间
 * @param  force     1 = 立刻保存
 */
void TimeStore_Tick(uint32_t epoch_now, uint8_t force);

/**
 * @brief  取状态快照
 */
void TimeStore_GetInfo(TimeStoreInfo_t* out);

void TimeStore_BrownOut_isr(void);

void TimeStore_brownout_init(void);

void TimeStore_SnapResetFlags(void);

void TimeStore_time_boot(void);

#endif
