//
// Created by 99sun on 10-12-2026.
//

#pragma once
#include "esp_err.h"
#include "jog_input.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const jog_input_provider_t wifi_input_provider;

/** Command a signed jog speed (usteps/s). Clamped to +/- JOG_MAX_SPEED. */
esp_err_t wifi_input_jog(int32_t speed_usteps_s);

/** Immediate stop command. */
void wifi_input_stop(void);

/** Queue a discrete profile request (consumed on next read). */
void wifi_input_request_profile(input_profile_cmd_t cmd);

/** The firmware jog speed ceiling, for the UI slider. */
int32_t wifi_input_max_speed(void);

#ifdef __cplusplus
}
#endif
