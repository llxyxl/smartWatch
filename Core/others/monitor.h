#ifndef SMARTWATCH_MONITOR_H
#define SMARTWATCH_MONITOR_H

#include "fault.h"
#include "usart.h"
#include "i2c.h"
#include "bt_proto.h"
#include "time_store.h"

void Monitor_HookStackOverflow(const char* task_name);

void Monitor_HookMallocFailed(void);

void Monitor_HookCreateFailed(void);

uint8_t Monitor_Snapshot(void);

uint8_t Monitor_HasFatal(void);

void Monitor_Init(void);

#endif //SMARTWATCH_MONITOR_H
