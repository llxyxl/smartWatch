#include "bt_proto.h"

#include "usart.h"

#define BT_ST_WAIT_STX 0U  /* 等待帧头 */
#define BT_ST_WAIT_LEN 1U  /* 等待帧长度 */
#define BT_ST_WAIT_BODY 2U /* 等待帧体 */
#define BT_ST_WAIT_ETX 3U  /* 等待帧尾 */

static uint8_t s_frame[BT_PROTO_FRAME_MAX];         /* 一帧的内容 */
static uint16_t s_idx             = 0U;             /* 已收字节数 */
static uint8_t s_need             = 0U;             /* WAIT_BODY 阶段还差多少字节 */
static uint8_t s_state            = BT_ST_WAIT_STX; /* 当前正在等待哪个部分 */
static BtProtoHandler_t s_handler = NULL;           /* 解析出完整一帧的函数的函数指针 */
static BtProtoStats_t s_stats;                      /* 协议层各项数据统计结构体实例 */

/**
 * @brief  一帧已经收齐到 ETX，做校验并交给上层
 */
static void proto_dispatch(void)
{
        uint8_t len_body = s_frame[1]; /* 帧长度 */
        uint8_t chk      = 0U;         /* 校验结果 */

        /* 校验和：STX 到 DATA 最后一字节（下标 0 .. LEN） */
        for (uint8_t i = 0U; i <= len_body; i++)
        {
                chk ^= s_frame[i];
        }

        /* 校验结果不对 */
        if (chk != s_frame[len_body + 1U])
        {
                /* 丢帧数+1 */
                s_stats.rx_errors++;
                return;
        }

        /* 校验完成并交给回调的帧数+1 */
        s_stats.rx_frames++;

        if (s_handler != NULL)
        {
                /* DATA 长度 = LEN - CMD - CHECKSUM */
                s_handler(s_frame[2], &s_frame[3], (uint8_t)(len_body - 2U));
        }
}

/**
 * @brief  处理一个字节
 */
static void proto_byte(uint8_t b)
{
        switch (s_state)
        {
                case BT_ST_WAIT_LEN:
                        s_frame[1] = b;
                        /* LEN = CMD + DATA + CHECKSUM */
                        if ((b < 2U) || (((uint16_t)b + 5U) > BT_PROTO_FRAME_MAX))
                        {
                                /* LEN 不合法，这一帧已经不可能对，立即重新同步 */
                                s_stats.rx_errors++;
                                s_stats.rx_resync++;
                                s_state = BT_ST_WAIT_STX;
                                s_idx   = 0U;
                                break;
                        }
                        s_need  = b;
                        s_idx   = 2U;
                        s_state = BT_ST_WAIT_BODY;
                        break;

                case BT_ST_WAIT_BODY:
                        s_frame[s_idx] = b;
                        s_idx++;
                        s_need--;
                        if (s_need == 0U)
                        {
                                s_state = BT_ST_WAIT_ETX;
                        }
                        break;

                case BT_ST_WAIT_ETX:
                        if (b == FRAME_ETX)
                        {
                                proto_dispatch();
                        }
                        else
                        {
                                s_stats.rx_errors++;
                                s_stats.rx_resync++;
                        }
                        s_state = BT_ST_WAIT_STX;
                        s_idx   = 0U;
                        break;

                case BT_ST_WAIT_STX:
                default:
                        if (b == FRAME_STX)
                        {
                                s_frame[0] = b;
                                s_idx      = 1U;
                                s_state    = BT_ST_WAIT_LEN;
                        }
                        else
                        {
                                /* 帧间噪声，只计数，不算错误 */
                                s_stats.rx_noise++;
                        }
                        break;
        }
}

/**
 * @brief  初始化协议层，绑定命令回调，复位状态机，清零统计
 * @param  handler 解析出一帧完整报文的回调
 */
void bt_proto_init(BtProtoHandler_t handler)
{
        s_handler = handler;
        bt_proto_reset();
        bt_proto_stats_reset();
}

/**
 * @brief  从 2 字节按大端读出 int16
 * @param  p 源缓冲（至少 2 字节）
 * @retval 还原后的有符号值
 */
int16_t bt_proto_get_i16be(const uint8_t* p)
{
        return (int16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

/**
 * @brief  从 4 字节按小端读出 uint32
 */
uint32_t bt_proto_get_u32le(const uint8_t* p)
{
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/**
 * @brief  清零全部统计计数
 */
void bt_proto_stats_reset(void)
{
        s_stats.rx_frames   = 0U;
        s_stats.rx_errors   = 0U;
        s_stats.rx_noise    = 0U;
        s_stats.rx_timeouts = 0U;
        s_stats.rx_resync   = 0U;
        s_stats.tx_frames   = 0U;
        s_stats.tx_drop     = 0U;
}

/**
 * @brief  复位解析状态机到等待帧头
 */
void bt_proto_reset(void)
{
        s_state = BT_ST_WAIT_STX;
        s_idx   = 0U;
        s_need  = 0U;
}

/**
 * @brief  查询解析器是否处于空闲态（正在等帧头）
 * @retval 1 = 空闲，0 = 还在收一帧
 */
uint8_t bt_proto_is_idle(void)
{
        return (s_state == BT_ST_WAIT_STX) ? 1U : 0U;
}

/**
 * @brief  把一段字节流按字节喂给状态机（粘包/分包由状态机内部处理）
 * @param  buf 收到的原始字节，len 为 0 或 buf 为 NULL 时直接返回
 * @param  len 字节数
 */
void bt_proto_feed(const uint8_t* buf, uint16_t len)
{
        /* 遍历本批字节用的下标 */
        uint16_t i;

        if (buf == NULL)
        {
                return;
        }

        for (i = 0U; i < len; i++)
        {
                proto_byte(buf[i]);
        }
}

/**
 * @brief  把 (cmd, data, len) 组装成帧
 * @param  cmd      命令号
 * @param  data     DATA 段（len = 0 时可为 NULL）
 * @param  len      DATA 段字节数，最大 BT_PROTO_DATA_MAX(55)
 * @param  out      输出缓冲
 * @param  out_size 输出缓冲的实际大小
 * @retval 组好的帧总长度（len + 7），0 = 参数非法或 out 放不下
 */
uint16_t bt_proto_encode(uint8_t cmd, const uint8_t* data, uint8_t len,
                         uint8_t* out, uint16_t out_size)
{
        /* 组好的帧总字节数：帧头2 + LEN1 + CMD1 + DATA + CHK1 + ETX1 + CRLF2 */
        uint16_t total;
        /* 逐字节异或校验和（范围：STX .. DATA 最后一字节） */
        uint8_t chk;
        /* DATA 段拷贝用的下标 */
        uint8_t i;

        if ((out == NULL) || (len > BT_PROTO_DATA_MAX))
        {
                return 0U;
        }
        if ((len > 0U) && (data == NULL))
        {
                return 0U;
        }

        total = (uint16_t)len + 7U; /* 帧头2 + CMD1 + DATA + CHK1 + ETX1 + CRLF2 */
        if (total > out_size)
        {
                return 0U;
        }

        out[0] = FRAME_STX;
        out[1] = (uint8_t)(len + 2U); /* LEN = CMD + DATA + CHECKSUM */
        out[2] = cmd;

        chk = (uint8_t)(FRAME_STX ^ out[1] ^ cmd);
        for (i = 0U; i < len; i++)
        {
                out[3U + i] = data[i];
                chk ^= data[i];
        }

        out[3U + len] = chk;
        out[4U + len] = FRAME_ETX;
        out[5U + len] = (uint8_t)'\r';
        out[6U + len] = (uint8_t)'\n';

        return total;
}

/**
 * @brief  组帧后投递到 UART 发送队列
 * @param  cmd  命令号
 * @param  data DATA 段（len = 0 时可为 NULL）
 * @param  len  DATA 段长度
 * @retval 1 = 已入队，0 = 组帧失败或队列满（两种都计入 tx_drop）
 */
uint8_t bt_proto_send(uint8_t cmd, const uint8_t* data, uint8_t len)
{
        /* 本地组帧缓冲，只在本次调用内有效，入队时会被拷贝 */
        uint8_t frame[BT_PROTO_FRAME_MAX];
        /* 组帧结果长度，0 表示参数非法/缓冲不够 */
        uint16_t total;

        total = bt_proto_encode(cmd, data, len, frame, (uint16_t)sizeof(frame));
        if (total == 0U)
        {
                s_stats.tx_drop++;
                return 0U;
        }

        if (bsp_uart_tx_submit(frame, total) == 0U)
        {
                s_stats.tx_drop++;
                return 0U;
        }

        s_stats.tx_frames++;
        return 1U;
}

/**
 * @brief  记录一次“帧没收完就长时间没有新字节”，并复位状态机
 */
void bt_proto_note_timeout(void)
{
        s_stats.rx_timeouts++;
        s_stats.rx_errors++;
        s_stats.rx_resync++;
        bt_proto_reset();
}

/**
 * @brief  取统计结构体指针
 * @retval 指向内部统计结构体
 */
const BtProtoStats_t* bt_proto_stats(void)
{
        return &s_stats;
}

/**
 * @brief  把 int16 按大端写入 2 字节
 * @param  p 目标缓冲（至少 2 字节）
 * @param  v 待写入的值
 */
void bt_proto_put_i16be(uint8_t* p, int16_t v)
{
        /* 先转成无符号再取字节，避免带符号右移的实现相关行为 */
        uint16_t u = (uint16_t)v;

        p[0] = (uint8_t)(u >> 8);
        p[1] = (uint8_t)(u & 0xFFU);
}

/**
 * @brief  把 uint32 按小端写入 4 字节
 */
void bt_proto_put_u32le(uint8_t* p, uint32_t v)
{
        p[0] = (uint8_t)(v & 0xFFU);
        p[1] = (uint8_t)((v >> 8) & 0xFFU);
        p[2] = (uint8_t)((v >> 16) & 0xFFU);
        p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

/**
 * @brief  浮点限幅到 int16 范围后取整（防浮点噪声回绕成反号）
 * @param  v 原始浮点值
 * @retval [ -32768, 32767 ] 内的整数
 */
int16_t bt_proto_clamp_i16(float v)
{
        if (v > 32767.0f)
        {
                v = 32767.0f;
        }
        else if (v < -32768.0f)
        {
                v = -32768.0f;
        }

        return (int16_t)v;
}
