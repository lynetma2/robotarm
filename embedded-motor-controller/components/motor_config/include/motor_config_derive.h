//
// Created by 99sun on 10-12-2026.
//

#pragma once
#include <stdint.h>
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

/* ---- Canonical deg/s <-> hardware conversions (output shaft) ----
   k = full_steps_per_rev * microsteps * gear_ratio / 360  (usteps per output deg).
   All return 0 on invalid mechanics/microsteps. Pure; host-testable. */

float   motor_usteps_per_output_deg(const tmc_settings_t *tmc, const motor_mechanics_t *mech);
float   motor_deg_s_to_usteps_s(float deg_s, const tmc_settings_t *tmc, const motor_mechanics_t *mech);
float   motor_usteps_s_to_deg_s(int32_t usteps_s, const tmc_settings_t *tmc, const motor_mechanics_t *mech);
double  motor_steps_to_output_deg(int64_t steps, const tmc_settings_t *tmc, const motor_mechanics_t *mech);
int64_t motor_output_deg_to_steps(double deg, const tmc_settings_t *tmc, const motor_mechanics_t *mech);

#ifdef __cplusplus
}
#endif