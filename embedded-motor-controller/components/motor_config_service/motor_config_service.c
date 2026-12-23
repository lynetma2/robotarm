#include "motor_config_service.h"
#include "motor_config_defaults.h"
#include "motor_config_validate.h"
#include "motor_manager.h"
#include "esp_log.h"
#include <string.h>
#include "esp_timer.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "cfg_svc";

static motor_config_set_t s_config;
static const config_store_t *s_store = NULL;
static uint8_t s_default_motor_count = 2;
static void (*s_board_defaults)(motor_config_set_t *) = NULL;
static const int *s_reserved = NULL;
static size_t s_reserved_count = 0;
static esp_timer_handle_t s_reboot_timer = NULL;
static SemaphoreHandle_t s_mutex = NULL;

#define LOCK()   do { if (s_mutex) xSemaphoreTake(s_mutex, portMAX_DELAY); } while (0)
#define UNLOCK() do { if (s_mutex) xSemaphoreGive(s_mutex); } while (0)

static void reboot_cb(void *arg) { (void)arg; esp_restart(); }

static void load_defaults(void)
{
    if (s_board_defaults) s_board_defaults(&s_config);
    else motor_cfg_defaults_set(&s_config, s_default_motor_count);
}

/* Compare semantic pin fields only — never memcmp (struct padding differs). */
static bool pins_equal(const motor_pins_t *a, const motor_pins_t *b)
{
    return a->uart_port == b->uart_port && a->tx_gpio == b->tx_gpio &&
           a->rx_gpio == b->rx_gpio && a->en_gpio == b->en_gpio &&
           a->step_gpio == b->step_gpio && a->dir_gpio == b->dir_gpio &&
           a->baud_rate == b->baud_rate && a->node_address == b->node_address &&
           a->r_sense_mohm == b->r_sense_mohm && a->backend == b->backend;
}

/* Caller holds s_mutex. */
static bool reboot_required_locked(void)
{
    for (uint8_t i = 0; i < s_config.count && i < MOTOR_MANAGER_COUNT; i++) {
        motor_pins_t active;
        if (motor_manager_get_pins((motor_manager_id_t)i, &active) != ESP_OK) continue;
        if (!pins_equal(&active, &s_config.motor[i].pins)) return true;
    }
    return false;
}

/* Caller holds s_mutex. */
static esp_err_t commit_locked(void)
{
    if (s_store == NULL) return ESP_ERR_INVALID_STATE;
    esp_err_t err = s_store->save(s_store->ctx, &s_config);
    if (err == ESP_OK) ESP_LOGI(TAG, "Config committed (rev %lu).", (unsigned long)s_config.revision);
    return err;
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

    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == NULL) return ESP_ERR_NO_MEM;
    }

    bool use_defaults = (s_store->load(s_store->ctx, &s_config) != ESP_OK);

    if (!use_defaults) {
        motor_cfg_set_report_t rep;
        if (motor_cfg_validate_set(&s_config, s_reserved, s_reserved_count, &rep) != MOTOR_CFG_OK) {
            ESP_LOGW(TAG, "Stored config invalid (status %d) -> board defaults", rep.status);
            use_defaults = true;
        }
    }

    if (use_defaults) {
        ESP_LOGI(TAG, "Clearing stored config and loading board defaults.");
        if (s_store->erase) s_store->erase(s_store->ctx);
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
    LOCK();
    esp_err_t err = motor_manager_init(&s_config);
    if (err == ESP_OK) { UNLOCK(); return ESP_OK; }

    ESP_LOGE(TAG, "Init from stored config failed (%s) -> board defaults", esp_err_to_name(err));
    load_defaults();
    s_store->save(s_store->ctx, &s_config);
    err = motor_manager_init(&s_config);
    UNLOCK();
    return err;
}

esp_err_t motor_config_service_get(motor_config_set_t *out)
{
    if (out == NULL) return ESP_ERR_INVALID_ARG;
    LOCK();
    *out = s_config;
    UNLOCK();
    return ESP_OK;
}

esp_err_t motor_config_service_get_active_pins(uint8_t motor_index, motor_pins_t *out)
{
    return motor_manager_get_pins((motor_manager_id_t)motor_index, out);
}

bool motor_config_service_reboot_required(void)
{
    LOCK();
    bool r = reboot_required_locked();
    UNLOCK();
    return r;
}

esp_err_t motor_config_service_commit(void)
{
    LOCK();
    esp_err_t err = commit_locked();
    UNLOCK();
    return err;
}

esp_err_t motor_config_service_reset_defaults(void)
{
    LOCK();
    load_defaults();
    s_config.revision++;
    esp_err_t err = commit_locked();
    UNLOCK();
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
    if (motor_index >= s_config.count) { result->status = ESP_ERR_INVALID_ARG; return result->status; }

    LOCK();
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
        UNLOCK();
        return result->status;
    }

    if (apply_now) {
        if (!motor_manager_is_idle((motor_manager_id_t)motor_index)) {
            result->status = ESP_ERR_INVALID_STATE;
            UNLOCK();
            return result->status;
        }
        esp_err_t err = motor_manager_apply_settings((motor_manager_id_t)motor_index, &candidate.tmc);
        if (err != ESP_OK) { result->status = err; UNLOCK(); return result->status; }
    }

    s_config.motor[motor_index] = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;
    result->reboot_required = reboot_required_locked();
    result->status = persist ? commit_locked() : ESP_OK;
    UNLOCK();
    return result->status;
}

esp_err_t motor_config_service_update_mechanics(uint8_t motor_index, uint32_t field_mask,
                                                const motor_mechanics_t *values,
                                                config_update_result_t *result)
{
    if (result == NULL || values == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));
    if (motor_index >= s_config.count || field_mask == 0) { result->status = ESP_ERR_INVALID_ARG; return result->status; }

    LOCK();
    motor_config_set_t candidate = s_config;
    motor_mechanics_t *m = &candidate.motor[motor_index].mechanics;
    if (field_mask & MECH_F_FULL_STEPS) m->full_steps_per_rev = values->full_steps_per_rev;
    if (field_mask & MECH_F_GEAR_RATIO) m->gear_ratio         = values->gear_ratio;

    if (m->full_steps_per_rev == 0 || m->full_steps_per_rev > 4096 ||
        m->gear_ratio <= 0.0f || m->gear_ratio > 1000.0f) {
        ESP_LOGW(TAG, "Rejected mechanics: steps/rev=%u gear=%.3f",
                 m->full_steps_per_rev, (double)m->gear_ratio);
        result->status = ESP_ERR_INVALID_ARG;
        UNLOCK();
        return result->status;
    }

    motor_cfg_set_report_t rep;
    if (motor_cfg_validate_set(&candidate, s_reserved, s_reserved_count, &rep) != MOTOR_CFG_OK) {
        result->status = ESP_ERR_INVALID_ARG;
        UNLOCK();
        return result->status;
    }

    s_config = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;
    result->reboot_required = reboot_required_locked();
    result->status = commit_locked();
    UNLOCK();
    ESP_LOGI(TAG, "Mechanics staged for motor %u (rev %lu)", motor_index, (unsigned long)s_config.revision);
    return result->status;
}

esp_err_t motor_config_service_update_pins(uint8_t motor_index, uint32_t field_mask,
                                           const motor_pins_t *values,
                                           config_update_result_t *result)
{
    if (result == NULL || values == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));
    if (motor_index >= s_config.count || field_mask == 0) { result->status = ESP_ERR_INVALID_ARG; return result->status; }

    LOCK();
    motor_config_set_t candidate = s_config;
    motor_pins_t *p = &candidate.motor[motor_index].pins;
    if (field_mask & PIN_F_UART_PORT) p->uart_port    = values->uart_port;
    if (field_mask & PIN_F_TX)        p->tx_gpio      = values->tx_gpio;
    if (field_mask & PIN_F_RX)        p->rx_gpio      = values->rx_gpio;
    if (field_mask & PIN_F_EN)        p->en_gpio      = values->en_gpio;
    if (field_mask & PIN_F_STEP)      p->step_gpio    = values->step_gpio;
    if (field_mask & PIN_F_DIR)       p->dir_gpio     = values->dir_gpio;
    if (field_mask & PIN_F_BAUD)      p->baud_rate    = values->baud_rate;
    if (field_mask & PIN_F_NODE_ADDR) p->node_address = values->node_address;
    if (field_mask & PIN_F_R_SENSE)   p->r_sense_mohm = values->r_sense_mohm;
    if (field_mask & PIN_F_BACKEND)   p->backend      = values->backend;

    motor_cfg_set_report_t rep;
    if (motor_cfg_validate_set(&candidate, s_reserved, s_reserved_count, &rep) != MOTOR_CFG_OK) {
        uint32_t rej = 0;
        for (uint8_t i = 0; i < candidate.count; i++) {
            if (rep.motor[i].pins_rejected)
                ESP_LOGW(TAG, "motor %u pins rejected: mask 0x%lx", i, (unsigned long)rep.motor[i].pins_rejected);
            rej |= rep.motor[i].pins_rejected;
        }
        result->status = ESP_ERR_INVALID_ARG;
        result->rejected_fields = rej;
        UNLOCK();
        return result->status;
    }

    s_config = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;
    result->reboot_required = reboot_required_locked();
    result->status = commit_locked();
    UNLOCK();
    ESP_LOGI(TAG, "Pinout staged for motor %u (rev %lu, reboot=%d)",
             motor_index, (unsigned long)s_config.revision, result->reboot_required);
    return result->status;
}

esp_err_t motor_config_service_request_reboot(void)
{
    LOCK();
    esp_err_t err = commit_locked();
    UNLOCK();
    if (err != ESP_OK) return err;

    if (s_reboot_timer == NULL) {
        const esp_timer_create_args_t args = { .callback = &reboot_cb, .name = "cfg_reboot" };
        err = esp_timer_create(&args, &s_reboot_timer);
        if (err != ESP_OK) return err;
    }
    esp_timer_stop(s_reboot_timer);
    ESP_LOGW(TAG, "Reboot requested — restarting in 600 ms");
    return esp_timer_start_once(s_reboot_timer, 600 * 1000);
}

/* ---- LEGACY µsteps limits ---- */

esp_err_t motor_config_service_get_limits(uint8_t motor_index, motion_limits_t *out)
{
    if (out == NULL || motor_index >= s_config.count) return ESP_ERR_INVALID_ARG;
    LOCK();
    *out = s_config.motor[motor_index].limits;
    UNLOCK();
    return ESP_OK;
}

esp_err_t motor_config_service_common_limits(motion_limits_t *out)
{
    if (out == NULL || s_config.count == 0) return ESP_ERR_INVALID_ARG;
    LOCK();
    motion_limits_t r = s_config.motor[0].limits;
    for (uint8_t i = 1; i < s_config.count; i++) {
        const motion_limits_t *l = &s_config.motor[i].limits;
        if (l->max_speed_usteps_s < r.max_speed_usteps_s) r.max_speed_usteps_s = l->max_speed_usteps_s;
        if (l->accel_usteps_s2    < r.accel_usteps_s2)    r.accel_usteps_s2    = l->accel_usteps_s2;
        if (l->decel_usteps_s2    < r.decel_usteps_s2)    r.decel_usteps_s2    = l->decel_usteps_s2;
        if (l->min_speed_usteps_s > r.min_speed_usteps_s) r.min_speed_usteps_s = l->min_speed_usteps_s;
    }
    *out = r;
    UNLOCK();
    return ESP_OK;
}

int32_t motor_config_service_max_speed_any(void)
{
    LOCK();
    int32_t m = 0;
    for (uint8_t i = 0; i < s_config.count; i++)
        if (s_config.motor[i].limits.max_speed_usteps_s > m) m = s_config.motor[i].limits.max_speed_usteps_s;
    UNLOCK();
    return m;
}

esp_err_t motor_config_service_update_limits(uint8_t motor_index, uint32_t field_mask,
                                             const motion_limits_t *values,
                                             config_update_result_t *result)
{
    if (result == NULL || values == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));
    if (motor_index >= s_config.count || field_mask == 0) { result->status = ESP_ERR_INVALID_ARG; return result->status; }

    LOCK();
    motor_config_set_t candidate = s_config;
    motion_limits_t *l = &candidate.motor[motor_index].limits;
    if (field_mask & LIM_F_MAX_SPEED) l->max_speed_usteps_s = values->max_speed_usteps_s;
    if (field_mask & LIM_F_ACCEL)     l->accel_usteps_s2    = values->accel_usteps_s2;
    if (field_mask & LIM_F_MIN_SPEED) l->min_speed_usteps_s = values->min_speed_usteps_s;
    if (field_mask & LIM_F_DECEL)     l->decel_usteps_s2    = values->decel_usteps_s2;

    motor_cfg_set_report_t rep;
    if (motor_cfg_validate_set(&candidate, s_reserved, s_reserved_count, &rep) != MOTOR_CFG_OK) {
        result->status = ESP_ERR_INVALID_ARG;
        result->rejected_fields = rep.motor[motor_index].limits_rejected;
        UNLOCK();
        return result->status;
    }

    s_config = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;
    result->reboot_required = reboot_required_locked();
    result->status = commit_locked();
    UNLOCK();
    return result->status;
}

/* ---- NEW deg/s config ---- */

esp_err_t motor_config_service_get_limits_deg(uint8_t motor_index, motion_limits_deg_t *out)
{
    if (out == NULL || motor_index >= s_config.count) return ESP_ERR_INVALID_ARG;
    LOCK();
    *out = s_config.motor[motor_index].limits_deg;
    UNLOCK();
    return ESP_OK;
}

esp_err_t motor_config_service_update_limits_deg(uint8_t motor_index, uint32_t field_mask,
                                                 const motion_limits_deg_t *values,
                                                 config_update_result_t *result)
{
    if (result == NULL || values == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));
    if (motor_index >= s_config.count || field_mask == 0) { result->status = ESP_ERR_INVALID_ARG; return result->status; }

    LOCK();
    motor_config_set_t candidate = s_config;
    motion_limits_deg_t *l = &candidate.motor[motor_index].limits_deg;
    if (field_mask & LIMDEG_F_MAX_SPEED) l->max_speed_deg_s = values->max_speed_deg_s;
    if (field_mask & LIMDEG_F_MIN_SPEED) l->min_speed_deg_s = values->min_speed_deg_s;

    uint32_t rejected = 0;
    if (motor_cfg_validate_limits_deg(l, &rejected) != MOTOR_CFG_OK) {
        result->status = ESP_ERR_INVALID_ARG;
        result->rejected_fields = rejected;
        UNLOCK();
        return result->status;
    }

    s_config = candidate;
    s_config.revision++;
    result->new_revision = s_config.revision;
    result->reboot_required = reboot_required_locked();
    result->status = commit_locked();
    UNLOCK();
    return result->status;
}

esp_err_t motor_config_service_get_profile(uint8_t motor_index, motion_profile_t *out)
{
    if (out == NULL || motor_index >= s_config.count) return ESP_ERR_INVALID_ARG;
    LOCK();
    *out = s_config.motor[motor_index].profile;
    UNLOCK();
    return ESP_OK;
}

esp_err_t motor_config_service_update_profile(uint8_t motor_index, uint32_t field_mask,
                                              const motion_profile_t *values,
                                              bool apply_now, bool persist,
                                              config_update_result_t *result)
{
    (void)apply_now;   /* live push to motion_controller arrives in the motion step */
    if (result == NULL || values == NULL) return ESP_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));
    if (motor_index >= s_config.count || field_mask == 0) { result->status = ESP_ERR_INVALID_ARG; return result->status; }

    LOCK();
    motor_config_set_t candidate = s_config;
    motion_profile_t *p = &candidate.motor[motor_index].profile;
    if (field_mask & PROF_F_MAX_SPEED) p->max_speed_deg_s     = values->max_speed_deg_s;
    if (field_mask & PROF_F_ACCEL)     p->acceleration_deg_s2 = values->acceleration_deg_s2;
    if (field_mask & PROF_F_DECEL)     p->deceleration_deg_s2 = values->deceleration_deg_s2;

    uint32_t rejected = 0;
    if (motor_cfg_validate_profile(p, &rejected) != MOTOR_CFG_OK) {
        result->status = ESP_ERR_INVALID_ARG;
        result->rejected_fields = rejected;
        UNLOCK();
        return result->status;
    }

    s_config = candidate;
    if (persist) {
        s_config.revision++;
        result->status = commit_locked();
    } else {
        result->status = ESP_OK;
    }
    result->new_revision = s_config.revision;
    result->reboot_required = reboot_required_locked();
    UNLOCK();
    return result->status;
}