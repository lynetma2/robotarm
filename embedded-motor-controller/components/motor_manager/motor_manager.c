//
// Created by 99sun on 09-12-2026.
//

#include "motor_manager.h"
#include "app_config.h"
#include "tmc2209_dev.h"
#include "esp_log.h"

static const char *TAG = "motor_mgr";

typedef struct {
    tmc2209_dev_t dev;
    hw_motion_mode_t mode;
    bool running;
} motor_t;

static motor_t s_motors[MOTOR_MANAGER_COUNT];
static tmc_settings_t s_shadow[MOTOR_MANAGER_COUNT];

// ============================================================
// Motion backend abstraction (the UART / STEP-DIR seam)
// ============================================================
static void motor_apply(motor_t *m, int32_t speed)
{
    if (m->mode == HW_MOTION_STEPDIR) {
        if (speed == 0) {
            if (m->running) {
                tmc2209_stop_stepping(&m->dev);
                m->running = false;
            }
        } else {
            tmc2209_set_direction(&m->dev, speed > 0);
            tmc2209_set_step_rate(&m->dev, (uint32_t)(speed > 0 ? speed : -speed));
            if (!m->running) {
                tmc2209_start_stepping(&m->dev);
                m->running = true;
            }
        }
    } else {
        if (speed == 0) {
            if (m->running) {
                tmc2209_stop_internal_motion(&m->dev);
                m->running = false;
            }
        } else {
            tmc2209_set_internal_velocity(&m->dev, speed);
            if (!m->running) {
                tmc2209_start_internal_motion(&m->dev);
                m->running = true;
            }
        }
    }
}

static esp_err_t motor_init(motor_t *m, uart_port_t port, int tx, int rx,
                            int en, int step, int dir,
                            hw_motion_mode_t mode, uint16_t ic_id)
{
    tmc2209_bus_config_t bus_cfg = {
        .uart_port = port, .tx_pin = tx, .rx_pin = rx,
        .baud_rate = HW_UART_BAUD, .discard_echo = true, .timeout_ms = 20,
    };
    ESP_ERROR_CHECK(tmc2209_init_bus(&bus_cfg));

    tmc2209_config_t cfg = {
        .uart_port = port,
        .ic_id = ic_id,
        .r_sense_mohm = 110,
        .node_address = 0,
        .enable_gpio = en,
        .stepdir = {
            .enabled = true,
            .step_gpio = step,
            .dir_gpio = dir,
        },
    };
    ESP_ERROR_CHECK(tmc2209_init(&m->dev, &cfg));

    tmc2209_set_run_current(&m->dev, 800);
    tmc2209_set_hold_current(&m->dev, 400);
    tmc2209_set_microsteps(&m->dev, 16);
    // Transitional heuristic: replaced by cfg.tmc.stealthchop in the config step.
    tmc2209_set_stealthchop(&m->dev, mode == HW_MOTION_UART);

    if (mode == HW_MOTION_STEPDIR) {
        ESP_ERROR_CHECK(tmc2209_stepdir_init(&m->dev));
    }

    tmc2209_set_enabled(&m->dev, true);
    m->mode = mode;
    m->running = false;

    s_shadow[ic_id].run_current_ma = 800;
    s_shadow[ic_id].hold_current_ma = 400;
    s_shadow[ic_id].microsteps = 16;
    s_shadow[ic_id].stealthchop = (mode == HW_MOTION_UART);
    s_shadow[ic_id].hold_delay = 6;
    s_shadow[ic_id].tpwmthrs = 0;
    s_shadow[ic_id].dir_invert = false;

    return ESP_OK;
}

// ============================================================
// Public API
// ============================================================
esp_err_t motor_manager_init(void)
{
    ESP_LOGI(TAG, "Initializing motor manager...");

    ESP_ERROR_CHECK(motor_init(&s_motors[MOTOR_MANAGER_MOTOR_1],
                               HW_MOT1_UART_PORT, HW_MOT1_UART_TX, HW_MOT1_UART_RX,
                               HW_MOT1_EN_GPIO, HW_MOT1_STEP_GPIO, HW_MOT1_DIR_GPIO,
                               HW_MOT1_MOTION_MODE, 0));
    ESP_ERROR_CHECK(motor_init(&s_motors[MOTOR_MANAGER_MOTOR_2],
                               HW_MOT2_UART_PORT, HW_MOT2_UART_TX, HW_MOT2_UART_RX,
                               HW_MOT2_EN_GPIO, HW_MOT2_STEP_GPIO, HW_MOT2_DIR_GPIO,
                               HW_MOT2_MOTION_MODE, 1));

    ESP_LOGI(TAG, "Motor manager ready.");
    return ESP_OK;
}

void motor_manager_apply(motor_manager_id_t motor, int32_t speed)
{
    if (motor >= MOTOR_MANAGER_COUNT) {
        return;
    }
    motor_apply(&s_motors[motor], speed);
}

esp_err_t motor_manager_apply_settings(motor_manager_id_t motor, const tmc_settings_t *settings)
{
    if (motor >= MOTOR_MANAGER_COUNT || settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    motor_t *m = &s_motors[motor];

    // Apply the settings the tmc2209 library currently supports.
    esp_err_t err;

    err = tmc2209_set_run_current(&m->dev, settings->run_current_ma);
    if (err != ESP_OK) return err;

    err = tmc2209_set_hold_current(&m->dev, settings->hold_current_ma);
    if (err != ESP_OK) return err;

    err = tmc2209_set_microsteps(&m->dev, settings->microsteps);
    if (err != ESP_OK) return err;

    err = tmc2209_set_stealthchop(&m->dev, settings->stealthchop);
    if (err != ESP_OK) return err;

    // Update the shadow to reflect the newly applied settings.
    // (hold_delay / tpwmthrs / dir_invert are kept in shadow for future library support)
    s_shadow[motor] = *settings;

    ESP_LOGI(TAG, "Motor %d: applied settings (run=%dmA hold=%dmA usteps=%d stealth=%s)",
             motor, settings->run_current_ma, settings->hold_current_ma,
             settings->microsteps, settings->stealthchop ? "ON" : "OFF");
    return ESP_OK;
}

bool motor_manager_is_idle(motor_manager_id_t motor)
{
    if (motor >= MOTOR_MANAGER_COUNT) {
        return true;
    }
    return !s_motors[motor].running;
}

// ============================================================
// Readback API
// ============================================================
esp_err_t motor_manager_read_state(motor_manager_id_t motor, motor_manager_report_t *out_report)
{
    if (motor >= MOTOR_MANAGER_COUNT || out_report == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    motor_t *m = &s_motors[motor];

    // 1. Baseline: assume everything is from the shadow
    out_report->effective = s_shadow[motor];
    out_report->verified_fields = 0;
    out_report->shadowed_fields = TMC_F_RUN_CURRENT | TMC_F_HOLD_CURRENT |
                                  TMC_F_MICROSTEPS | TMC_F_STEALTHCHOP;

    // 2. Try to read Run Current from the physical device
    uint32_t actual_ma = 0;
    if (tmc2209_get_run_current(&m->dev, &actual_ma) == ESP_OK) {
        out_report->effective.run_current_ma = (uint16_t)actual_ma;
        out_report->verified_fields |= TMC_F_RUN_CURRENT;
        out_report->shadowed_fields &= ~TMC_F_RUN_CURRENT; // Remove from shadow mask
    }

    // 3. Try to read StealthChop state from the physical device
    bool actual_sc = false;
    if (tmc2209_is_stealthchop_enabled(&m->dev, &actual_sc) == ESP_OK) {
        out_report->effective.stealthchop = actual_sc;
        out_report->verified_fields |= TMC_F_STEALTHCHOP;
        out_report->shadowed_fields &= ~TMC_F_STEALTHCHOP;
    }

    return ESP_OK;
}

