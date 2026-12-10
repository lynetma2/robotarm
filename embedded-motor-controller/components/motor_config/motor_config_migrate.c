//
// Created by 99sun on 10-12-2026.
//

#include <string.h>
#include "motor_config_migrate.h"
#include "motor_config_defaults.h"

/* Frozen schema-v1 layout. Do not change. */
typedef struct {
    uint16_t run_current_ma;
    uint16_t hold_current_ma;
    uint8_t  hold_delay;
    uint16_t microsteps;
    bool     stealthchop;
    uint32_t tpwmthrs;
    bool     dir_invert;
} v1_tmc_settings_t;

typedef struct {
    int32_t max_speed_usteps_s;
    int32_t accel_usteps_s2;
} v1_motion_limits_t;

typedef struct {
    int8_t   uart_port;
    int8_t   tx_gpio, rx_gpio, en_gpio, step_gpio, dir_gpio;
    uint32_t baud_rate;
    uint8_t  node_address;
    uint16_t r_sense_mohm;
    motion_backend_t backend;
} v1_motor_pins_t;

typedef struct {
    v1_tmc_settings_t  tmc;
    v1_motion_limits_t limits;
    v1_motor_pins_t    pins;
} v1_motor_config_t;

typedef struct {
    uint32_t          schema_version;
    uint32_t          revision;
    uint8_t           count;
    v1_motor_config_t motor[MOTOR_CONFIG_MAX_MOTORS];
} v1_motor_config_set_t;

motor_cfg_status_t motor_config_migrate(const void *payload, size_t payload_len,
                                        motor_config_set_t *out)
{
    if (!payload || !out) return MOTOR_CFG_ERR_ARG;
    if (payload_len < sizeof(uint32_t)) return MOTOR_CFG_ERR_INVALID;

    uint32_t schema;
    memcpy(&schema, payload, sizeof(schema));

    if (schema == MOTOR_CONFIG_SCHEMA_VERSION &&
        payload_len == sizeof(motor_config_set_t)) {
        memcpy(out, payload, sizeof(motor_config_set_t));
        return MOTOR_CFG_OK;
    }

    if (schema == 1u && payload_len == sizeof(v1_motor_config_set_t)) {
        const v1_motor_config_set_t *old = (const v1_motor_config_set_t *)payload;
        if (old->count == 0 || old->count > MOTOR_CONFIG_MAX_MOTORS) {
            return MOTOR_CFG_ERR_COUNT;
        }

        motor_cfg_defaults_set(out, old->count);
        out->schema_version = MOTOR_CONFIG_SCHEMA_VERSION;
        out->revision = old->revision;

        for (uint8_t i = 0; i < old->count; i++) {
            out->motor[i].tmc = (tmc_settings_t){
                .run_current_ma  = old->motor[i].tmc.run_current_ma,
                .hold_current_ma = old->motor[i].tmc.hold_current_ma,
                .hold_delay      = old->motor[i].tmc.hold_delay,
                .microsteps      = old->motor[i].tmc.microsteps,
                .stealthchop     = old->motor[i].tmc.stealthchop,
                .tpwmthrs        = old->motor[i].tmc.tpwmthrs,
                .dir_invert      = old->motor[i].tmc.dir_invert,
            };
            out->motor[i].limits = (motion_limits_t){
                .max_speed_usteps_s = old->motor[i].limits.max_speed_usteps_s,
                .accel_usteps_s2    = old->motor[i].limits.accel_usteps_s2,
            };
            out->motor[i].pins = (motor_pins_t){
                .uart_port    = old->motor[i].pins.uart_port,
                .tx_gpio      = old->motor[i].pins.tx_gpio,
                .rx_gpio      = old->motor[i].pins.rx_gpio,
                .en_gpio      = old->motor[i].pins.en_gpio,
                .step_gpio    = old->motor[i].pins.step_gpio,
                .dir_gpio     = old->motor[i].pins.dir_gpio,
                .baud_rate    = old->motor[i].pins.baud_rate,
                .node_address = old->motor[i].pins.node_address,
                .r_sense_mohm = old->motor[i].pins.r_sense_mohm,
                .backend      = old->motor[i].pins.backend,
            };
            out->motor[i].mechanics = (motor_mechanics_t){
                .full_steps_per_rev = MOTOR_MECH_DEFAULT_FULL_STEPS,
                .gear_ratio = MOTOR_MECH_DEFAULT_GEAR_RATIO,
            };
        }
        return MOTOR_CFG_OK;
    }

    return MOTOR_CFG_ERR_SCHEMA;
}