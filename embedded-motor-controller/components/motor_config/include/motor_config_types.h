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

#define MOTOR_CONFIG_SCHEMA_VERSION 1u
#define MOTOR_CONFIG_MAX_MOTORS     4u   /* storage capacity, NOT board truth */
#define MOTOR_GPIO_UNSET            (-1)

typedef enum {
    MOTOR_CFG_OK = 0,
    MOTOR_CFG_ERR_ARG,      /* NULL pointer / bad argument */
    MOTOR_CFG_ERR_INVALID,  /* fields rejected; see masks */
    MOTOR_CFG_ERR_SCHEMA,   /* unknown schema_version */
    MOTOR_CFG_ERR_COUNT,    /* motor count outside 1..MAX */
} motor_cfg_status_t;

/* ---- Concern 1: chip registers ---- */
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
    uint16_t hold_current_ma;   /* 0 = freewheel when stopped, allowed */
    uint8_t  hold_delay;        /* IHOLDDELAY, 4-bit field */
    uint16_t microsteps;        /* 1,2,4,...,256 */
    bool     stealthchop;
    uint32_t tpwmthrs;          /* 20-bit field */
    bool     dir_invert;
} tmc_settings_t;

/* ---- Concern 2: application policy ---- */
typedef enum {
    LIM_F_MAX_SPEED = 1u << 0,
    LIM_F_ACCEL     = 1u << 1,
} limits_field_t;

typedef struct {
    int32_t max_speed_usteps_s;
    int32_t accel_usteps_s2;
} motion_limits_t;

/* ---- Concern 3: board wiring ---- */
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
    int8_t   uart_port;         /* 0..2 on ESP32-S3 */
    int8_t   tx_gpio, rx_gpio, en_gpio, step_gpio, dir_gpio;
    uint32_t baud_rate;
    uint8_t  node_address;      /* TMC2209: 0..3 */
    uint16_t r_sense_mohm;      /* physical board property */
    motion_backend_t backend;
} motor_pins_t;

/* ---- The unit: ONE motor under test. No identity, no count. ---- */
typedef struct {
    tmc_settings_t  tmc;
    motion_limits_t limits;
    motor_pins_t    pins;
} motor_config_t;

/* ---- The persisted document: a collection + storage metadata ---- */
typedef struct {
    uint32_t       schema_version;
    uint32_t       revision;      /* ++ per accepted commit (service layer) */
    uint8_t        count;         /* how many motors this bench describes */
    motor_config_t motor[MOTOR_CONFIG_MAX_MOTORS];
} motor_config_set_t;

/* ---- Validation results ---- */
typedef enum {
    MOTOR_CFG_WARN_USB_GPIO = 1u << 0,  /* GPIO 19/20 = USB-Serial-JTAG */
    MOTOR_CFG_WARN_UART0    = 1u << 1,  /* UART0 is usually the console */
    MOTOR_CFG_WARN_PSRAM_GPIO = 1u << 2,   // 33..37: only reserved on octal-PSRAM modules
} motor_cfg_warning_t;

typedef struct {
    uint32_t tmc_rejected;     /* tmc_field_t mask */
    uint32_t limits_rejected;  /* limits_field_t mask */
    uint32_t pins_rejected;    /* pins_field_t mask */
    uint32_t warnings;         /* motor_cfg_warning_t mask */
} motor_cfg_motor_report_t;

typedef struct {
    motor_cfg_status_t       status;
    bool                     schema_ok;
    bool                     count_ok;
    uint8_t                  count;
    motor_cfg_motor_report_t motor[MOTOR_CONFIG_MAX_MOTORS];
    uint32_t                 warnings;   /* OR of all per-motor warnings */
} motor_cfg_set_report_t;

#ifdef __cplusplus
}
#endif