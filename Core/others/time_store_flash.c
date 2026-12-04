#include <string.h>

#include "main.h"
#include "time_store.h"

/**
 * @brief 地址（含长度）是否完整落在存储区内
 * @param  addr 起始地址
 * @param  len  字节数（含起始地址本身）
 * @retval 1 = 完全落在存储区内，0 = 越界
 */
static uint8_t addr_in_store(uint32_t addr, uint32_t len)
{
        /* 存储区起始地址（链接脚本里预留的空间起点） */
        uint32_t lo = TIME_STORE_BASE_ADDR;
        /* 存储区结束地址（不含）= 起始 + 页数 * 页大小 */
        uint32_t hi = TIME_STORE_BASE_ADDR + ((uint32_t)TIME_STORE_PAGES * TIME_STORE_PAGE_SIZE);

        if (addr < lo)
        {
                return 0U;
        }
        if ((addr + len) > hi)
        {
                return 0U;
        }

        return 1U;
}

/**
 * @brief  从内部 Flash 读一段字节
 * @param  addr 源地址：存储区内的绝对地址
 * @param  dst  目的缓冲（不可为 NULL）
 * @param  len  字节数
 * @retval 1 = 成功；0 = 参数为 NULL 或地址越界（此时不读任何数据）
 */
uint8_t TimeStore_FlashRead(uint32_t addr, void* dst, uint16_t len)
{
        if ((dst == NULL) || (addr_in_store(addr, (uint32_t)len) == 0U))
        {
                return 0U;
        }

        memcpy(dst, (const void*)addr, (size_t)len);

        return 1U;
}

/**
 * @brief  把一段字节写进内部 Flash（调用前该区域必须是已擦除态）
 * @param  addr 目标地址：必须偶数对齐且落在存储区内
 * @param  src  源数据（不可为 NULL）
 * @param  len  字节数，必须为偶数（F103 只能按 16 位编程）
 * @retval 1 = 全部半字编程成功；0 = 参数非法/越界/加锁失败/中途失败
 */
uint8_t TimeStore_FlashWrite(uint32_t addr, const void* src, uint16_t len)
{
        /* 按字节访问的源指针，方便把两个字节拼成一个半字 */
        const uint8_t* p = (const uint8_t*)src;
        /* 半字编程的字节偏移，每次前进 2 */
        uint16_t i;
        /* HAL 返回状态，任何一次失败都让本函数整体返回 0 */
        HAL_StatusTypeDef st = HAL_OK;

        if ((p == NULL) || ((len & 1U) != 0U) || ((addr & 1U) != 0U))
        {
                return 0U;
        }
        if (addr_in_store(addr, (uint32_t)len) == 0U)
        {
                return 0U;
        }

        if (HAL_FLASH_Unlock() != HAL_OK)
        {
                return 0U;
        }

        for (i = 0U; i < len; i = (uint16_t)(i + 2U))
        {
                /* 拼成小端半字：低字节放在低 8 位 */
                uint16_t hw = (uint16_t)p[i] | (uint16_t)((uint16_t)p[i + 1U] << 8);

                st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, addr + (uint32_t)i, (uint64_t)hw);
                if (st != HAL_OK)
                {
                        break;
                }
        }

        HAL_FLASH_Lock();

        return (st == HAL_OK) ? 1U : 0U;
}

/**
 * @brief  擦除存储区内的一个 1 KB 页
 * @param  page_addr 页起始地址（必须页边界对齐且在存储区内）
 * @retval 1 = 擦除成功；0 = 地址非法 / 加锁失败 / 擦除出错
 */
uint8_t TimeStore_FlashErasePage(uint32_t page_addr)
{
        /* HAL 擦除参数结构体：擦除类型 / 区域 / 起始页 / 页数 */
        FLASH_EraseInitTypeDef erase;
        /* 出错页地址；0xFFFFFFFF 表示“没有出错页” */
        uint32_t page_err = 0U;
        /* HAL 返回状态 */
        HAL_StatusTypeDef st;

        if (addr_in_store(page_addr, (uint32_t)TIME_STORE_PAGE_SIZE) == 0U)
        {
                return 0U;
        }

        erase.TypeErase   = FLASH_TYPEERASE_PAGES;
        erase.Banks       = FLASH_BANK_1;
        erase.PageAddress = page_addr;
        erase.NbPages     = 1U;

        if (HAL_FLASH_Unlock() != HAL_OK)
        {
                return 0U;
        }

        st = HAL_FLASHEx_Erase(&erase, &page_err);

        HAL_FLASH_Lock();

        return ((st == HAL_OK) && (page_err == 0xFFFFFFFFU)) ? 1U : 0U;
}
