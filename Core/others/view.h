#ifndef SMARTWATCH_VIEW_H
#define SMARTWATCH_VIEW_H
#include "ui_display.h"
#include "step.h"

/* 步长 70 cm，用于估算距离 */
#define APP_UI_STRIDE_CM 70U
/* 每步 0.04 kcal，用于估算消耗 */
#define APP_UI_KCAL_PER_STEP_MILLI 40U

void view_attitude(const AppUiModel_t* m);

void view_time_now(const AppUiModel_t* m);

void view_time_date(const AppUiModel_t* m);

void view_step_stat(const AppUiModel_t* m);

void view_accel(const AppUiModel_t* m);

void view_temp(const AppUiModel_t* m);

void view_sport_steps(const AppUiModel_t* m);

void view_sport_dist(const AppUiModel_t* m);

void view_sport_kcal(const AppUiModel_t* m);

void view_time_edit(void);

void view_alarm_edit(void);

void view_bt_mode(const AppUiModel_t* m);

void view_brightness(void);

void view_factory(void);

void view_vbat(void);

void view_fw_ver(const AppUiModel_t* m);

void view_bt_mac(void);

void view_debug(const AppUiModel_t* m);

void view_bt_pair(const AppUiModel_t* m);

#endif //SMARTWATCH_VIEW_H
