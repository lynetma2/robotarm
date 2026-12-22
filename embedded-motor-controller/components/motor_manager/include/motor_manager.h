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

/** Bring up drivers using the given config (pins + backend + TMC settings). */
esp_err_t motor_manager_init(const motor_config_set_t *cfg);

void motor_manager_apply(motor_manager_id_t motor, int32_t speed);
bool motor_manager_is_idle(motor_manager_id_t motor);

esp_err_t motor_manager_apply_settings(motor_manager_id_t motor, const tmc_settings_t *settings);

/** The pins/backend actually used at init (the "active" hardware config). */
esp_err_t motor_manager_get_pins(motor_manager_id_t motor, motor_pins_t *out);

/**
 * Cumulative signed microstep position for the STEP/DIR backend.
 * Returns ESP_ERR_NOT_SUPPORTED for the UART backend (its position is derived
 * by velocity integration in the motion controller, not counted here).
 */
esp_err_t motor_manager_get_position(motor_manager_id_t motor, int64_t *out_steps);

typedef struct {
    tmc_settings_t effective;
    uint32_t       verified_fields;
    uint32_t       shadowed_fields;
} motor_manager_report_t;

esp_err_t motor_manager_read_state(motor_manager_id_t motor, motor_manager_report_t *out_report);

#ifdef __cplusplus
}
#endif