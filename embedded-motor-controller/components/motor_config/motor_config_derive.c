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

float motor_usteps_per_output_deg(const tmc_settings_t *tmc, const motor_mechanics_t *mech)
{
    if (!tmc || !mech || tmc->microsteps == 0 ||
        mech->full_steps_per_rev == 0 || mech->gear_ratio <= 0.0f) return 0.0f;
    return (float)mech->full_steps_per_rev * (float)tmc->microsteps * mech->gear_ratio / 360.0f;
}

float motor_deg_s_to_usteps_s(float deg_s, const tmc_settings_t *tmc, const motor_mechanics_t *mech)
{
    return deg_s * motor_usteps_per_output_deg(tmc, mech);
}

float motor_usteps_s_to_deg_s(int32_t usteps_s, const tmc_settings_t *tmc, const motor_mechanics_t *mech)
{
    float k = motor_usteps_per_output_deg(tmc, mech);
    return k > 0.0f ? (float)usteps_s / k : 0.0f;
}

double motor_steps_to_output_deg(int64_t steps, const tmc_settings_t *tmc, const motor_mechanics_t *mech)
{
    float k = motor_usteps_per_output_deg(tmc, mech);
    return k > 0.0f ? (double)steps / (double)k : 0.0;
}

int64_t motor_output_deg_to_steps(double deg, const tmc_settings_t *tmc, const motor_mechanics_t *mech)
{
    float k = motor_usteps_per_output_deg(tmc, mech);
    if (k <= 0.0f) return 0;
    double s = deg * (double)k;
    return (int64_t)(s >= 0.0 ? s + 0.5 : s - 0.5);   /* round half away from zero */
}