#include "bt_app.h"

extern osMessageQueueId_t queueSensorDataHandle; /* 传感器数据队列：taskSensor 到 taskBtTx 上传用       */

/* 最后收到的传感器值（用于上传组帧；只被 taskBtTx 使用） */
static MPU6050_Data s_last_sensor;       /* 最近一次本地采样的传感器值             */
static uint8_t s_last_sensor_valid = 0U; /* 1 = 至少收到过一帧，可以组帧上传       */

static uint8_t s_upload_div  = 0U;          /* 上传节拍计数，0..BT_APP_UPLOAD_DIV */

static volatile uint8_t s_text_mode  = BT_APP_MODE_FRAME; /* 发送格式：BT_APP_MODE_FRAME(默认)/TEXT */
static uint8_t s_text_suppress  = 0U;                     /* 1 = 正处在一帧二进制里，CR/LF 前不当文本看 */
static uint8_t s_text_len       = 0U;                     /* s_text_line 里已拼好的字节数            */
static char s_text_line[BT_APP_TEXT_LINE_MAX];            /* 收命令时的"行拼装"缓冲                  */

/* 链路活性 */
static volatile uint32_t s_last_rx_ms = 0U;

/* 主机下发的远端姿态数据 */
static MPU6050_Data s_remote;                /* 0x03 命令解析出来的姿态/加速度值       */
static volatile uint8_t s_remote_valid = 0U; /* 1 = 收到过且 s_remote 有效             */

/* 上传开关 */
static volatile uint8_t s_upload = 1U; /* 默认开 */

static BtAppStats_t s_stats; /* 业务层统计（BT STAT 页 / DEBUG 页显示） */

/**TODO 处理文本指令
 * @brief  处理一行文本命令
 * @note   命令表：
 *           STOP                停止发送（等价 SEND OFF）
 *           SEND   ON|OFF|NOW   总上传开关/立刻补发一行
 *           TEMP   ON|OFF       文本行里要不要带温度
 *           STEPS  ON|OFF|CLR   文本行里要不要带步数 / 把步数清零
 *           CLEAR  STEPS        同上
 *           MODE   HEX|TEXT     16 进制帧|人可读文本
 *           STATUS              回一行当前状态
 *           HELP                回命令表
 *         都不是就回 "ERR UNKNOWN"，只影响文本通道计数，帧协议不受影响。
 */
static void text_dispatch(char* line)
{

}

/**
 * @brief  MPU6050 数据 -> 20 字节数据段（大端 int16）
 * @note   量纲：加速度 mg(1g=1000) / 角速度 0.1dps / 姿态角 0.01度 / 温度 0.01度
 */
static void pack_sensor(const MPU6050_Data* d, uint8_t* p)
{
        bt_proto_put_i16be(&p[0], bt_proto_clamp_i16(d->accel_x * 1000.0f));
        bt_proto_put_i16be(&p[2], bt_proto_clamp_i16(d->accel_y * 1000.0f));
        bt_proto_put_i16be(&p[4], bt_proto_clamp_i16(d->accel_z * 1000.0f));
        bt_proto_put_i16be(&p[6], bt_proto_clamp_i16(d->gyro_x * 10.0f));
        bt_proto_put_i16be(&p[8], bt_proto_clamp_i16(d->gyro_y * 10.0f));
        bt_proto_put_i16be(&p[10], bt_proto_clamp_i16(d->gyro_z * 10.0f));
        bt_proto_put_i16be(&p[12], bt_proto_clamp_i16(d->roll * 100.0f));
        bt_proto_put_i16be(&p[14], bt_proto_clamp_i16(d->pitch * 100.0f));
        bt_proto_put_i16be(&p[16], bt_proto_clamp_i16(d->yaw * 100.0f));
        bt_proto_put_i16be(&p[18], bt_proto_clamp_i16(d->temp * 100.0f));
}

/**
 * @brief  文本模式的周期节拍（taskBtTx 每 100 ms 调一次）
 * @note   周期由 BT_APP_TEXT_PERIOD_MS 决定（4.5 s)
 */
static void text_periodic(void)
{
        // TODO
}

/* 业务层初始化 */
void BtApp_Init(void)
{
        s_upload            = 1U;
        s_remote_valid      = 0U;
        s_last_rx_ms        = HAL_GetTick();
        s_text_len       = 0U;
        s_text_suppress  = 0U;
        memset(&s_remote, 0, sizeof(s_remote));
        memset(&s_stats, 0, sizeof(s_stats));
}

// TODO 根据命令执行对应行为
void BtApp_OnFrame(uint8_t cmd, const uint8_t* data, uint8_t len)
{

}

/* TODO 处理从主机收到的可读文本命令*/
void BtApp_OnRxText(const uint8_t* buf, uint16_t len)
{
        uint16_t i;

        if (buf == NULL)
        {
                return;
        }

        if ((len != 0U) && (bt_proto_is_idle() == 0U))
        {
                s_text_suppress = 1U;
                s_text_len      = 0U;
        }

        /* 处理内容 */
        for (i = 0U; i < len; i++)
        {
                uint8_t b = buf[i];

                if (b == 0xAAU) /* 二进制帧头，CR/LF 前都不当文本 */
                {
                        s_text_suppress = 1U;
                        s_text_len      = 0U;
                        continue;
                }

                /* 处在二进制帧内时跳过数据 */
                if (s_text_suppress != 0U)
                {
                        if ((b == 0x0DU) || (b == 0x0AU))
                        {
                                s_text_suppress = 0U; /* 帧尾 CR/LF，文本恢复 */
                        }
                        continue;
                }

                if ((b == 0x0DU) || (b == 0x0AU)) /* 行结束，交给命令处理 */
                {
                        if (s_text_len != 0U)
                        {
                                s_text_line[s_text_len] = '\0';
                                s_text_len              = 0U;
                                text_dispatch(s_text_line);
                        }
                        continue;
                }

                if ((b >= 0x20U) && (b <= 0x7EU)) /* 可见 ASCII，放进这一行 */
                {
                        if (s_text_len < (uint8_t)(BT_APP_TEXT_LINE_MAX - 1U))
                        {
                                s_text_line[s_text_len] = (char)b;
                                s_text_len++;
                        }
                        else
                        {
                                s_text_len = 0U; /* 太长，整行丢掉 */
                        }
                }
                else
                {
                        s_text_len = 0U; /* 非可打印，整行作废 */
                }
        }
}

/* 上报 20 字节传感器数据帧，上传已关闭时不发 */
void BtApp_SendSensorFrame(const MPU6050_Data* d)
{
        uint8_t payload[20];

        if (d == NULL)
        {
                return;
        }
        if (s_upload == 0U)
        {
                return; /* 上位机要求停止上传时不发 */
        }

        pack_sensor(d, payload);
        if (bt_proto_send(CMD_SENSOR_DATA, payload, 20U) != 0U)
        {
                s_stats.sensor_sent++;
        }
}

/* 上报步数帧 */
void BtApp_SendStepFrame(uint32_t steps)
{
        uint8_t sbuf[4];

        BtApp_SetSteps(steps);

        bt_proto_put_u32le(sbuf, steps);
        if (bt_proto_send(CMD_STEP_DATA, sbuf, 4U) != 0U)
        {
                s_stats.step_sent++;
        }
}

/* TODO 直接设置步数 */
void BtApp_SetSteps(uint32_t steps)
{

}

/* 上报 4 字节状态帧：固件版本 / 芯片 ID / 上传开关 / MPU 是否就绪 */
void BtApp_SendStatus(void)
{
        uint8_t st[4];

        st[0] = BT_APP_FW_VERSION;                          /* 固件版本     */
        st[1] = mpu6050_diag.who_am_i;                      /* 芯片 ID      */
        st[2] = (s_upload != 0U) ? 1U : 0U;                 /* 上传开关     */
        st[3] = (mpu6050_diag.init_result == 0U) ? 1U : 0U; /* MPU 是否在线 */

        bt_proto_send(CMD_DEV_STATUS, st, 4U);
}

uint8_t BtApp_GetTime(BtTime_t* t)
{
        // TODO
        return 0;
}

/**
 * @brief 取主机下发的远程传感器数据
 * @retval 1 = 数据有效，0 = 尚未收到
 */
uint8_t BtApp_GetRemoteData(MPU6050_Data* out)
{
        uint8_t valid;

        if (out == NULL)
        {
                return 0U;
        }

        taskENTER_CRITICAL();
        *out  = s_remote;
        valid = s_remote_valid;
        taskEXIT_CRITICAL();

        return valid;
}

/* 取当前步数 */
uint32_t BtApp_GetSteps(void)
{
        // TODO
        return 0;
}

// TODO 是否设置闹钟，0代表未设置
uint8_t BtApp_GetAlarm(uint8_t* hour, uint8_t* min)
{
        return 0;
}

/* TODO 设置上传开关（非 0 = 打开） */
void BtApp_SetUpload(uint8_t enable)
{

}

/* 取上传开关状态：1 = 上传中，0 = 已关闭 */
uint8_t BtApp_GetUpload(void)
{
        uint8_t v;

        taskENTER_CRITICAL();
        v = s_upload;
        taskEXIT_CRITICAL();

        return v;
}

/* 判断链路是否在线：距上次收到帧超过 BT_APP_LINK_TIMEOUT_MS(2 s) 即离线 */
uint8_t BtApp_LinkOk(uint32_t now_ms)
{
        uint32_t last;

        taskENTER_CRITICAL();
        last = s_last_rx_ms;
        taskEXIT_CRITICAL();

        return ((now_ms - last) < BT_APP_LINK_TIMEOUT_MS) ? 1U : 0U;
}

void BtApp_OnUploadTick(void)
{
        uint8_t payload[20];
        uint32_t steps;

        /* 传感器帧：只有上传开关打开时才发 */
        if (s_upload != 0U)
        {
                /* 拿最新值，拿不到就沿用上一次 */
                if (xQueuePeek(queueSensorDataHandle, &s_last_sensor, 0) == pdTRUE)
                {
                        s_last_sensor_valid = 1U;
                }

                /* 文本模式不发帧 */
                if ((s_text_mode == BT_APP_MODE_FRAME) && (s_last_sensor_valid != 0U))
                {
                        pack_sensor(&s_last_sensor, payload);
                        if (bt_proto_send(CMD_SENSOR_DATA, payload, 20U) != 0U)
                        {
                                s_stats.sensor_sent++;
                        }
                }
        }

        // TODO 这里后续加入步数发送

        /* 每 10 个节拍补一帧状态 */
        s_upload_div++;
        if (s_upload_div >= BT_APP_UPLOAD_DIV)
        {
                s_upload_div = 0U;
                if (s_text_mode == BT_APP_MODE_FRAME)
                {
                        BtApp_SendStatus();
                }
        }

        /* 4 人可读文本模式：每 BT_APP_TEXT_PERIOD_MS 发一行文本，
              帧模式下 text_periodic() 不会被调用 */
        if (s_text_mode == BT_APP_MODE_TEXT)
        {
                text_periodic();
        }
}