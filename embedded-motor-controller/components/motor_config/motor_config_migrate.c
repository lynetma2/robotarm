#include <string.h>
#include "motor_config_migrate.h"
#include "motor_config_defaults.h"

/* ---- Frozen schema-v1 layout (no mechanics, 2-field limits) ---- */
typedef struct {
    uint16_t run_current_ma;
    uint16_t hold_current_ma;
    uint8_t  hold_delay;
    uint16_t microsteps;
    bool     stealthchop;
    uint32_t tpwmthrs;
    bool     dir_invert;
} v1_tmc_t;

typedef struct {
    int32_t max_speed_usteps_s;
    int32_t accel_usteps_s2;
} v1_limits_t;

typedef struct {
    int8_t   uart_port;
    int8_t   tx_gpio, rx_gpio, en_gpio, step_gpio, dir_gpio;
    uint32_t baud_rate;
    uint8_t  node_address;
    uint16_t r_sense_mohm;
    motion_backend_t backend;
} v1_pins_t;

typedef struct {
    v1_tmc_t    tmc;
    v1_limits_t limits;
    v1_pins_t   pins;
} v1_motor_t;

typedef struct {
    uint32_t   schema_version;
    uint32_t   revision;
    uint8_t    count;
    v1_motor_t motor[MOTOR_CONFIG_MAX_MOTORS];
} v1_set_t;

/* ---- Frozen schema-v2 layout (mechanics added, still 2-field limits) ---- */
typedef struct {
    uint16_t full_steps_per_rev;
    float    gear_ratio;
} v2_mech_t;

typedef struct {
    v1_tmc_t    tmc;
    v1_limits_t limits;
    v1_pins_t   pins;
    v2_mech_t   mechanics;
} v2_motor_t;

typedef struct {
    uint32_t   schema_version;
    uint32_t   revision;
    uint8_t    count;
    v2_motor_t motor[MOTOR_CONFIG_MAX_MOTORS];
} v2_set_t;

static void copy_tmc(tmc_settings_t *d, const v1_tmc_t *s)
{
    d->run_current_ma  = s->run_current_ma;
    d->hold_current_ma = s->hold_current_ma;
    d->hold_delay      = s->hold_delay;
    d->microsteps      = s->microsteps;
    d->stealthchop     = s->stealthchop;
    d->tpwmthrs        = s->tpwmthrs;
    d->dir_invert      = s->dir_invert;
}

static void copy_pins(motor_pins_t *d, const v1_pins_t *s)
{
    d->uart_port    = s->uart_port;
    d->tx_gpio      = s->tx_gpio;
    d->rx_gpio      = s->rx_gpio;
    d->en_gpio      = s->en_gpio;
    d->step_gpio    = s->step_gpio;
    d->dir_gpio     = s->dir_gpio;
    d->baud_rate    = s->baud_rate;
    d->node_address = s->node_address;
    d->r_sense_mohm = s->r_sense_mohm;
    d->backend      = s->backend;
}

/* Decel defaults to the old accel so the ramp feel is unchanged. */
static void copy_limits(motion_limits_t *d, const v1_limits_t *s)
{
    d->max_speed_usteps_s = s->max_speed_usteps_s;
    d->accel_usteps_s2    = s->accel_usteps_s2;
    d->min_speed_usteps_s = MOTION_DEFAULT_MIN_SPEED;
    d->decel_usteps_s2    = s->accel_usteps_s2;
}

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

    if (schema == 2u && payload_len == sizeof(v2_set_t)) {
        const v2_set_t *old = (const v2_set_t *)payload;
        if (old->count == 0 || old->count > MOTOR_CONFIG_MAX_MOTORS) return MOTOR_CFG_ERR_COUNT;

        motor_cfg_defaults_set(out, old->count);
        out->schema_version = MOTOR_CONFIG_SCHEMA_VERSION;
        out->revision = old->revision;

        for (uint8_t i = 0; i < old->count; i++) {
            copy_tmc(&out->motor[i].tmc, &old->motor[i].tmc);
            copy_limits(&out->motor[i].limits, &old->motor[i].limits);
            copy_pins(&out->motor[i].pins, &old->motor[i].pins);
            out->motor[i].mechanics.full_steps_per_rev = old->motor[i].mechanics.full_steps_per_rev;
            out->motor[i].mechanics.gear_ratio         = old->motor[i].mechanics.gear_ratio;
        }
        return MOTOR_CFG_OK;
    }

    if (schema == 1u && payload_len == sizeof(v1_set_t)) {
        const v1_set_t *old = (const v1_set_t *)payload;
        if (old->count == 0 || old->count > MOTOR_CONFIG_MAX_MOTORS) return MOTOR_CFG_ERR_COUNT;

        motor_cfg_defaults_set(out, old->count);
        out->schema_version = MOTOR_CONFIG_SCHEMA_VERSION;
        out->revision = old->revision;

        for (uint8_t i = 0; i < old->count; i++) {
            copy_tmc(&out->motor[i].tmc, &old->motor[i].tmc);
            copy_limits(&out->motor[i].limits, &old->motor[i].limits);
            copy_pins(&out->motor[i].pins, &old->motor[i].pins);
            /* mechanics keep the defaults set above */
        }
        return MOTOR_CFG_OK;
    }

    return MOTOR_CFG_ERR_SCHEMA;
}