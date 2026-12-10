#include "motor_config_service.h"
#include "motor_config_defaults.h"
#include "motor_config_validate.h"
#include "motor_manager.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "cfg_svc";

static motor_config_set_t s_config;
static const config_store_t *s_store = NULL;
static uint8_t s_default_motor_count = 2;
static void (*s_board_defaults)(motor_config_set_t *) = NULL;
static const int *s_reserved = NULL;
static size_t s_reserved_count = 0;

static void load_defaults(void)
{
    if (s_board_defaults) s_board_defaults(&s_config);
    else motor_cfg_defaults_set(&s_config, s_default_motor_count);
}

static esp_err_t apply_settings_all(void)
{
    for (uint8_t i = 0; i < s_config.count && i < MOTOR_MANAGER_COUNT; i++) {
        esp_err_t err = motor_manager_apply_settings((motor_manager_id_t)i, &s_config.motor[i].tmc);
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}

esp_err_t motor_config_service_init(const motor_config_service_deps_t *deps)
{
    if (deps == NULL || deps->store == NULL) return ESP_ERR_INVALID_ARG;
    s_store = deps->store;
    s_default_motor_count = deps->default_motor_count;
    s_board_defaults = deps->board_defaults;
    s_reserved = deps->reserved_gpios;
    s_reserved_count = deps->reserved_count;

    bool use_defaults = (s_store->load(s_store->ctx, &s_config) != ESP_OK);

    if (!use_defaults) {
        motor_cfg_set_report_t rep;
        if (motor_cfg_validate_set(&s_config, s_reserved, s_reserved_count, &rep) != MOTOR_CFG_OK) {
            ESP_LOGW(TAG, "Stored config invalid (status %d) -> board defaults", rep.status);
            use_defaults = true;
        }
    }

    if (use_defaults) {
        ESP_LOGI(TAG, "Loading board defaults.");
        load_defaults();
        s_store->save(s_store->ctx, &s_config);
    }

    ESP_LOGI(TAG, "Config service ready. Schema v%lu, rev %lu, %u motor(s).",
             (unsigned long)s_config.schema_version,
             (unsigned long)s_config.revision, s_config.count);
    return ESP_OK;
}

esp_err_t motor_config_service_apply_boot(void)
{
    esp_err_t err = motor_manager_init(&s_config);
    if (err == ESP_OK) return ESP_OK;

    ESP_LOGE(TAG, "Init from stored config failed (%s) -> board defaults", esp_err_to_name(err));
    load_defaults();
    s_store->save(s_store->ctx, &s_config);
    return motor_manager_init(&s_config);
}

esp_err_t motor_config_service_get(motor_config_set_t *out)
{
    if (out == NULL) return ESP_ERR_INVALID_ARG;
    *out = s_config;
    return ESP_OK;
}

esp_err_t motor_config_service_get_active_pins(uint8_t motor_index, motor_pins_t *out)
{
    return motor_manager_get_pins((motor_manager_id_t)motor_index, out);
}

bool motor_config_service_reboot_required(void)
{
    for (uint8_t i = 0; i < s_config.count && i < MOTOR_MANAGER_COUNT; i++) {
        motor_pins_t active;
        if (motor_manager_get_pins((motor_manager_id_t)i, &active) != ESP_OK) continue;
        if (memcmp(&active, &s_config.motor[i].pins, sizeof(motor_pins_t)) != 0) return true;
    }
    return false;
}

esp_err_t motor_config_service_commit(void)
{
    if (s_store == NULL) return ESP_ERR_INVALID_STATE;
    esp_err_t err = s_store->save(s_store->ctx, &s_config);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Config committed (rev %lu).", (unsigned long)s_config.revision);
    }
    return err;
}

esp_err_t motor_config_service_reset_defaults(void)
{
    load_defaults();
    s_config.revision++;
    esp_err_t err = motor_config_service_commit();
    if (err != ESP_OK) return err;
    return apply_settings_all();   // runtime: settings only, never re-init pins
}

esp_err_t motor_config_service_update_tmc(uint8_t motor_index, uint32_t field_mask,
                                          const tmc_settings_t *values,
                                          bool apply_now, bool persist,
                                          config_update_result_t *result)
{
    if (result == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));

    if (motor_index >= s_config.count) {
        result->status = ESP_ERR_INVALID_ARG;
        return result->status;
    }

    motor_config_t candidate = s_config.motor[motor_index];
    if (field_mask & TMC_F_RUN_CURRENT)  candidate.tmc.run_current_ma  = values->run_current_ma;
    if (field_mask & TMC_F_HOLD_CURRENT) candidate.tmc.hold_current_ma = values->hold_current_ma;
    if (field_mask & TMC_F_HOLD_DELAY)   candidate.tmc.hold_delay      = values->hold_delay;
    if (field_mask & TMC_F_MICROSTEPS)   candidate.tmc.microsteps      = values->microsteps;
    if (field_mask & TMC_F_STEALTHCHOP)  candidate.tmc.stealthchop     = values->stealthchop;
    if (field_mask & TMC_F_TPWMTHRS)     candidate.tmc.tpwmthrs        = values->tpwmthrs;
    if (field_mask & TMC_F_DIR_INVERT)   candidate.tmc.dir_invert      = values->dir_invert;

    uint32_t rejected = 0;
    if (motor_cfg_validate_tmc(&candidate.tmc, &rejected) != MOTOR_CFG_OK) {
        result->status = ESP_ERR_INVALID_ARG;
        result->rejected_fields = rejected;
        return result->status;
    }

    if (apply_now) {
        if (!motor_manager_is_idle((motor_manager_id_t)motor_index)) {
            result->status = ESP_ERR_INVALID_STATE;
            return result->status;
        }
        esp_err_t err = motor_manager_apply_settings((motor_manager_id_t)motor_index, &candidate.tmc);
        if (err != ESP_OK) { result->status = err; return result->status; }
    }

    s_config.motor[motor_index] = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;
    result->reboot_required = motor_config_service_reboot_required();

    result->status = persist ? motor_config_service_commit() : ESP_OK;
    return result->status;
}