#ifndef BT_PROTO_H
#define BT_PROTO_H

#include <stdint.h>

#include "bluetooth.h"

/* 单帧最大长度 */
#define BT_PROTO_FRAME_MAX 64U

/* DATA 段最大字节数：64 - STX - LEN - CMD - CHECK - ETX - CR - LF */
#define BT_PROTO_DATA_MAX 55U

/**
 * @brief 协议层统计
 */
typedef struct
{
        uint32_t rx_frames;   /* 校验通过并已交给回调的帧数            */
        uint32_t rx_errors;   /* 校验和/ETX/LEN 非法导致的丢帧数   */
        uint32_t rx_noise;    /* 等待 STX 期间丢弃的非帧头字节数       */
        uint32_t rx_timeouts; /* 帧未收完就长时间无新字节，强制复位次数 */
        uint32_t rx_resync;   /* 出错后重新同步的次数                  */
        uint32_t tx_frames;   /* 成功投递到发送队列的帧数              */
        uint32_t tx_drop;     /* 投递失败（队列满/长度非法）的帧数     */
} BtProtoStats_t;

/**
 * @brief 命令回调，解析出一帧完整、校验正确的报文后调用
 * @param cmd  命令号
 * @param data DATA 段首地址（可能为 NULL，长度 0 时）
 * @param len  DATA 段字节数
 */
typedef void (*BtProtoHandler_t)(uint8_t cmd, const uint8_t* data, uint8_t len);

void bt_proto_reset(void);

void bt_proto_feed(const uint8_t* buf, uint16_t len);

void bt_proto_note_timeout(void);

const BtProtoStats_t* bt_proto_stats(void);

void bt_proto_init(BtProtoHandler_t handler);

void bt_proto_put_i16be(uint8_t* p, int16_t v);

int16_t bt_proto_clamp_i16(float v);

uint8_t bt_proto_is_idle(void);

uint8_t bt_proto_send(uint8_t cmd, const uint8_t* data, uint8_t len);

void bt_proto_put_u32le(uint8_t* p, uint32_t v);

void bt_proto_stats_reset(void);

uint32_t bt_proto_get_u32le(const uint8_t* p);

int16_t bt_proto_get_i16be(const uint8_t* p);

#endif
