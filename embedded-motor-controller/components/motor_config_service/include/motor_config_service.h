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
  uint32_t  rejected_fields;
  uint32_t  new_revision;
  bool      reboot_required;
} config_update_result_t;

/** Initialize: load config (or clear+defaults on the test device). Thread-safe after init. */
esp_err_t motor_config_service_init(const motor_config_service_deps_t *deps);

/** Apply the loaded config's TMC settings to each motor via motor_manager. */
esp_err_t motor_config_service_apply_boot(void);

/** Get a copy of the current (desired) config. */
esp_err_t motor_config_service_get(motor_config_set_t *out);

/** Persist the current in-memory config to the store. */
esp_err_t motor_config_service_commit(void);

/** Reset config to defaults and persist. */
esp_err_t motor_config_service_reset_defaults(void);

/** Update one motor's TMC settings using a field mask. */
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

/** Stage mechanics (steps/rev, gear ratio). */
esp_err_t motor_config_service_update_mechanics(uint8_t motor_index,
                                               uint32_t field_mask,
                                               const motor_mechanics_t *values,
                                               config_update_result_t *result);

/* ---- LEGACY µsteps limits (transitional; removed in motion step) ---- */
esp_err_t motor_config_service_get_limits(uint8_t motor_index, motion_limits_t *out);
esp_err_t motor_config_service_common_limits(motion_limits_t *out);
int32_t motor_config_service_max_speed_any(void);
esp_err_t motor_config_service_update_limits(uint8_t motor_index, uint32_t field_mask,
                                            const motion_limits_t *values,
                                            config_update_result_t *result);

/* ---- NEW deg/s config API ---- */
esp_err_t motor_config_service_get_limits_deg(uint8_t motor_index, motion_limits_deg_t *out);
esp_err_t motor_config_service_update_limits_deg(uint8_t motor_index, uint32_t field_mask,
                                                 const motion_limits_deg_t *values,
                                                 config_update_result_t *result);

esp_err_t motor_config_service_get_profile(uint8_t motor_index, motion_profile_t *out);
/** apply_now is accepted for API parity; live push to motion arrives in the motion step. */
esp_err_t motor_config_service_update_profile(uint8_t motor_index, uint32_t field_mask,
                                              const motion_profile_t *values,
                                              bool apply_now, bool persist,
                                              config_update_result_t *result);

/** Persist, then restart after a short delay so the response can flush. */
esp_err_t motor_config_service_request_reboot(void);

#ifdef __cplusplus
}
#endif