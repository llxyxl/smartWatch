#include "bt_app.h"

extern osMessageQueueId_t queueSensorDataHandle; /* 传感器数据队列：taskSensor 到 taskBtTx 上传用       */
extern osMessageQueueId_t queueBtCmdHandle;      /* 下行命令队列：解析出合法帧后入队，业务任务取走处理 */
extern osMessageQueueId_t queueTimeUpdateHandle; /* 对时消息队列：对时成功后投递（时钟/显示任务消费）  */
extern osEventFlagsId_t evtSystemFlagsHandle;    /* 系统事件标志组：EVT_UPLOAD_TICK / EVT_HOUSEKEEPING 等 */

extern uint8_t alarm_active;

/* 时钟：epoch = 自 2000-01-01 00:00:00 起的秒数 */
static volatile uint32_t s_epoch_base  = 0U; /* 基准时刻（epoch 秒） */
static volatile uint32_t s_base_tick   = 0U; /* 记下基准时的 HAL_GetTick()，用于外推当前时间  */
static volatile uint8_t s_time_synced  = 0U; /* 1 = 已对过时             */
static volatile uint8_t s_time_pending = 0U; /* 对时请求（中断外只由任务写） */

static volatile uint8_t s_time_src     = BT_APP_TIME_SRC_NONE; /* 时间来源 */
static volatile uint8_t s_save_pending = 0U;                   /* 待保存到flash标记 */

static volatile uint8_t s_store_busy       = 0U; /* 1 = 正在写 Flash（PVD 中断据此不重入）  */
static volatile uint8_t s_brownout_pending = 0U; /* 1 = 掉电请求顺延到下一拍心跳写一条      */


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
static uint8_t s_fault_reported = 0U;                     /* 1 = 本次上电的故障现场已经上报过        */

/* 链路活性 */
static volatile uint32_t s_last_rx_ms = 0U;

/* 主机下发的远端姿态数据 */
static MPU6050_Data s_remote;                /* 0x03 命令解析出来的姿态/加速度值       */
static volatile uint8_t s_remote_valid = 0U; /* 1 = 收到过且 s_remote 有效             */

/* 上传开关 */
static volatile uint8_t s_upload = 1U; /* 默认开 */

static BtAppStats_t s_stats; /* 业务层统计 */

/* 取业务统计结构体指针（只读，DEBUG 页显示用） */
const BtAppStats_t* BtApp_GetStats(void)
{
        return &s_stats;
}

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

/**
 * @brief  把温度写成文本："24.5" / "-3.2"
 * @param  dst  目标缓冲
 * @param  cap  缓冲大小
 * @param  temp 摄氏温度
 */
static void text_fmt_temp(char* dst, size_t cap, float temp)
{
        int32_t t10;
        uint32_t a;

        if ((temp != temp) || (temp < -100.0f) || (temp > 150.0f))
        {
                snprintf(dst, cap, "--.-"); /* 数据无效：占位 */
                return;
        }

        t10 = (int32_t)((temp * 10.0f) + ((temp >= 0.0f) ? 0.5f : -0.5f));
        /* 取绝对值，防止负数溢出 */
        a = (t10 < 0) ? (uint32_t)(-t10) : (uint32_t)t10;

        snprintf(dst, cap, "%s%lu.%lu",
                 (t10 < 0) ? "-" : "",
                 (unsigned long)(a / 10U), (unsigned long)(a % 10U));
}


/**
 * @brief  组一行人可读数据："TEMP 24.5C STEPS 1234"
 * @param  dst 目标缓冲
 * @param  cap 缓冲大小
 * @retval 写入的字节数（含 CRLF），0 = 温度和步数都被上位机关掉了，不发
 */
static uint8_t text_make_line(char* dst, size_t cap)
{
        char body[BT_APP_TEXT_LINE_MAX - 4U];
        char tbuf[13];
        size_t n = 0U;

        body[0] = '\0';

        if (s_text_temp != 0U)
        {
                if (s_last_sensor_valid != 0U)
                {
                        text_fmt_temp(tbuf, sizeof(tbuf), s_last_sensor.temp);
                }
                else
                {
                        snprintf(tbuf, sizeof(tbuf), "--.-"); /* 还没采到 */
                }

                snprintf(&body[n], sizeof(body) - n, "TEMP %sC", tbuf);
                n = strlen(body);
        }

        if (s_text_steps != 0U)
        {
                snprintf(&body[n], sizeof(body) - n, "%sSTEPS %lu",
                         (n != 0U) ? " " : "",
                         (unsigned long)app_steps_get());
                n = strlen(body);
        }

        if (n == 0U)
        {
                return 0U;
        }

        snprintf(dst, cap, "%s\r\n", body);

        return (uint8_t)(n + 2U);
}

/**
 * @brief  20 字节数据段 -> MPU6050 数据
 */
static void unpack_sensor(const uint8_t* p, MPU6050_Data* d)
{
        d->accel_x = (float)bt_proto_get_i16be(&p[0]) / 1000.0f;
        d->accel_y = (float)bt_proto_get_i16be(&p[2]) / 1000.0f;
        d->accel_z = (float)bt_proto_get_i16be(&p[4]) / 1000.0f;
        d->gyro_x  = (float)bt_proto_get_i16be(&p[6]) / 10.0f;
        d->gyro_y  = (float)bt_proto_get_i16be(&p[8]) / 10.0f;
        d->gyro_z  = (float)bt_proto_get_i16be(&p[10]) / 10.0f;
        d->roll    = (float)bt_proto_get_i16be(&p[12]) / 100.0f;
        d->pitch   = (float)bt_proto_get_i16be(&p[14]) / 100.0f;
        d->yaw     = (float)bt_proto_get_i16be(&p[16]) / 100.0f;
        d->temp    = (float)bt_proto_get_i16be(&p[18]) / 100.0f;
}

/**
 * @brief  是否闰年（2000 年起的年份编号）
 */
static uint8_t is_leap(uint32_t year)
{
        if ((year % 400U) == 0U)
        {
                return 1U;
        }
        if ((year % 100U) == 0U)
        {
                return 0U;
        }
        return ((year % 4U) == 0U) ? 1U : 0U;
}

/**
 * @brief  某年某月的天数
 */
static uint32_t days_in_month(uint32_t year, uint32_t month)
{
        static const uint8_t dim[12] = {31U, 28U, 31U, 30U, 31U, 30U,
                                        31U, 31U, 30U, 31U, 30U, 31U};

        if ((month < 1U) || (month > 12U))
        {
                return 0U;
        }

        if ((month == 2U) && (is_leap(year) != 0U))
        {
                return 29U;
        }

        return (uint32_t)dim[month - 1U];
}

/**
 * @brief  时间字段范围检查（月/日/时/分/秒 + 当月实际天数）
 * @retval 1 = 合法，可以交给 epoch_from_time() 换算
 */
static uint8_t time_is_valid(const BtTime_t* t)
{
        if ((t->mon < 1U) || (t->mon > 12U) || (t->day < 1U) || (t->day > 31U) ||
            (t->hour > 23U) || (t->min > 59U) || (t->sec > 59U))
        {
                return 0U;
        }
        if (t->day > days_in_month((uint32_t)2000U + t->year, t->mon))
        {
                return 0U;
        }

        return 1U;
}

/**
 * @brief  BtTime_t -> epoch 秒（自 2000-01-01 起）
 * @retval 自 2000-01-01 00:00:00 起的秒数；字段非法时返回 0
 */
static uint32_t epoch_from_time(const BtTime_t* t)
{
        uint32_t year;
        uint32_t month;
        uint32_t days = 0U;

        if (time_is_valid(t) == 0U)
        {
                return 0U;
        }

        for (year = 2000U; year < (2000U + (uint32_t)t->year); year++)
        {
                days += (is_leap(year) != 0U) ? 366U : 365U;
        }
        for (month = 1U; month < t->mon; month++)
        {
                days += days_in_month((uint32_t)2000U + t->year, month);
        }
        days += (uint32_t)(t->day - 1U);

        return (days * 86400U) + ((uint32_t)t->hour * 3600U) +
               ((uint32_t)t->min * 60U) + (uint32_t)t->sec;
}

/* 业务层初始化 */
void BtApp_Init(void)
{
        s_upload            = 1U;
        s_remote_valid      = 0U;
        s_last_rx_ms        = HAL_GetTick();
        s_text_len       = 0U;
        s_text_suppress  = 0U;
        app_alarm_init();
        memset(&s_remote, 0, sizeof(s_remote));
        memset(&s_stats, 0, sizeof(s_stats));
}

void BtApp_OnFrame(uint8_t cmd, const uint8_t* data, uint8_t len)
{
        BtCmdMsg_t msg;
        uint8_t n;

        s_last_rx_ms = HAL_GetTick();
        s_stats.rx_frames++;

        switch (cmd)
        {
                case CMD_SYNC_TIME: /* 0x01 设置时间：6 字节 */
                        if ((data != NULL) && (len >= 6U))
                        {
                                BtTime_t t;
                                uint32_t epoch;

                                t.year     = data[0];
                                t.mon      = data[1];
                                t.day      = data[2];
                                t.hour     = data[3];
                                t.min      = data[4];
                                t.sec      = data[5];
                                t.week     = 0U;
                                t.reserved = 0U;

                                if (time_is_valid(&t) != 0U)
                                {
                                        epoch = epoch_from_time(&t);

                                        taskENTER_CRITICAL();
                                        s_epoch_base   = epoch;
                                        s_base_tick    = HAL_GetTick();
                                        s_time_synced  = 1U;
                                        s_time_src     = BT_APP_TIME_SRC_HOST;
                                        s_save_pending = 1U;
                                        taskEXIT_CRITICAL();

                                        s_stats.time_syncs++;
                                        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);

                                        /* 把"刚对好的时间"投给显示任务：
                                   queueTimeUpdate（1 x 8 字节）专门为此配置，
                                   显示侧收到它就认为时间已经可用 */
                                        osMessageQueuePut(queueTimeUpdateHandle, &t, 0U, 0U);
                                }
                                else
                                {
                                        s_stats.bad_frames++; /* 月/日/时/分/秒越界 */
                                }
                        }
                        else
                        {
                                s_stats.bad_frames++;
                        }
                        break;

                case CMD_STEP_DATA: /* 0x02 步数 */
                        if ((data != NULL) && (len >= 4U))
                        {
                                app_steps_set(bt_proto_get_u32le(data));
                        }
                        else
                        {
                                s_stats.bad_frames++;
                        }
                        break;

                case CMD_SENSOR_DATA: /* 0x03 双向 */
                        if ((data != NULL) && (len == 1U))
                        {
                                BtApp_SetUpload(data[0]); /* 主机控制上传开关 */
                        }
                        else if ((data != NULL) && (len >= 20U))
                        {
                                MPU6050_Data tmp;

                                unpack_sensor(data, &tmp);

                                taskENTER_CRITICAL();
                                s_remote       = tmp;
                                s_remote_valid = 1U;
                                taskEXIT_CRITICAL();
                        }
                        else
                        {
                                s_stats.bad_frames++;
                        }
                        break;

                case CMD_SET_ALARM: /* 0x04 闹钟：时, 分 */
                        if ((data != NULL) && (len >= 2U) &&
                            (BtApp_SetAlarm(data[0], data[1]) == 0U))
                        {
                                s_stats.bad_frames++; /* 时分越界：记坏帧，不改闹钟 */
                        }
                        break;

                case CMD_DEV_STATUS: /* 0x05 查询状态：立刻回状态帧 */
                        BtApp_SendStatus();
                        break;

                case CMD_HOST_DIAG: /* 0x06 查询诊断：回 20 字节统计 */
                        BtApp_SendDiag();
                        break;

                default: /* 未知命令：记数，不影响链路 */
                        s_stats.unknown_cmds++;
                        break;
        }

        /* 投递一份给 queueBtCmd（16 x 32B），供 taskMonitor 记录"最近的主机命令"。
           队列满就丢：只用来观测，不是控制通路，所以不能在这里阻塞。 */
        n       = (len > BT_CMD_DATA_MAX) ? BT_CMD_DATA_MAX : len;
        msg.cmd = cmd;
        msg.len = n;
        memset(msg.data, 0, sizeof(msg.data));
        if ((n > 0U) && (data != NULL))
        {
                memcpy(msg.data, data, (size_t)n);
        }
        osMessageQueuePut(queueBtCmdHandle, &msg, 0U, 0U);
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

/**
 * @brief  写大端 uint16
 */
static void put_u16be(uint8_t* p, uint16_t v)
{
        p[0] = (uint8_t)(v >> 8);
        p[1] = (uint8_t)(v & 0xFFU);
}

/* 上报 20 字节诊断帧（CMD_HOST_DIAG，上位机查询时回复：运行秒数/收帧/错帧/丢字节/
   发帧/丢帧/UART 错/I2C 错/I2C 恢复/剩余堆，） */
void BtApp_SendDiag(void)
{
        const BspUartStats_t* u = bsp_uart_stats();
        const BspI2cStats_t* i  = bsp_i2c_stats();
        const BtProtoStats_t* p = bt_proto_stats();
        uint8_t d[BT_APP_DIAG_LEN];

        put_u16be(&d[0], (uint16_t)((HAL_GetTick() / 1000U) & 0xFFFFU)); /* 运行秒数  */
        put_u16be(&d[2], (uint16_t)(p->rx_frames & 0xFFFFU));            /* 收帧数    */
        put_u16be(&d[4], (uint16_t)(p->rx_errors & 0xFFFFU));            /* 坏帧数    */
        put_u16be(&d[6], (uint16_t)(u->rx_lost_bytes & 0xFFFFU));        /* 丢字节    */
        put_u16be(&d[8], (uint16_t)(u->tx_frames & 0xFFFFU));            /* 发帧数    */
        put_u16be(&d[10], (uint16_t)(u->tx_drop & 0xFFFFU));             /* 丢帧数    */
        put_u16be(&d[12], (uint16_t)(u->uart_err & 0xFFFFU));            /* UART 错误 */
        put_u16be(&d[14], (uint16_t)(i->err & 0xFFFFU));                 /* I2C 错误  */
        put_u16be(&d[16], (uint16_t)(i->recover & 0xFFFFU));             /* I2C 恢复  */
        put_u16be(&d[18], (uint16_t)(xPortGetFreeHeapSize() & 0xFFFFU)); /* 空闲堆    */

        bt_proto_send(CMD_HOST_DIAG, d, BT_APP_DIAG_LEN);
}


/**
 * @brief  epoch 秒 -> BtTime_t
 */
static void time_from_epoch(uint32_t epoch, BtTime_t* t)
{
        /* 86400 = 24*60*60 */
        uint32_t days  = epoch / 86400U;
        uint32_t rem   = epoch % 86400U;
        uint32_t year  = 2000U;
        uint32_t month = 1U;
        uint32_t dim;

        for (;;)
        {
                uint32_t ylen = (is_leap(year) != 0U) ? 366U : 365U;

                if (days < ylen)
                {
                        break;
                }
                days -= ylen;
                year++;
                /* 年份特别大 */
                if ((year - 2000U) > 255U)
                {
                        year = 2000U; /* 异常保护：不越界 */
                        days = 0U;
                        break;
                }
        }

        for (;;)
        {
                dim = days_in_month(year, month);
                if (days < dim)
                {
                        break;
                }
                days -= dim;
                month++;
                if (month > 12U)
                {
                        month = 1U;
                        break;
                }
        }

        t->year     = (uint8_t)(year - 2000U);
        t->mon      = (uint8_t)month;
        t->day      = (uint8_t)(days + 1U);
        t->hour     = (uint8_t)(rem / 3600U);
        t->min      = (uint8_t)((rem % 3600U) / 60U);
        t->sec      = (uint8_t)(rem % 60U);
        t->week     = 0U;
        t->reserved = 0U;
}

/**
 * @brief 校验并设置时间（合法才接受）
 * @retval 1 = 接受，0 = 参数非法
 */
uint8_t BtApp_SetTime(const BtTime_t* t)
{
        uint32_t epoch;

        if (t == NULL)
        {
                return 0U;
        }

        if (time_is_valid(t) == 0U)
        {
                return 0U;
        }

        epoch = epoch_from_time(t);

        taskENTER_CRITICAL();
        s_epoch_base   = epoch;
        s_base_tick    = HAL_GetTick();
        s_time_synced  = 1U;
        s_time_src     = BT_APP_TIME_SRC_HOST;
        s_save_pending = 1U;
        s_stats.time_syncs++; /* 和 0x01 一起计数：时间一共被设定过几次 */
        taskEXIT_CRITICAL();

        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);

        return 1U;
}

/* 此刻是否处于振铃（显示任务据此出声/静音） */
uint8_t BtApp_GetAlarmActive(void)
{
        uint8_t v;

        taskENTER_CRITICAL();
        v = alarm_active;
        taskEXIT_CRITICAL();

        return v;
}

/**
 * @brief 把当前时间换算成 BtTime_t（年/月/日/时/分/秒）
 * @retval 1 = 有效，0 = 未校准（结构体清零）
 */
uint8_t BtApp_GetTime(BtTime_t* t)
{
        uint32_t epoch;
        uint32_t base_tick;

        if (t == NULL)
        {
                return 0U;
        }

        taskENTER_CRITICAL();
        epoch     = s_epoch_base;
        base_tick = s_base_tick;
        if (s_time_synced == 0U)
        {
                taskEXIT_CRITICAL();
                memset(t, 0, sizeof(BtTime_t));
                return 0U;
        }
        taskEXIT_CRITICAL();

        /* 对时之后靠 tick 自己走时，由于无符号所以可以自动处理49.7天的回绕 */
        epoch += (HAL_GetTick() - base_tick) / 1000U;
        time_from_epoch(epoch, t);

        return 1U;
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

uint8_t BtApp_GetAlarm(uint8_t* hour, uint8_t* min)
{
        return app_alarm_GetAlarm(hour,min);
}

/**
 * @brief  本地设置闹钟（菜单 ALARM SET 页与上位机 0x04 共用同一条通路）
 * @retval 1 = 已生效，0 = 时分越界
 */
uint8_t BtApp_SetAlarm(uint8_t hour, uint8_t min)
{
        return app_alarm_SetAlarm(hour,min);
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

        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);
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

        /* 步数变化时单独上报一次 */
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

        /* 每 10 个节拍发状态 */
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

/**
 * @brief  把上次复位前的故障现场发成人可读文本
 */
static void text_send_fault(void)
{
        const FaultInfo_t* f = AppFault_GetInfo();
        char line[BT_APP_TEXT_LINE_MAX];
        int n;

        if ((f == NULL) || (f->valid == 0U))
        {
                return;
        }

        /* 第一行：状态寄存器 */
        n = snprintf(line, sizeof(line), "HF CFSR=%08lX HFSR=%08lX\r\n",
                     (unsigned long)f->cfsr, (unsigned long)f->hfsr);
        if ((n > 0) && ((size_t)n < sizeof(line)) &&
            (bsp_uart_tx_submit((const uint8_t*)line, (uint16_t)n) != 0U))
        {
                s_stats.text_sent++;
        }

        /* 第二行：类型（1=HARD 2=MEM 3=BUS 4=USAGE 5=INIT）+ 故障地址 + 出错指令地址 */
        n = snprintf(line, sizeof(line), "HF K=%u BFAR=%08lX PC=%08lX\r\n",
                     (unsigned int)f->kind,
                     (unsigned long)f->bfar, (unsigned long)f->pc);
        if ((n > 0) && ((size_t)n < sizeof(line)) &&
            (bsp_uart_tx_submit((const uint8_t*)line, (uint16_t)n) != 0U))
        {
                s_stats.text_sent++;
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

        /* 上次复位前崩过：先把错误信息发送给上位机，随后照常发数据行 */
        if ((s_fault_reported == 0U) && (AppFault_GetInfo()->valid != 0U))
        {
                s_fault_reported = 1U;
                text_send_fault();
        }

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

/* 设置发送格式 */
void BtApp_SetTextMode(uint8_t mode)
{
        uint8_t m = (mode == BT_APP_MODE_TEXT) ? BT_APP_MODE_TEXT : BT_APP_MODE_FRAME;

        taskENTER_CRITICAL();
        s_text_mode = m;
        taskEXIT_CRITICAL();

        s_text_last_ms = HAL_GetTick();

        if (m == BT_APP_MODE_TEXT)
        {
                BtApp_SendTextNow(); /* 先发一行，用于确认切换生效 */
        }
}

/* 取当前发送格式（BT_APP_MODE_FRAME / BT_APP_MODE_TEXT） */
uint8_t BtApp_GetTextMode(void)
{
        return s_text_mode;
}

/**
 * @brief 取当前 epoch（秒，2000-01-01 起算）
 * @note 计算原理，用tick数/1000U得到运行秒数+基准秒数
 * @retval 1 = 有效（*epoch_now 有值），0 = 时钟还没校准
 */
uint8_t BtApp_GetEpochNow(uint32_t* epoch_now)
{
        /* 临时变量，存放基准秒数 */
        uint32_t epoch;
        /* 临时变量，存放基准tick数 */
        uint32_t base_tick;
        /* 临时变量，存放是否对过时 */
        uint8_t synced;

        if (epoch_now == NULL)
        {
                return 0U;
        }

        taskENTER_CRITICAL();
        synced    = s_time_synced;
        epoch     = s_epoch_base;
        base_tick = s_base_tick;
        taskEXIT_CRITICAL();

        if (synced == 0U)
        {
                return 0U;
        }

        *epoch_now = epoch + ((HAL_GetTick() - base_tick) / 1000U);

        return 1U;
}

/**
 * @brief  1 s 心跳里的一次"时间落盘"检查
 * @note   定时到间隔： 记一条；有 s_save_pending：立刻记一条。
 *         计数同步进 s_stats，供 DEBUG 5/7 页查看。
 */
static void time_persist_tick(void)
{
        /* 临时变量，存放状态快照 */
        TimeStoreInfo_t info;
        /* 临时变量，当前秒数 */
        uint32_t epoch_now;
        /* 临时变量，记录是否强制写入时间 */
        uint8_t force;

        taskENTER_CRITICAL();
        force          = s_save_pending;
        s_save_pending = 0U;
        /* 掉电请求若因"心跳正在写"被顺延，就在这一拍补上 */
        force |= s_brownout_pending;
        s_brownout_pending = 0U;
        taskEXIT_CRITICAL();

        if (BtApp_GetEpochNow(&epoch_now) == 0U)
        {
                return; /* 时钟还没有基准：不写 */
        }

        /* 这里擦除写入flash，时间可能比较长，所以不能关中断，所以用标志位 */
        s_store_busy = 1U;
        TimeStore_Tick(epoch_now, force);
        s_store_busy = 0U;

        TimeStore_GetInfo(&info);

        s_stats.time_saves     = info.saves;
        s_stats.time_erases    = info.erases;
        s_stats.time_save_errs = info.write_errs;
        s_stats.time_bad       = info.bad_records;
}

/**
* @brief 每秒处理:闹钟到点判断,时间写入
* @retval 1 = 本拍刚进入振铃
*/
uint8_t BtApp_OnHousekeeping(void)
{
        /* 闹钟振铃次数 */
        uint8_t alarm_count = 0;
        /* 1 = 本拍刚刚进入振铃 */
        uint8_t hit = app_alarm_houseKeeping(&alarm_count);
        s_stats.alarm_hits+=alarm_count;

        /* 时间写入：定时到点、以及对时/设时后待保存，都在这一拍里做 */
        time_persist_tick();

        return hit;
}

/* 取当前时间来源（BT_APP_TIME_SRC_xxx），供界面显示 */
uint8_t BtApp_GetTimeSource(void)
{
        uint8_t src;

        taskENTER_CRITICAL();
        src = s_time_src;
        taskEXIT_CRITICAL();

        return src;
}

/* 取时间记录的来源标志（掉电写入 PVD / 普通写入） */
uint8_t BtApp_GetTimeOrigin(void)
{
        TimeStoreInfo_t info;

        TimeStore_GetInfo(&info);

        return (info.valid != 0U) ? info.flags : 0U;
}

/* 取时间存储统计：*saves 写盘次数、*erases 擦页次数、*age_s 最近记录距今秒数；
   任一指针可为 NULL；存储为空时 *age_s = 0xFFFFFFFF 并返回 0 */
uint8_t BtApp_GetStoreInfo(uint32_t* saves, uint32_t* erases, uint32_t* age_s)
{
        TimeStoreInfo_t info;
        uint32_t now = 0U;

        TimeStore_GetInfo(&info);

        if (saves != NULL)
        {
                *saves = info.saves;
        }
        if (erases != NULL)
        {
                *erases = info.erases;
        }

        if (info.valid == 0U)
        {
                if (age_s != NULL)
                {
                        *age_s = 0xFFFFFFFFUL; /* 存储为空 */
                }

                return 0U;
        }

        if (age_s != NULL)
        {
                if ((BtApp_GetEpochNow(&now) != 0U) && (now >= info.epoch))
                {
                        *age_s = now - info.epoch;
                }
                else
                {
                        *age_s = 0U; /* 时钟被往后设过：当成"刚刚" */
                }
        }

        return 1U;
}

/* 掉电处理（PVD 中断里调用）：把当前时间按 BROWNOUT 标志立即写一条 Flash 记录；
   若正好在写盘（s_store_busy）则只置 pending，等本次写盘结束后补写 */
void BtApp_OnBrownout(void)
{
        TimeStoreInfo_t before;
        TimeStoreInfo_t after;
        uint32_t epoch_now;

        s_stats.time_brownouts++;

        if (s_store_busy != 0U)
        {
                s_brownout_pending = 1U;
                return;
        }

        if (s_time_synced == 0U)
        {
                return; /* 时钟还没有基准：没有可存的东西 */
        }
        epoch_now = s_epoch_base + ((HAL_GetTick() - s_base_tick) / 1000U);

        TimeStore_GetInfo(&before);

        s_store_busy = 1U;
        TimeStore_SaveFlags(epoch_now, TIME_STORE_FLAG_BROWNOUT);
        s_store_busy = 0U;

        TimeStore_GetInfo(&after);

        if (after.saves != before.saves)
        {
                s_stats.time_brownout_saves++;
        }

        s_stats.time_saves     = after.saves;
        s_stats.time_erases    = after.erases;
        s_stats.time_save_errs = after.write_errs;
        s_stats.time_bad       = after.bad_records;
}

/**
 * @brief  把时钟设到一个 epoch 上（内部用，不做范围校验）
 * @param  epoch        自 2000-01-01 的秒数（0 是合法值）
 * @param  src          BT_APP_TIME_SRC_xxx，供 UI / 诊断显示
 * @param  save_pending 1 = 请求尽快落盘（对时 / 设时）
 */
static void time_apply(uint32_t epoch, uint8_t src, uint8_t save_pending)
{
        taskENTER_CRITICAL();
        s_epoch_base  = epoch;
        s_base_tick   = HAL_GetTick();
        s_time_synced = 1U;
        s_time_src    = src;
        if (save_pending != 0U)
        {
                s_save_pending = 1U;
        }
        taskEXIT_CRITICAL();
}

/**
 * @brief  上电启动时确定时间：掉电复位时先尝试从 Flash 恢复，否则用预设时间
 * @param  power_on_reset 1 = 本次启动是上电/复位
 * @retval 1 = 用的是 Flash 恢复的时间，0 = 用的是预设时间
 */
uint8_t BtApp_BootTime(uint8_t power_on_reset)
{
        uint32_t epoch     = 0U;
        uint8_t from_store = 0U;

        TimeStore_Init();

        if (power_on_reset != 0U)
        {
                from_store = TimeStore_Load(&epoch); /* epoch 0 也是合法值 */
        }

        if (from_store != 0U)
        {
                time_apply(epoch, BT_APP_TIME_SRC_FLASH, 0U);
                s_stats.time_restores++;
        }
        else
        {
                BtTime_t preset;

                preset.year     = APP_TIME_PRESET_YEAR;
                preset.mon      = APP_TIME_PRESET_MON;
                preset.day      = APP_TIME_PRESET_DAY;
                preset.hour     = APP_TIME_PRESET_HOUR;
                preset.min      = APP_TIME_PRESET_MIN;
                preset.sec      = APP_TIME_PRESET_SEC;
                preset.week     = 0U;
                preset.reserved = 0U;

                epoch = epoch_from_time(&preset);

                time_apply(epoch, BT_APP_TIME_SRC_PRESET, 0U);
                s_stats.time_presets++;
        }

        osEventFlagsSet(evtSystemFlagsHandle, EVT_DISPLAY_DIRTY);

        return from_store;
}


