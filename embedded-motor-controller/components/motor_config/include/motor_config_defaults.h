//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One motor, safe generic values. Pins left MOTOR_GPIO_UNSET:
   the composition root fills them from app_config.h later. */
void motor_cfg_defaults_motor(motor_config_t *out);

/* A document for `count` motors. ERR_ARG if count is 0 or > MAX. */
motor_cfg_status_t motor_cfg_defaults_set(motor_config_set_t *out, uint8_t count);

#ifdef __cplusplus
}
#endif