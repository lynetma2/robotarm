//
// Created by 99sun on 10-12-2026.
//

#pragma once
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float full_steps_per_s;
    float motor_rpm;
    float output_rpm;
    float ustep_angle_deg;
} motor_derived_t;

/** Derived units for a given external microstep speed. */
motor_cfg_status_t motor_derive(float usteps_per_s,
                                const tmc_settings_t *tmc,
                                const motor_mechanics_t *mech,
                                motor_derived_t *out);

#ifdef __cplusplus
}
#endif