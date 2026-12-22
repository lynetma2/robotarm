//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MOTOR_CONFIG_SCHEMA_VERSION 4u   /* bumped: deg/s profile + limits added */
#define MOTOR_CONFIG_MAX_MOTORS     4u
#define MOTOR_GPIO_UNSET            (-1)

#define MOTOR_MECH_DEFAULT_FULL_STEPS 200u
#define MOTOR_MECH_DEFAULT_GEAR_RATIO 1.0f
#define MOTION_DEFAULT_MIN_SPEED      100

typedef enum {
    MOTOR_CFG_OK = 0,
    MOTOR_CFG_ERR_ARG,
    MOTOR_CFG_ERR_INVALID,
    MOTOR_CFG_ERR_SCHEMA,
    MOTOR_CFG_ERR_COUNT,
} motor_cfg_status_t;

typedef enum {
    TMC_F_RUN_CURRENT  = 1u << 0,
    TMC_F_HOLD_CURRENT = 1u << 1,
    TMC_F_HOLD_DELAY   = 1u << 2,
    TMC_F_MICROSTEPS   = 1u << 3,
    TMC_F_STEALTHCHOP  = 1u << 4,
    TMC_F_TPWMTHRS     = 1u << 5,
    TMC_F_DIR_INVERT   = 1u << 6,
} tmc_field_t;

typedef struct {
    uint16_t run_current_ma;
    uint16_t hold_current_ma;
    uint8_t  hold_delay;
    uint16_t microsteps;
    bool     stealthchop;
    uint32_t tpwmthrs;
    bool     dir_invert;
} tmc_settings_t;

/* ---- LEGACY (transitional): µsteps limits, used only by the old jog stack.
   Removed in the motion step once consumers move to the deg/s fields below. ---- */
typedef enum {
    LIM_F_MAX_SPEED = 1u << 0,
    LIM_F_ACCEL     = 1u << 1,
    LIM_F_MIN_SPEED = 1u << 2,
    LIM_F_DECEL     = 1u << 3,
} limits_field_t;

typedef struct {
    int32_t max_speed_usteps_s;
    int32_t accel_usteps_s2;
    int32_t min_speed_usteps_s;
    int32_t decel_usteps_s2;
} motion_limits_t;

/* ---- NEW canonical config: output-shaft degrees/s ---- */

/* Safety ceiling + pot floor. */
typedef enum {
    LIMDEG_F_MAX_SPEED = 1u << 0,
    LIMDEG_F_MIN_SPEED = 1u << 1,
} limits_deg_field_t;

typedef struct {
    float max_speed_deg_s;   /* hard ceiling, clamps all sources */
    float min_speed_deg_s;   /* pot floor / minimum non-zero speed */
} motion_limits_deg_t;

/* Normal operating behaviour for jog / positioning. */
typedef enum {
    PROF_F_MAX_SPEED = 1u << 0,
    PROF_F_ACCEL     = 1u << 1,
    PROF_F_DECEL     = 1u << 2,
} profile_field_t;

typedef struct {
    float max_speed_deg_s;
    float acceleration_deg_s2;
    float deceleration_deg_s2;
} motion_profile_t;

typedef enum {
    MOTION_BACKEND_STEPDIR = 0,
    MOTION_BACKEND_UART    = 1,
} motion_backend_t;

typedef enum {
    PIN_F_UART_PORT = 1u << 0,
    PIN_F_TX        = 1u << 1,
    PIN_F_RX        = 1u << 2,
    PIN_F_EN        = 1u << 3,
    PIN_F_STEP      = 1u << 4,
    PIN_F_DIR       = 1u << 5,
    PIN_F_BAUD      = 1u << 6,
    PIN_F_NODE_ADDR = 1u << 7,
    PIN_F_R_SENSE   = 1u << 8,
    PIN_F_BACKEND   = 1u << 9,
} pins_field_t;

typedef struct {
    int8_t   uart_port;
    int8_t   tx_gpio, rx_gpio, en_gpio, step_gpio, dir_gpio;
    uint32_t baud_rate;
    uint8_t  node_address;
    uint16_t r_sense_mohm;
    motion_backend_t backend;
} motor_pins_t;

typedef struct {
    uint16_t full_steps_per_rev;
    float    gear_ratio;
} motor_mechanics_t;

typedef enum {
    MECH_F_FULL_STEPS = 1u << 0,
    MECH_F_GEAR_RATIO = 1u << 1,
} mech_field_t;

typedef struct {
    tmc_settings_t      tmc;
    motion_limits_t     limits;      /* LEGACY µsteps — removed in motion step */
    motion_limits_deg_t limits_deg;  /* NEW canonical safety ceiling + pot floor */
    motion_profile_t    profile;     /* NEW canonical operating behaviour */
    motor_pins_t        pins;
    motor_mechanics_t   mechanics;
} motor_config_t;

typedef struct {
    uint32_t       schema_version;
    uint32_t       revision;
    uint8_t        count;
    motor_config_t motor[MOTOR_CONFIG_MAX_MOTORS];
} motor_config_set_t;

typedef enum {
    MOTOR_CFG_WARN_USB_GPIO   = 1u << 0,
    MOTOR_CFG_WARN_UART0      = 1u << 1,
    MOTOR_CFG_WARN_PSRAM_GPIO = 1u << 2,
} motor_cfg_warning_t;

typedef struct {
    uint32_t tmc_rejected;
    uint32_t limits_rejected;       /* legacy */
    uint32_t limits_deg_rejected;   /* new */
    uint32_t profile_rejected;      /* new */
    uint32_t pins_rejected;
    uint32_t warnings;
} motor_cfg_motor_report_t;

typedef struct {
    motor_cfg_status_t       status;
    bool                     schema_ok;
    bool                     count_ok;
    uint8_t                  count;
    motor_cfg_motor_report_t motor[MOTOR_CONFIG_MAX_MOTORS];
    uint32_t                 warnings;
} motor_cfg_set_report_t;

#ifdef __cplusplus
}
#endif