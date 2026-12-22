//
// Created by 99sun on 22-12-2026.
//

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOTION_MOTOR_1_BIT  (1u << 0)
#define MOTION_MOTOR_2_BIT  (1u << 1)
#define MOTION_MOTOR_BOTH   (MOTION_MOTOR_1_BIT | MOTION_MOTOR_2_BIT)
#define MOTION_MOTOR_COUNT  2

typedef struct {
    double angle_deg;        // output-shaft degrees, relative to zero reference
    float  velocity_deg_s;   // signed output-shaft velocity
    bool   moving;
} motion_motor_feedback_t;

typedef struct {
    motion_motor_feedback_t m[MOTION_MOTOR_COUNT];
} motion_feedback_t;

esp_err_t motion_controller_init(void);
void      motion_controller_start(void);

/** Profile-speed jog (new contract). Refreshes the dead-man heartbeat. */
esp_err_t motion_controller_jog(uint8_t motor_mask, int8_t direction);

/** LEGACY transitional: direct velocity command (µsteps/s), used by the jog shim. */
esp_err_t motion_controller_set_velocity(uint8_t motor_mask, int32_t speed_usteps_s);

/** Controlled stop using configured deceleration. */
esp_err_t motion_controller_stop(uint8_t motor_mask);

/** Immediate halt, EN held (refactorable later). */
esp_err_t motion_controller_emergency_stop(uint8_t motor_mask);

esp_err_t motion_controller_move_to(uint8_t motor_mask, double angle_deg);
esp_err_t motion_controller_move_by(uint8_t motor_mask, double angle_deg);

/** Re-reference position to zero. Returns ESP_ERR_INVALID_STATE if moving. */
esp_err_t motion_controller_set_zero(uint8_t motor_mask);

void motion_controller_get_feedback(motion_feedback_t *out);
bool motion_controller_is_idle(uint8_t motor_mask);

#ifdef __cplusplus
}
#endif