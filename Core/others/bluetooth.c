#include "bluetooth.h"

#include "bt_app.h"
#include "bt_proto.h"
#include "usart.h"

/* 一次从 stream buffer 取出并喂给解析器的字节数 */
#define BT_RX_CHUNK 128U
/* 读取等待时间：兼作"帧间超时"的判定粒度 */
#define BT_RX_WAIT_MS 20U


/**
 * @brief  链路初始化
 */
void Bluetooth_Init(void)
{
        BtApp_Init();                 /* 业务状态复位 */
        bt_proto_init(BtApp_OnFrame); /* 注册命令回调以及复位解析状态机  */
        bsp_uart_init();              /* 建 stream buffer以及启动接收    */
}


/**
 * @brief  接收与错误善后（taskBtRx 每轮调用一次）
 */
void Bluetooth_ProcessReceived(void)
{
        /* 本批字节的临时缓冲 */
        static uint8_t chunk[BT_RX_CHUNK];
        /* 实际读到的字节数 */
        size_t n;

        if (bsp_uart_take_rearm_req() != 0U)
        {
                bsp_uart_rearm();
        }

        if (bsp_uart_take_rx_lost() != 0U)
        {
                bt_proto_reset(); /* 丢过字节，之前半帧的数据不可信 */
        }

        n = bsp_uart_read(chunk, (size_t)BT_RX_CHUNK, BT_RX_WAIT_MS);

        if (n > 0U)
        {
                BtApp_OnRxText(chunk, (uint16_t)n);
                bt_proto_feed(chunk, (uint16_t)n);
        }
        else if (bt_proto_is_idle() == 0U)
        {
                /* 20 ms 没有新字节却停在一帧中间说明这一帧已经不完整了 */
                bt_proto_note_timeout();
        }
}