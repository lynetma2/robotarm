//
// Created by 99sun on 09-12-2026.
//

#include <string.h>
#include "motor_config_defaults.h"

void motor_cfg_defaults_motor(motor_config_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->tmc = (tmc_settings_t){
        .run_current_ma = 800, .hold_current_ma = 400, .hold_delay = 6,
        .microsteps = 16, .stealthchop = false, .tpwmthrs = 0, .dir_invert = false,
    };

    /* LEGACY µsteps limits — kept so the old jog stack behaves exactly as before. */
    out->limits = (motion_limits_t){
        .max_speed_usteps_s = 16000,
        .accel_usteps_s2    = 8000,
        .min_speed_usteps_s = MOTION_DEFAULT_MIN_SPEED,
        .decel_usteps_s2    = 8000,
    };

    /* NEW canonical deg/s config (output shaft). */
    out->limits_deg = (motion_limits_deg_t){
        .max_speed_deg_s = 720.0f,   /* hard ceiling: 2 rev/s */
        .min_speed_deg_s = 10.0f,    /* pot floor */
    };
    out->profile = (motion_profile_t){
        .max_speed_deg_s      = 360.0f,  /* nominal: 1 rev/s */
        .acceleration_deg_s2  = 720.0f,
        .deceleration_deg_s2  = 720.0f,
    };

    out->mechanics = (motor_mechanics_t){
        .full_steps_per_rev = MOTOR_MECH_DEFAULT_FULL_STEPS,
        .gear_ratio = MOTOR_MECH_DEFAULT_GEAR_RATIO,
    };

    motor_pins_t *p = &out->pins;
    p->uart_port = MOTOR_GPIO_UNSET;
    p->tx_gpio = p->rx_gpio = p->en_gpio = p->step_gpio = p->dir_gpio = MOTOR_GPIO_UNSET;
    p->baud_rate = 115200;
    p->node_address = 0;
    p->r_sense_mohm = 110;
    p->backend = MOTION_BACKEND_STEPDIR;
}

motor_cfg_status_t motor_cfg_defaults_set(motor_config_set_t *out, uint8_t count)
{
    if (!out || count == 0 || count > MOTOR_CONFIG_MAX_MOTORS) return MOTOR_CFG_ERR_ARG;
    memset(out, 0, sizeof(*out));
    out->schema_version = MOTOR_CONFIG_SCHEMA_VERSION;
    out->revision = 0;
    out->count = count;
    for (uint8_t i = 0; i < count; i++) motor_cfg_defaults_motor(&out->motor[i]);
    return MOTOR_CFG_OK;
}