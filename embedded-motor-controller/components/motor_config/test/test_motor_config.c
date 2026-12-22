//
// Created by 99sun on 09-12-2026.
//

#include <stdio.h>
#include "motor_config_types.h"
#include "motor_config_validate.h"
#include "motor_config_defaults.h"
#include "motor_config_derive.h"

static int g_failures = 0;
#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failures++; } \
} while (0)

/* ---------- helpers ---------- */

static tmc_settings_t good_tmc(void)
{
    return (tmc_settings_t){
        .run_current_ma = 800, .hold_current_ma = 400, .hold_delay = 6,
        .microsteps = 16, .stealthchop = false, .tpwmthrs = 0, .dir_invert = false,
    };
}

static motion_limits_t good_limits(void)
{
    return (motion_limits_t){
        .max_speed_usteps_s = 16000, .accel_usteps_s2 = 8000,
        .min_speed_usteps_s = 100, .decel_usteps_s2 = 8000,
    };
}

static motion_limits_deg_t good_limits_deg(void)
{
    return (motion_limits_deg_t){ .max_speed_deg_s = 720.0f, .min_speed_deg_s = 10.0f };
}

static motion_profile_t good_profile(void)
{
    return (motion_profile_t){
        .max_speed_deg_s = 360.0f, .acceleration_deg_s2 = 720.0f, .deceleration_deg_s2 = 720.0f,
    };
}

static motor_pins_t good_pins(void)
{
    return (motor_pins_t){
        .uart_port = 1, .tx_gpio = 4, .rx_gpio = 5, .en_gpio = 6,
        .step_gpio = 7, .dir_gpio = 8, .baud_rate = 115200,
        .node_address = 0, .r_sense_mohm = 110, .backend = MOTION_BACKEND_STEPDIR,
    };
}

static motor_config_t good_motor(void)
{
    return (motor_config_t){
        .tmc = good_tmc(), .limits = good_limits(),
        .limits_deg = good_limits_deg(), .profile = good_profile(),
        .pins = good_pins(),
        .mechanics = { .full_steps_per_rev = 200, .gear_ratio = 1.0f },
    };
}

static motor_config_set_t good_set(void)
{
    motor_config_set_t s;
    motor_cfg_defaults_set(&s, 2);
    s.motor[0].pins = good_pins();
    s.motor[1].pins = good_pins();
    s.motor[1].pins.uart_port = 2;
    s.motor[1].pins.tx_gpio = 11; s.motor[1].pins.rx_gpio = 12; s.motor[1].pins.en_gpio = 13;
    s.motor[1].pins.step_gpio = 14; s.motor[1].pins.dir_gpio = 15;
    return s;
}

/* ---------- chip registers ---------- */

static void test_tmc(void)
{
    uint32_t bad;
    tmc_settings_t s = good_tmc();
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_OK && bad == 0);

    s = good_tmc(); s.microsteps = 0;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_MICROSTEPS));
    s = good_tmc(); s.microsteps = 3;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_MICROSTEPS));
    s = good_tmc(); s.microsteps = 512;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_MICROSTEPS));
    s = good_tmc(); s.microsteps = 1;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_OK);
    s = good_tmc(); s.microsteps = 256;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_OK);

    s = good_tmc(); s.hold_current_ma = 900;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_HOLD_CURRENT));
    s = good_tmc(); s.hold_current_ma = 0;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_OK);
    s = good_tmc(); s.run_current_ma = 0;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_RUN_CURRENT));
    s = good_tmc(); s.run_current_ma = 2500;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_RUN_CURRENT));
    s = good_tmc(); s.hold_delay = 16;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_HOLD_DELAY));
    s = good_tmc(); s.tpwmthrs = 0x100000;
    CHECK(motor_cfg_validate_tmc(&s, &bad) == MOTOR_CFG_ERR_INVALID && (bad & TMC_F_TPWMTHRS));

    CHECK(motor_cfg_validate_tmc(NULL, &bad) == MOTOR_CFG_ERR_ARG);
}

/* ---------- legacy µsteps limits ---------- */

static void test_limits(void)
{
    uint32_t bad;
    motion_limits_t l = good_limits();
    CHECK(motor_cfg_validate_limits(&l, &bad) == MOTOR_CFG_OK && bad == 0);

    l = good_limits(); l.max_speed_usteps_s = 0;
    CHECK(motor_cfg_validate_limits(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIM_F_MAX_SPEED));
    l = good_limits(); l.max_speed_usteps_s = 500001;
    CHECK(motor_cfg_validate_limits(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIM_F_MAX_SPEED));
    l = good_limits(); l.accel_usteps_s2 = 0;
    CHECK(motor_cfg_validate_limits(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIM_F_ACCEL));
    l = good_limits(); l.decel_usteps_s2 = 0;
    CHECK(motor_cfg_validate_limits(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIM_F_DECEL));

    CHECK(motor_cfg_validate_limits(NULL, &bad) == MOTOR_CFG_ERR_ARG);
}

/* ---------- new deg/s limits + profile ---------- */

static void test_limits_deg(void)
{
    uint32_t bad;
    motion_limits_deg_t l = good_limits_deg();
    CHECK(motor_cfg_validate_limits_deg(&l, &bad) == MOTOR_CFG_OK && bad == 0);

    l = good_limits_deg(); l.max_speed_deg_s = 0.0f;
    CHECK(motor_cfg_validate_limits_deg(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIMDEG_F_MAX_SPEED));
    l = good_limits_deg(); l.min_speed_deg_s = 720.0f; /* == max */
    CHECK(motor_cfg_validate_limits_deg(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIMDEG_F_MIN_SPEED));
    l = good_limits_deg(); l.min_speed_deg_s = -1.0f;
    CHECK(motor_cfg_validate_limits_deg(&l, &bad) == MOTOR_CFG_ERR_INVALID && (bad & LIMDEG_F_MIN_SPEED));

    CHECK(motor_cfg_validate_limits_deg(NULL, &bad) == MOTOR_CFG_ERR_ARG);
}

static void test_profile(void)
{
    uint32_t bad;
    motion_profile_t p = good_profile();
    CHECK(motor_cfg_validate_profile(&p, &bad) == MOTOR_CFG_OK && bad == 0);

    p = good_profile(); p.max_speed_deg_s = 0.0f;
    CHECK(motor_cfg_validate_profile(&p, &bad) == MOTOR_CFG_ERR_INVALID && (bad & PROF_F_MAX_SPEED));
    p = good_profile(); p.acceleration_deg_s2 = 0.0f;
    CHECK(motor_cfg_validate_profile(&p, &bad) == MOTOR_CFG_ERR_INVALID && (bad & PROF_F_ACCEL));
    p = good_profile(); p.deceleration_deg_s2 = -5.0f;
    CHECK(motor_cfg_validate_profile(&p, &bad) == MOTOR_CFG_ERR_INVALID && (bad & PROF_F_DECEL));

    CHECK(motor_cfg_validate_profile(NULL, &bad) == MOTOR_CFG_ERR_ARG);
}

/* ---------- conversions ---------- */

static void test_derive(void)
{
    tmc_settings_t t = good_tmc();           /* microsteps 16 */
    motor_mechanics_t m = { .full_steps_per_rev = 200, .gear_ratio = 1.0f };

    /* k = 200*16*1/360 = 8.8889 usteps per output deg */
    float k = motor_usteps_per_output_deg(&t, &m);
    CHECK(k > 8.88f && k < 8.90f);

    float u = motor_deg_s_to_usteps_s(360.0f, &t, &m);   /* one output rev/s -> 3200 usteps/s */
    CHECK(u > 3199.0f && u < 3201.0f);

    float d = motor_usteps_s_to_deg_s(3200, &t, &m);
    CHECK(d > 359.9f && d < 360.1f);

    double deg = motor_steps_to_output_deg(3200, &t, &m);
    CHECK(deg > 359.9 && deg < 360.1);

    int64_t steps = motor_output_deg_to_steps(360.0, &t, &m);
    CHECK(steps == 3200);

    /* gear ratio 2 doubles the steps per output degree */
    m.gear_ratio = 2.0f;
    CHECK(motor_output_deg_to_steps(360.0, &t, &m) == 6400);

    /* invalid mechanics -> 0 */
    m.gear_ratio = 0.0f;
    CHECK(motor_usteps_per_output_deg(&t, &m) == 0.0f);
    CHECK(motor_output_deg_to_steps(360.0, &t, &m) == 0);
}

/* ---------- board wiring ---------- */

static void test_pins(void)
{
    uint32_t bad, warn;
    motor_pins_t p = good_pins();
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_OK && bad == 0 && warn == 0);

    p = good_pins(); p.tx_gpio = 22;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_TX));
    p = good_pins(); p.tx_gpio = 27;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_TX));
    p = good_pins(); p.en_gpio = 0;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_EN));
    p = good_pins(); p.step_gpio = 19;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_OK && (warn & MOTOR_CFG_WARN_USB_GPIO));
    p = good_pins(); p.uart_port = 0;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_OK && (warn & MOTOR_CFG_WARN_UART0));
    p = good_pins(); p.uart_port = 3;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_UART_PORT));
    p = good_pins(); p.baud_rate = 1234;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_BAUD));
    p = good_pins(); p.node_address = 4;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_NODE_ADDR));
    p = good_pins(); p.r_sense_mohm = 5;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_R_SENSE));
    p = good_pins(); p.backend = (motion_backend_t)9;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID && (bad & PIN_F_BACKEND));
    p = good_pins(); p.tx_gpio = p.rx_gpio;
    CHECK(motor_cfg_validate_pins(&p, &bad, &warn) == MOTOR_CFG_ERR_INVALID
          && (bad & PIN_F_TX) && (bad & PIN_F_RX));

    CHECK(motor_cfg_validate_pins(NULL, &bad, &warn) == MOTOR_CFG_ERR_ARG);
}

/* ---------- one motor + reserved pins ---------- */

static void test_motor(void)
{
    motor_cfg_motor_report_t r;
    const int reserved[] = { 1, 2, 9, 10 };

    motor_config_t m = good_motor();
    CHECK(motor_cfg_validate_motor(&m, reserved, 4, &r) == MOTOR_CFG_OK);

    m = good_motor(); m.pins.dir_gpio = 9;
    CHECK(motor_cfg_validate_motor(&m, reserved, 4, &r) == MOTOR_CFG_ERR_INVALID);
    CHECK(r.pins_rejected & PIN_F_DIR);

    CHECK(motor_cfg_validate_motor(NULL, NULL, 0, &r) == MOTOR_CFG_ERR_ARG);
}

/* ---------- whole document ---------- */

static void test_set(void)
{
    motor_cfg_set_report_t r;
    const int reserved[] = { 1, 2, 9, 10 };

    motor_config_set_t s = good_set();
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_OK);
    CHECK(r.schema_ok && r.count_ok && r.warnings == 0);

    s = good_set(); s.motor[1].pins.step_gpio = s.motor[0].pins.step_gpio;
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_ERR_INVALID);
    CHECK((r.motor[0].pins_rejected & PIN_F_STEP) && (r.motor[1].pins_rejected & PIN_F_STEP));

    s = good_set(); s.motor[1].pins.dir_gpio = 9;
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_ERR_INVALID);
    CHECK(r.motor[1].pins_rejected & PIN_F_DIR);

    s = good_set(); s.motor[0].pins.step_gpio = 19;
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_OK);
    CHECK(r.warnings & MOTOR_CFG_WARN_USB_GPIO);

    s = good_set(); s.schema_version = 99;
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_ERR_SCHEMA && !r.schema_ok);

    s = good_set(); s.count = 0;
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_ERR_COUNT);
    s = good_set(); s.count = MOTOR_CONFIG_MAX_MOTORS + 1;
    CHECK(motor_cfg_validate_set(&s, reserved, 4, &r) == MOTOR_CFG_ERR_COUNT);

    CHECK(motor_cfg_validate_set(NULL, NULL, 0, &r) == MOTOR_CFG_ERR_ARG);
}

/* ---------- defaults ---------- */

static void test_defaults(void)
{
    motor_config_t m;
    motor_cfg_defaults_motor(&m);
    uint32_t bad;
    CHECK(motor_cfg_validate_tmc(&m.tmc, &bad) == MOTOR_CFG_OK && bad == 0);
    CHECK(motor_cfg_validate_limits(&m.limits, &bad) == MOTOR_CFG_OK && bad == 0);
    CHECK(motor_cfg_validate_limits_deg(&m.limits_deg, &bad) == MOTOR_CFG_OK && bad == 0);
    CHECK(motor_cfg_validate_profile(&m.profile, &bad) == MOTOR_CFG_OK && bad == 0);

    motor_cfg_motor_report_t mr;
    CHECK(motor_cfg_validate_motor(&m, NULL, 0, &mr) == MOTOR_CFG_ERR_INVALID); /* pins unset */
    CHECK(mr.tmc_rejected == 0 && mr.limits_rejected == 0);
    CHECK(mr.limits_deg_rejected == 0 && mr.profile_rejected == 0);
    CHECK(mr.pins_rejected & PIN_F_TX);

    motor_config_set_t d;
    CHECK(motor_cfg_defaults_set(&d, 2) == MOTOR_CFG_OK);
    motor_cfg_set_report_t r;
    CHECK(motor_cfg_validate_set(&d, NULL, 0, &r) == MOTOR_CFG_ERR_INVALID);
    CHECK(r.motor[0].tmc_rejected == 0 && r.motor[0].limits_rejected == 0);
    CHECK(r.motor[0].pins_rejected & PIN_F_TX);

    CHECK(motor_cfg_defaults_set(&d, 0) == MOTOR_CFG_ERR_ARG);
    CHECK(motor_cfg_defaults_set(&d, MOTOR_CONFIG_MAX_MOTORS + 1) == MOTOR_CFG_ERR_ARG);
}

int main(void)
{
    test_tmc();
    test_limits();
    test_limits_deg();
    test_profile();
    test_derive();
    test_pins();
    test_motor();
    test_set();
    test_defaults();
    if (g_failures) { printf("%d check(s) FAILED\n", g_failures); return 1; }
    printf("All checks passed\n");
    return 0;
}