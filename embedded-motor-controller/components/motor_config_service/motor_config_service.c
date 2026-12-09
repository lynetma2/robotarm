//
// Created by 99sun on 09-12-2026.
//

#include "motor_config_service.h"
#include "motor_config_defaults.h"
#include "motor_config_validate.h"
#include "motor_manager.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "cfg_svc";

static uint8_t s_default_motor_count = 2;
static motor_config_set_t s_config;
static const config_store_t *s_store = NULL;

esp_err_t motor_config_service_init(const motor_config_service_deps_t *deps)
{
    if (deps == NULL || deps->store == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    s_store = deps->store;
    s_default_motor_count = deps->default_motor_count;

    // Load config from store; fall back to defaults on first boot / corruption.
    esp_err_t err = s_store->load(s_store->ctx, &s_config);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No valid config in store; loading defaults for %u motor(s).",
                 deps->default_motor_count);
        motor_cfg_defaults_set(&s_config, deps->default_motor_count);
        // Persist the defaults so the next boot loads them directly.
        s_store->save(s_store->ctx, &s_config);
    }

    ESP_LOGI(TAG, "Config service ready. Schema v%lu, rev %lu, %u motor(s).",
             (unsigned long)s_config.schema_version,
             (unsigned long)s_config.revision,
             s_config.count);
    return ESP_OK;
}

esp_err_t motor_config_service_apply_boot(void)
{
    for (uint8_t i = 0; i < s_config.count; i++) {
        if (i >= MOTOR_MANAGER_COUNT) {
            ESP_LOGW(TAG, "Config has more motors than manager supports; stopping at %d.",
                     MOTOR_MANAGER_COUNT);
            break;
        }
        esp_err_t err = motor_manager_apply_settings((motor_manager_id_t)i, &s_config.motor[i].tmc);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to apply settings to motor %u: %s", i, esp_err_to_name(err));
            return err;
        }
    }
    ESP_LOGI(TAG, "Applied boot settings to %u motor(s).", s_config.count);
    return ESP_OK;
}

esp_err_t motor_config_service_get(motor_config_set_t *out)
{
    if (out == NULL) return ESP_ERR_INVALID_ARG;
    *out = s_config;
    return ESP_OK;
}

esp_err_t motor_config_service_commit(void)
{
    if (s_store == NULL) return ESP_ERR_INVALID_STATE;
    esp_err_t err = s_store->save(s_store->ctx, &s_config);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Config committed to store (rev %lu).", (unsigned long)s_config.revision);
    }
    return err;
}

esp_err_t motor_config_service_reset_defaults(void)
{
    motor_cfg_defaults_set(&s_config, s_default_motor_count);
    s_config.revision++;
    esp_err_t err = motor_config_service_commit();
    if (err != ESP_OK) return err;
    return motor_config_service_apply_boot();
}

esp_err_t motor_config_service_update_tmc(uint8_t motor_index,
                                          uint32_t field_mask,
                                          const tmc_settings_t *values,
                                          bool apply_now,
                                          bool persist,
                                          config_update_result_t *result)
{
    if (result == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));

    if (motor_index >= s_config.count) {
        result->status = ESP_ERR_INVALID_ARG;
        return result->status;
    }

    // 1. Build a candidate by merging only the requested fields.
    motor_config_t candidate = s_config.motor[motor_index];
    if (field_mask & TMC_F_RUN_CURRENT)  candidate.tmc.run_current_ma  = values->run_current_ma;
    if (field_mask & TMC_F_HOLD_CURRENT) candidate.tmc.hold_current_ma = values->hold_current_ma;
    if (field_mask & TMC_F_HOLD_DELAY)   candidate.tmc.hold_delay      = values->hold_delay;
    if (field_mask & TMC_F_MICROSTEPS)   candidate.tmc.microsteps      = values->microsteps;
    if (field_mask & TMC_F_STEALTHCHOP)  candidate.tmc.stealthchop     = values->stealthchop;
    if (field_mask & TMC_F_TPWMTHRS)     candidate.tmc.tpwmthrs        = values->tpwmthrs;
    if (field_mask & TMC_F_DIR_INVERT)   candidate.tmc.dir_invert      = values->dir_invert;

    // 2. Validate the candidate.
    uint32_t rejected = 0;
    if (motor_cfg_validate_tmc(&candidate.tmc, &rejected) != MOTOR_CFG_OK) {
        result->status = ESP_ERR_INVALID_ARG;
        result->rejected_fields = rejected;
        return result->status;
    }

    // 3. Apply now if requested (with idle interlock).
    if (apply_now) {
        if (!motor_manager_is_idle((motor_manager_id_t)motor_index)) {
            result->status = ESP_ERR_INVALID_STATE; // motor is moving; refuse
            return result->status;
        }
        esp_err_t err = motor_manager_apply_settings((motor_manager_id_t)motor_index, &candidate.tmc);
        if (err != ESP_OK) {
            result->status = err;
            return result->status;
        }
    }

    // 4. Accept into the in-memory config and bump the revision.
    s_config.motor[motor_index] = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;

    // 5. Persist if requested.
    if (persist) {
        result->status = motor_config_service_commit();
    } else {
        result->status = ESP_OK;
    }
    return result->status;
}

