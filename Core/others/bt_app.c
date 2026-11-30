#include "bt_app.h"

extern osMessageQueueId_t queueSensorDataHandle; /* 传感器数据队列：taskSensor 到 taskBtTx 上传用       */

/* 最后收到的传感器值（用于上传组帧；只被 taskBtTx 使用） */
static MPU6050_Data s_last_sensor;       /* 最近一次本地采样的传感器值             */
static uint8_t s_last_sensor_valid = 0U; /* 1 = 至少收到过一帧，可以组帧上传       */

static uint8_t s_upload_div  = 0U;          /* 上传节拍计数，0..BT_APP_UPLOAD_DIV */
static uint32_t s_last_steps = 0xFFFFFFFFU; /* 上一次上报过的步数 */

static volatile uint8_t s_text_mode  = BT_APP_MODE_FRAME; /* 发送格式：BT_APP_MODE_FRAME(默认)/TEXT */
static volatile uint8_t s_text_temp  = 1U;                /* 1 = 文本行里带温度 TEMP                 */
static volatile uint8_t s_text_steps = 1U;                /* 1 = 文本行里带步数 STEPS                */
static uint32_t s_text_last_ms       = 0U;                /* 上一次发文本行的时刻(ms)，周期 4.5s     */
static uint8_t s_text_suppress  = 0U;                     /* 1 = 正处在一帧二进制里                  */
static uint8_t s_text_len       = 0U;                     /* s_text_line 里已拼好的字节数            */
static char s_text_line[BT_APP_TEXT_LINE_MAX];            /* 收命令时的"行拼装"缓冲                  */

/* 链路活性 */
static volatile uint32_t s_last_rx_ms = 0U;

/* 主机下发的远端姿态数据 */
static MPU6050_Data s_remote;                /* 0x03 命令解析出来的姿态/加速度值       */
static volatile uint8_t s_remote_valid = 0U; /* 1 = 收到过且 s_remote 有效             */

/* 上传开关 */
static volatile uint8_t s_upload = 1U; /* 默认开 */

static BtAppStats_t s_stats; /* 业务层统计 */

/**
 * @brief  整行转大写，按第一个空格拆出"命令/参数"（命令大小写不敏感）
 * @retval 参数起点（已跳过多余空格），没有参数返回 NULL
 */
static char* text_split_arg(char* line)
{
        char* p = line;

        /* 把字母统一转成大写 */
        while (*p != '\0')
        {
                if ((*p >= 'a') && (*p <= 'z'))
                {
                        *p = (char)(*p - 'a' + 'A');
                }
                p++;
        }

        /* 获得头地址 */
        p = line;
        while (*p != '\0')
        {
                if (*p == ' ') /* 从头遍历找到第一个空格 */
                {
                        *p = '\0'; /* 把空格改成结束符 */
                        p++;
                        while (*p == ' ')
                        {
                                p++; /* 跳过多个空格 */
                        }
                        return (*p != '\0') ? p : NULL; /* 返回参数首地址，如果是\0说明没有参数，返回NULL */
                }
                p++;
        }

        return NULL;
}

/**
 * @brief  回一行文本，成功/失败都回
 */
static void text_reply(const char* s)
{
        char line[BT_APP_TEXT_LINE_MAX];
        uint8_t n = (uint8_t)strlen(s);

        if (n > (BT_APP_TEXT_LINE_MAX - 3U))
        {
                n = (uint8_t)(BT_APP_TEXT_LINE_MAX - 3U);
        }

        memcpy(line, s, n);
        line[n]      = '\r';
        line[n + 1U] = '\n';
        line[n + 2U] = '\0';

        bsp_uart_tx_submit((const uint8_t*)line, (uint16_t)(n + 2U));
}

/**
 * @brief  处理一行文本命令
 */
static void text_dispatch(char* line)
{
        char* arg = text_split_arg(line);

        s_stats.text_cmds++;

        if (strcmp(line, "STOP") == 0)
        {
                BtApp_SetUpload(0U);
                text_reply("OK STOP");
        }
        else if (strcmp(line, "SEND") == 0)
        {
                if ((arg != NULL) && (strcmp(arg, "ON") == 0))
                {
                        BtApp_SetUpload(1U);
                        text_reply("OK SEND ON");
                }
                else if ((arg != NULL) && (strcmp(arg, "OFF") == 0))
                {
                        BtApp_SetUpload(0U);
                        text_reply("OK SEND OFF");
                }
                else if ((arg != NULL) && (strcmp(arg, "NOW") == 0))
                {
                        BtApp_SetUpload(1U);
                        BtApp_SendTextNow();
                        text_reply("OK SEND NOW");
                }
                else
                {
                        text_reply("ERR ARG");
                }
        }
        else if (strcmp(line, "TEMP") == 0)
        {
                if ((arg != NULL) && (strcmp(arg, "ON") == 0))
                {
                        s_text_temp = 1U;
                        text_reply("OK TEMP ON");
                }
                else if ((arg != NULL) && (strcmp(arg, "OFF") == 0))
                {
                        s_text_temp = 0U;
                        text_reply("OK TEMP OFF");
                }
                else
                {
                        text_reply("ERR ARG");
                }
        }

        else if (strcmp(line, "STEPS") == 0)
        {
                if ((arg != NULL) && (strcmp(arg, "ON") == 0))
                {
                        s_text_steps = 1U;
                        text_reply("OK STEPS ON");
                }
                else if ((arg != NULL) && (strcmp(arg, "OFF") == 0))
                {
                        s_text_steps = 0U;
                        text_reply("OK STEPS OFF");
                }
                else if ((arg != NULL) &&
                         ((strcmp(arg, "CLR") == 0) || (strcmp(arg, "CLEAR") == 0)))
                {
                        app_steps_set(0U);
                        text_reply("OK STEPS 0");
                }
                else
                {
                        text_reply("ERR ARG");
                }
        }
        else if ((strcmp(line, "CLEAR") == 0) && (arg != NULL) &&
                 (strcmp(arg, "STEPS") == 0))
        {
                app_steps_set(0U);
                text_reply("OK STEPS 0");
        }
        else if (strcmp(line, "MODE") == 0)
        {
                if ((arg != NULL) && (strcmp(arg, "HEX") == 0))
                {
                        BtApp_SetTextMode(BT_APP_MODE_FRAME);
                        text_reply("OK MODE HEX");
                }
                else if ((arg != NULL) && (strcmp(arg, "TEXT") == 0))
                {
                        BtApp_SetTextMode(BT_APP_MODE_TEXT);
                        text_reply("OK MODE TEXT");
                }
                else
                {
                        text_reply("ERR ARG");
                }
        }
        else if (strcmp(line, "STATUS") == 0)
        {
                char buf[BT_APP_TEXT_LINE_MAX];

                snprintf(buf, sizeof(buf), "MODE %s SEND %s TEMP %s STEPS %s",
                         (s_text_mode == BT_APP_MODE_TEXT) ? "TEXT" : "HEX",
                         (s_upload != 0U) ? "ON" : "OFF",
                         (s_text_temp != 0U) ? "ON" : "OFF",
                         (s_text_steps != 0U) ? "ON" : "OFF");
                text_reply(buf);
        }
        else if (strcmp(line, "HELP") == 0)
        {
                text_reply("STOP SEND TEMP STEPS CLEAR MODE STATUS HELP");
                text_reply("SEND ON|OFF|NOW TEMP ON|OFF STEPS ON|OFF|CLR");
                text_reply("MODE HEX|TEXT  CLEAR STEPS");
        }
        else
        {
                s_stats.text_bad++;
                text_reply("ERR UNKNOWN");
        }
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
        uint32_t now = HAL_GetTick();

        if (s_upload == 0U)
        {
                s_text_last_ms = now; /* 停了就不计时：重开后整周期再发 */
                return;
        }

        if ((uint32_t)(now - s_text_last_ms) < BT_APP_TEXT_PERIOD_MS)
        {
                return;
        }

        s_text_last_ms = now;
        BtApp_SendTextNow();
}

// TODO 用来上传步数和温度
static uint8_t text_make_line(char* dst, size_t cap)
{
        return 1U;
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

// TODO 命令解析
void BtApp_OnFrame(uint8_t cmd, const uint8_t* data, uint8_t len)
{

}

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

                if (b == 0xAAU) /* 二进制帧头，CR/LF 前不当文本 */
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

                if ((b >= 0x20U) && (b <= 0x7EU)) /* 可见 ASCII */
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

/* 直接设置步数 */
void BtApp_SetSteps(uint32_t steps)
{
        app_steps_set(steps);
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
        return app_steps_get();
}

// TODO 是否设置闹钟，0代表未设置
uint8_t BtApp_GetAlarm(uint8_t* hour, uint8_t* min)
{
        return 0;
}

void BtApp_SetUpload(uint8_t enable)
{
        uint8_t v = (enable != 0U) ? 1U : 0U;

        taskENTER_CRITICAL();
        s_upload = v;
        taskEXIT_CRITICAL();

        if (v != 0U)
        {
                s_stats.upload_on++;
        }
        else
        {
                s_stats.upload_off++;
        }

        // TODO 通知OLED显示开启UI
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

        /* 步数变化时单独上报一次，值不变就不发，避免刷屏 */
        steps = app_steps_get();
        if (steps != s_last_steps)
        {
                uint8_t sbuf[4];

                bt_proto_put_u32le(sbuf, steps);
                if ((s_text_mode == BT_APP_MODE_FRAME) && (s_last_steps != 0xFFFFFFFFU) &&
                    (bt_proto_send(CMD_STEP_DATA, sbuf, 4U) != 0U))
                {
                        s_stats.step_sent++;
                }
                s_last_steps = steps;
        }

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

/* 立刻发一行文本，上传已关闭时不发 */
void BtApp_SendTextNow(void)
{
        char line[BT_APP_TEXT_LINE_MAX] = {0};
        uint8_t n;

        if (s_upload == 0U)
        {
                return; /* 总开关关着：和帧模式行为一致 */
        }

        // TODO 刚复位可以做一个消息提示

        n = text_make_line(line, sizeof(line));
        if (n == 0U)
        {
                return;
        }

        if (bsp_uart_tx_submit((const uint8_t*)line, (uint16_t)n) != 0U)
        {
                s_stats.text_sent++;
        }
}

/* 设置发送格式：只有 BT_APP_MODE_TEXT 按文本处理，其余值都当帧模式，切到文本模式先补发一行 */
void BtApp_SetTextMode(uint8_t mode)
{
        uint8_t m = (mode == BT_APP_MODE_TEXT) ? BT_APP_MODE_TEXT : BT_APP_MODE_FRAME;

        taskENTER_CRITICAL();
        s_text_mode = m;
        taskEXIT_CRITICAL();

        s_text_last_ms = HAL_GetTick();

        if (m == BT_APP_MODE_TEXT)
        {
                BtApp_SendTextNow(); /* 先补一行，用于确认切换生效 */
        }
}

/* 取当前发送格式（BT_APP_MODE_FRAME / BT_APP_MODE_TEXT） */
uint8_t BtApp_GetTextMode(void)
{
        return s_text_mode;
}