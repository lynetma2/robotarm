//
// Created by 99sun on 10-12-2026.
//

#include "board_profile.h"
#include "motor_config_defaults.h"
#include "app_config.h"

#define BOARD_MOTOR_COUNT 2

void board_profile_defaults(motor_config_set_t *out)
{
    if (!out) return;
    motor_cfg_defaults_set(out, BOARD_MOTOR_COUNT);

    out->motor[0].pins = (motor_pins_t){
        .uart_port = (int8_t)HW_MOT1_UART_PORT,
        .tx_gpio   = (int8_t)HW_MOT1_UART_TX,
        .rx_gpio   = (int8_t)HW_MOT1_UART_RX,
        .en_gpio   = (int8_t)HW_MOT1_EN_GPIO,
        .step_gpio = (int8_t)HW_MOT1_STEP_GPIO,
        .dir_gpio  = (int8_t)HW_MOT1_DIR_GPIO,
        .baud_rate = HW_UART_BAUD,
        .node_address = 0,
        .r_sense_mohm = 110,
        .backend = (HW_MOT1_MOTION_MODE == HW_MOTION_STEPDIR)
                   ? MOTION_BACKEND_STEPDIR : MOTION_BACKEND_UART,
    };
    out->motor[1].pins = (motor_pins_t){
        .uart_port = (int8_t)HW_MOT2_UART_PORT,
        .tx_gpio   = (int8_t)HW_MOT2_UART_TX,
        .rx_gpio   = (int8_t)HW_MOT2_UART_RX,
        .en_gpio   = (int8_t)HW_MOT2_EN_GPIO,
        .step_gpio = (int8_t)HW_MOT2_STEP_GPIO,
        .dir_gpio  = (int8_t)HW_MOT2_DIR_GPIO,
        .baud_rate = HW_UART_BAUD,
        .node_address = 0,
        .r_sense_mohm = 110,
        .backend = (HW_MOT2_MOTION_MODE == HW_MOTION_STEPDIR)
                   ? MOTION_BACKEND_STEPDIR : MOTION_BACKEND_UART,
    };

    for (uint8_t i = 0; i < BOARD_MOTOR_COUNT; i++) {
        out->motor[i].tmc.stealthchop =
            (out->motor[i].pins.backend == MOTION_BACKEND_UART);
        out->motor[i].limits = (motion_limits_t){
            .max_speed_usteps_s = JOG_MAX_SPEED,
            .accel_usteps_s2    = (int32_t)JOG_ACCEL,
            .min_speed_usteps_s = JOG_MIN_SPEED,
            .decel_usteps_s2    = (int32_t)JOG_ACCEL,
        };
    }
}

size_t board_profile_reserved_gpios(int *buf, size_t cap)
{
    const int r[] = { HW_BTN1_GPIO, HW_BTN2_GPIO, HW_BTN3_GPIO, HW_POT_GPIO, HW_RGB_LED_GPIO };
    size_t n = sizeof(r) / sizeof(r[0]);
    if (!buf) return 0;
    if (n > cap) n = cap;
    for (size_t i = 0; i < n; i++) buf[i] = r[i];
    return n;
}