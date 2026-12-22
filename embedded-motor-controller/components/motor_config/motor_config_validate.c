//
// Created by 99sun on 09-12-2026.
//

#include <string.h>
#include "motor_config_validate.h"

/* ---- ESP32-S3 GPIO rules (conservative v1; relax with care later) ---- */
static motor_cfg_status_t gpio_check(int g, uint32_t *warn)
{
    if (g < 0 || g > 48 || (g >= 22 && g <= 25)) return MOTOR_CFG_ERR_INVALID;
    if (g >= 26 && g <= 32) return MOTOR_CFG_ERR_INVALID;   /* SPI flash */
    if (g >= 33 && g <= 37) *warn |= MOTOR_CFG_WARN_PSRAM_GPIO;
    if (g == 0 || g == 3 || g == 45 || g == 46) return MOTOR_CFG_ERR_INVALID; /* strapping */
    if (g == 19 || g == 20) *warn |= MOTOR_CFG_WARN_USB_GPIO;
    return MOTOR_CFG_OK;
}

static void pin_arrays(const motor_pins_t *p, int *g, uint32_t *f)
{
    g[0] = p->tx_gpio;  f[0] = PIN_F_TX;
    g[1] = p->rx_gpio;  f[1] = PIN_F_RX;
    g[2] = p->en_gpio;  f[2] = PIN_F_EN;
    g[3] = p->step_gpio; f[3] = PIN_F_STEP;
    g[4] = p->dir_gpio; f[4] = PIN_F_DIR;
}

motor_cfg_status_t motor_cfg_validate_tmc(const tmc_settings_t *s, uint32_t *rejected)
{
    if (!s || !rejected) return MOTOR_CFG_ERR_ARG;
    uint32_t bad = 0;

    if (s->run_current_ma < 1 || s->run_current_ma > 2000)   bad |= TMC_F_RUN_CURRENT;
    if (s->hold_current_ma > 2000 ||
        s->hold_current_ma > s->run_current_ma)              bad |= TMC_F_HOLD_CURRENT;
    if (s->hold_delay > 15)                                  bad |= TMC_F_HOLD_DELAY;
    uint16_t m = s->microsteps;
    if (m == 0 || m > 256 || (m & (m - 1)) != 0)             bad |= TMC_F_MICROSTEPS;
    if (s->tpwmthrs > 0xFFFFF)                               bad |= TMC_F_TPWMTHRS;

    *rejected = bad;
    return bad ? MOTOR_CFG_ERR_INVALID : MOTOR_CFG_OK;
}

motor_cfg_status_t motor_cfg_validate_limits(const motion_limits_t *l, uint32_t *rejected)
{
    if (!l || !rejected) return MOTOR_CFG_ERR_ARG;
    uint32_t bad = 0;
    if (l->max_speed_usteps_s < 1 || l->max_speed_usteps_s > 500000)   bad |= LIM_F_MAX_SPEED;
    if (l->accel_usteps_s2    < 1 || l->accel_usteps_s2    > 10000000) bad |= LIM_F_ACCEL;
    if (l->decel_usteps_s2    < 1 || l->decel_usteps_s2    > 10000000) bad |= LIM_F_DECEL;
    if (l->min_speed_usteps_s < 0 ||
        l->min_speed_usteps_s > l->max_speed_usteps_s)                 bad |= LIM_F_MIN_SPEED;
    *rejected = bad;
    return bad ? MOTOR_CFG_ERR_INVALID : MOTOR_CFG_OK;
}

/* Range checks reject NaN (fails > 0) and infinity (fails upper bound)
   without needing math.h / libm. */
motor_cfg_status_t motor_cfg_validate_limits_deg(const motion_limits_deg_t *l, uint32_t *rejected)
{
    if (!l || !rejected) return MOTOR_CFG_ERR_ARG;
    uint32_t bad = 0;
    if (!(l->max_speed_deg_s > 0.0f) || l->max_speed_deg_s > 1.0e6f) bad |= LIMDEG_F_MAX_SPEED;
    if (!(l->min_speed_deg_s >= 0.0f) ||
        l->min_speed_deg_s >= l->max_speed_deg_s)                    bad |= LIMDEG_F_MIN_SPEED;
    *rejected = bad;
    return bad ? MOTOR_CFG_ERR_INVALID : MOTOR_CFG_OK;
}

motor_cfg_status_t motor_cfg_validate_profile(const motion_profile_t *p, uint32_t *rejected)
{
    if (!p || !rejected) return MOTOR_CFG_ERR_ARG;
    uint32_t bad = 0;
    if (!(p->max_speed_deg_s > 0.0f)     || p->max_speed_deg_s     > 1.0e6f) bad |= PROF_F_MAX_SPEED;
    if (!(p->acceleration_deg_s2 > 0.0f) || p->acceleration_deg_s2 > 1.0e7f) bad |= PROF_F_ACCEL;
    if (!(p->deceleration_deg_s2 > 0.0f) || p->deceleration_deg_s2 > 1.0e7f) bad |= PROF_F_DECEL;
    *rejected = bad;
    return bad ? MOTOR_CFG_ERR_INVALID : MOTOR_CFG_OK;
}

motor_cfg_status_t motor_cfg_validate_pins(const motor_pins_t *p,
                                           uint32_t *rejected, uint32_t *warnings)
{
    if (!p || !rejected || !warnings) return MOTOR_CFG_ERR_ARG;
    uint32_t bad = 0, warn = 0;

    if (p->uart_port < 0 || p->uart_port > 2) bad |= PIN_F_UART_PORT;
    else if (p->uart_port == 0)               warn |= MOTOR_CFG_WARN_UART0;

    int g[5]; uint32_t f[5];
    pin_arrays(p, g, f);
    for (int i = 0; i < 5; i++)
        if (gpio_check(g[i], &warn) != MOTOR_CFG_OK) bad |= f[i];
    for (int i = 0; i < 5; i++)
        for (int j = i + 1; j < 5; j++)
            if (g[i] >= 0 && g[i] == g[j]) bad |= f[i] | f[j];

    if (p->baud_rate < 9600 || p->baud_rate > 921600) bad |= PIN_F_BAUD;
    if (p->node_address > 3)                          bad |= PIN_F_NODE_ADDR;
    if (p->r_sense_mohm < 20 || p->r_sense_mohm > 1000) bad |= PIN_F_R_SENSE;
    if (p->backend != MOTION_BACKEND_STEPDIR &&
        p->backend != MOTION_BACKEND_UART)            bad |= PIN_F_BACKEND;

    *rejected = bad;
    *warnings = warn;
    return bad ? MOTOR_CFG_ERR_INVALID : MOTOR_CFG_OK;
}

motor_cfg_status_t motor_cfg_validate_motor(const motor_config_t *m,
                                            const int *reserved, size_t reserved_count,
                                            motor_cfg_motor_report_t *report)
{
    if (!m || !report || (!reserved && reserved_count)) return MOTOR_CFG_ERR_ARG;
    memset(report, 0, sizeof(*report));

    motor_cfg_validate_tmc(&m->tmc, &report->tmc_rejected);
    motor_cfg_validate_limits(&m->limits, &report->limits_rejected);
    motor_cfg_validate_limits_deg(&m->limits_deg, &report->limits_deg_rejected);
    motor_cfg_validate_profile(&m->profile, &report->profile_rejected);
    motor_cfg_validate_pins(&m->pins, &report->pins_rejected, &report->warnings);

    int g[5]; uint32_t f[5];
    pin_arrays(&m->pins, g, f);
    for (int i = 0; i < 5; i++)
        for (size_t k = 0; k < reserved_count; k++)
            if (g[i] >= 0 && g[i] == reserved[k])
                report->pins_rejected |= f[i];

    return (report->tmc_rejected || report->limits_rejected ||
            report->limits_deg_rejected || report->profile_rejected ||
            report->pins_rejected)
           ? MOTOR_CFG_ERR_INVALID : MOTOR_CFG_OK;
}

motor_cfg_status_t motor_cfg_validate_set(const motor_config_set_t *set,
                                          const int *reserved, size_t reserved_count,
                                          motor_cfg_set_report_t *report)
{
    if (!set || !report || (!reserved && reserved_count)) return MOTOR_CFG_ERR_ARG;
    memset(report, 0, sizeof(*report));

    report->schema_ok = (set->schema_version == MOTOR_CONFIG_SCHEMA_VERSION);
    report->count_ok  = (set->count >= 1 && set->count <= MOTOR_CONFIG_MAX_MOTORS);
    report->count     = set->count;

    if (!report->schema_ok) { report->status = MOTOR_CFG_ERR_SCHEMA; return report->status; }
    if (!report->count_ok)  { report->status = MOTOR_CFG_ERR_COUNT;  return report->status; }

    for (uint8_t i = 0; i < set->count; i++) {
        motor_cfg_validate_motor(&set->motor[i], reserved, reserved_count, &report->motor[i]);
        report->warnings |= report->motor[i].warnings;
    }

    for (uint8_t a = 0; a < set->count; a++)
        for (uint8_t b = a + 1; b < set->count; b++) {
            int ga[5], gb[5]; uint32_t fa[5], fb[5];
            pin_arrays(&set->motor[a].pins, ga, fa);
            pin_arrays(&set->motor[b].pins, gb, fb);
            for (int i = 0; i < 5; i++)
                for (int j = 0; j < 5; j++)
                    if (ga[i] >= 0 && ga[i] == gb[j]) {
                        report->motor[a].pins_rejected |= fa[i];
                        report->motor[b].pins_rejected |= fb[j];
                    }
        }

    for (uint8_t i = 0; i < set->count; i++) {
        const motor_cfg_motor_report_t *r = &report->motor[i];
        if (r->tmc_rejected || r->limits_rejected || r->limits_deg_rejected ||
            r->profile_rejected || r->pins_rejected) {
            report->status = MOTOR_CFG_ERR_INVALID;
            return report->status;
        }
    }
    report->status = MOTOR_CFG_OK;
    return report->status;
}