//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "esp_err.h"
#include "motor_config_types.h"
#include "config_store.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const config_store_t *store;
    uint8_t default_motor_count;
    void (*board_defaults)(motor_config_set_t *out);  // optional
    const int *reserved_gpios;
    size_t reserved_count;
} motor_config_service_deps_t;

esp_err_t motor_config_service_get_active_pins(uint8_t motor_index, motor_pins_t *out);
bool      motor_config_service_reboot_required(void);

/** Result of an update operation. */
typedef struct {
    esp_err_t status;
    uint32_t  rejected_fields;  // tmc_field_t mask of fields that failed validation
    uint32_t  new_revision;     // revision after the update (if accepted)
    bool      reboot_required;  // true if the change needs a reboot to take effect
} config_update_result_t;

/**
 * Initialize the service: load config from the store (or fall back to defaults).
 * Does NOT touch the motors; call apply_boot() after motor_manager is initialized.
 */
esp_err_t motor_config_service_init(const motor_config_service_deps_t *deps);

/** Apply the loaded config's TMC settings to each motor via motor_manager. */
esp_err_t motor_config_service_apply_boot(void);

/** Get a copy of the current (desired) config. */
esp_err_t motor_config_service_get(motor_config_set_t *out);

/** Persist the current in-memory config to the store. */
esp_err_t motor_config_service_commit(void);

/** Reset config to defaults and persist. */
esp_err_t motor_config_service_reset_defaults(void);

/**
 * Update one motor's TMC settings using a field mask.
 * Validates the result; optionally applies to hardware now and/or persists.
 */
esp_err_t motor_config_service_update_tmc(uint8_t motor_index,
                                          uint32_t field_mask,
                                          const tmc_settings_t *values,
                                          bool apply_now,
                                          bool persist,
                                          config_update_result_t *result);

/** Stage a pinout/backend change. Never applies live; requires reboot. */
esp_err_t motor_config_service_update_pins(uint8_t motor_index,
                                           uint32_t field_mask,
                                           const motor_pins_t *values,
                                           config_update_result_t *result);

/** Stage mechanics (steps/rev, gear ratio). Affects derived math only, no reboot needed. */
esp_err_t motor_config_service_update_mechanics(uint8_t motor_index,
                                                uint32_t field_mask,
                                                const motor_mechanics_t *values,
                                                config_update_result_t *result);

esp_err_t motor_config_service_get_limits(uint8_t motor_index, motion_limits_t *out);

/** Most restrictive limits across all motors (used for the physical pot). */
esp_err_t motor_config_service_common_limits(motion_limits_t *out);

/** Largest configured max speed (used for the WiFi/UI clamp). */
int32_t motor_config_service_max_speed_any(void);

/** Stage limits. Applies immediately to the ramp; no reboot, no idle requirement. */
esp_err_t motor_config_service_update_limits(uint8_t motor_index, uint32_t field_mask,
                                             const motion_limits_t *values,
                                             config_update_result_t *result);

/** Persist, then restart after a short delay so the response can flush. */
esp_err_t motor_config_service_request_reboot(void);

#ifdef __cplusplus
}
#endif