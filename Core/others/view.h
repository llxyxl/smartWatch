#ifndef SMARTWATCH_VIEW_H
#define SMARTWATCH_VIEW_H
#include "ui_display.h"
#include "step.h"

/* 步长 70 cm，用于估算距离 */
#define UI_STRIDE_CM 70U
/* 每步 0.04 kcal，用于估算消耗 */
#define UI_KCAL_PER_STEP_MILLI 40U

void view_attitude(const UiModel_t* m);

void view_time_now(const UiModel_t* m);

void view_time_date(const UiModel_t* m);

void view_step_stat(const UiModel_t* m);

void view_accel(const UiModel_t* m);

void view_temp(const UiModel_t* m);

void view_sport_steps(const UiModel_t* m);

void view_sport_dist(const UiModel_t* m);

void view_sport_kcal(const UiModel_t* m);

void view_time_edit(void);

void view_alarm_edit(void);

void view_bt_mode(const UiModel_t* m);

void view_brightness(void);

void view_factory(void);

void view_vbat(void);

void view_fw_ver(const UiModel_t* m);

void view_bt_mac(void);

void view_debug(const UiModel_t* m);

void view_bt_pair(const UiModel_t* m);

#endif //SMARTWATCH_VIEW_H
