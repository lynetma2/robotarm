//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MOTOR_MANAGER_MOTOR_1 = 0,
    MOTOR_MANAGER_MOTOR_2 = 1,
    MOTOR_MANAGER_COUNT,
} motor_manager_id_t;

/**
 * Initialize both TMC2209 drivers (UART bus, currents, microsteps, backend).
 * Must be called before motor_manager_apply().
 */
esp_err_t motor_manager_init(void);

/**
 * Apply a signed speed (usteps/s) to one motor.
 * speed > 0 = CW, speed < 0 = CCW, speed == 0 = stop.
 *
 * Single-writer discipline: call this from ONE task only (the jog task).
 */
void motor_manager_apply(motor_manager_id_t motor, int32_t speed);

/**
 * True if the motor is not currently stepping / moving.
 * Used later by the config service as an apply interlock.
 */
bool motor_manager_is_idle(motor_manager_id_t motor);

/**
 * @brief Read the current state of the motor driver.
 *
 * Populates `effective` with the best known values.
 * `verified_fields` contains a mask of fields successfully read from the DEVICE.
 * `shadowed_fields` contains a mask of fields read from the manager's SHADOW
 * (for write-only registers like hold_current or microsteps).
 */
typedef struct {
    tmc_settings_t effective;
    uint32_t       verified_fields;
    uint32_t       shadowed_fields;
} motor_manager_report_t;

esp_err_t motor_manager_read_state(motor_manager_id_t motor, motor_manager_report_t *out_report);

/**
 * Apply TMC settings (currents, microsteps, stealthchop) to one motor.
 * Updates the internal shadow state used for readback.
 *
 * Note: applies only the fields the tmc2209 library currently supports
 * (run/hold current, microsteps, stealthchop). hold_delay/tpwmthrs/dir_invert
 * are stored in the shadow but not yet writable via the library.
 */
esp_err_t motor_manager_apply_settings(motor_manager_id_t motor, const tmc_settings_t *settings);

#ifdef __cplusplus
}
#endif