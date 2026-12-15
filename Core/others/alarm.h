#ifndef SMARTWATCH_ALARM_H
#define SMARTWATCH_ALARM_H

#include "bt_app.h"
#include "ui_display.h"

#define ALARM_BEEP_ON_MS 200U  /* 每次响多久（ms） */
#define ALARM_BEEP_OFF_MS 800U /* 每次停多久（ms） */


void alarm_banner(void);

uint8_t alarm_GetAlarmActive(void);

void alarm_stop(void);

void alarm_beep_tick(uint32_t now_ms);

uint8_t alarm_GetAlarm(uint8_t* hour, uint8_t* min);

uint8_t alarm_SetAlarm(uint8_t hour, uint8_t min);

void alarm_init(void);

uint8_t alarm_houseKeeping(uint8_t* count);

#endif //SMARTWATCH_ALARM_H
