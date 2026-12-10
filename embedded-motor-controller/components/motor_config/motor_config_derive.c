//
// Created by 99sun on 10-12-2026.
//
#include "motor_config_derive.h"

motor_cfg_status_t motor_derive(float usteps_per_s,
                                const tmc_settings_t *tmc,
                                const motor_mechanics_t *mech,
                                motor_derived_t *out)
{
    if (!tmc || !mech || !out) return MOTOR_CFG_ERR_ARG;
    if (tmc->microsteps == 0 || mech->full_steps_per_rev == 0 || mech->gear_ratio <= 0.0f) {
        return MOTOR_CFG_ERR_INVALID;
    }

    float usteps_per_rev = (float)tmc->microsteps * (float)mech->full_steps_per_rev;
    float rev_per_s = usteps_per_s / usteps_per_rev;

    out->full_steps_per_s = usteps_per_s / (float)tmc->microsteps;
    out->motor_rpm        = rev_per_s * 60.0f;
    out->output_rpm       = out->motor_rpm / mech->gear_ratio;
    out->ustep_angle_deg  = 360.0f / usteps_per_rev;
    return MOTOR_CFG_OK;
}