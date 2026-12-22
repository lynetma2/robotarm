#include "motor_manager.h"
#include "app_config.h"
#include "tmc2209_dev.h"
#include "esp_log.h"
#include "esp_check.h"

static const char *TAG = "motor_mgr";

typedef struct {
    tmc2209_dev_t dev;
    hw_motion_mode_t mode;
    bool running;
} motor_t;

static motor_t s_motors[MOTOR_MANAGER_COUNT];
static tmc_settings_t s_shadow[MOTOR_MANAGER_COUNT];
static motor_pins_t s_active_pins[MOTOR_MANAGER_COUNT];

static void motor_apply(motor_t *m, int32_t speed)
{
    if (m->mode == HW_MOTION_STEPDIR) {
        if (speed == 0) {
            if (m->running) { tmc2209_stop_stepping(&m->dev); m->running = false; }
        } else {
            tmc2209_set_direction(&m->dev, speed > 0);
            tmc2209_set_step_rate(&m->dev, (uint32_t)(speed > 0 ? speed : -speed));
            if (!m->running) { tmc2209_start_stepping(&m->dev); m->running = true; }
        }
    } else {
        if (speed == 0) {
            if (m->running) { tmc2209_stop_internal_motion(&m->dev); m->running = false; }
        } else {
            tmc2209_set_internal_velocity(&m->dev, speed);
            if (!m->running) { tmc2209_start_internal_motion(&m->dev); m->running = true; }
        }
    }
}

static esp_err_t motor_init(motor_t *m, const motor_pins_t *p,
                            const tmc_settings_t *t, uint16_t ic_id)
{
    tmc2209_bus_config_t bus_cfg = {
        .uart_port = (uart_port_t)p->uart_port,
        .tx_pin = p->tx_gpio, .rx_pin = p->rx_gpio,
        .baud_rate = p->baud_rate, .discard_echo = true, .timeout_ms = 20,
    };
    ESP_RETURN_ON_ERROR(tmc2209_init_bus(&bus_cfg), TAG, "bus init failed");

    tmc2209_config_t cfg = {
        .uart_port = (uart_port_t)p->uart_port,
        .ic_id = ic_id,
        .r_sense_mohm = p->r_sense_mohm,
        .node_address = p->node_address,
        .enable_gpio = p->en_gpio,
        .stepdir = { .enabled = true, .step_gpio = p->step_gpio, .dir_gpio = p->dir_gpio },
    };
    ESP_RETURN_ON_ERROR(tmc2209_init(&m->dev, &cfg), TAG, "dev init failed");

    m->mode = (p->backend == MOTION_BACKEND_STEPDIR) ? HW_MOTION_STEPDIR : HW_MOTION_UART;

    ESP_RETURN_ON_ERROR(tmc2209_set_run_current(&m->dev, t->run_current_ma), TAG, "run current");
    ESP_RETURN_ON_ERROR(tmc2209_set_hold_current(&m->dev, t->hold_current_ma), TAG, "hold current");
    ESP_RETURN_ON_ERROR(tmc2209_set_microsteps(&m->dev, t->microsteps), TAG, "microsteps");
    ESP_RETURN_ON_ERROR(tmc2209_set_stealthchop(&m->dev, t->stealthchop), TAG, "chop");

    if (m->mode == HW_MOTION_STEPDIR) {
        ESP_RETURN_ON_ERROR(tmc2209_stepdir_init(&m->dev), TAG, "stepdir init");
    }

    tmc2209_set_enabled(&m->dev, true);
    m->running = false;

    s_active_pins[ic_id] = *p;
    s_shadow[ic_id] = *t;

    ESP_LOGI(TAG, "Motor %u up: backend=%s uart%d tx%d rx%d en%d step%d dir%d",
             ic_id, (m->mode == HW_MOTION_STEPDIR) ? "STEP/DIR" : "UART",
             p->uart_port, p->tx_gpio, p->rx_gpio, p->en_gpio, p->step_gpio, p->dir_gpio);
    return ESP_OK;
}

esp_err_t motor_manager_init(const motor_config_set_t *cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    uint8_t n = cfg->count;
    if (n > MOTOR_MANAGER_COUNT) n = MOTOR_MANAGER_COUNT;

    for (uint8_t i = 0; i < n; i++) {
        esp_err_t err = motor_init(&s_motors[i], &cfg->motor[i].pins, &cfg->motor[i].tmc, i);
        if (err != ESP_OK) return err;
    }
    ESP_LOGI(TAG, "Motor manager ready (%u motor(s)).", n);
    return ESP_OK;
}

void motor_manager_apply(motor_manager_id_t motor, int32_t speed)
{
    if (motor >= MOTOR_MANAGER_COUNT) return;
    motor_apply(&s_motors[motor], speed);
}

bool motor_manager_is_idle(motor_manager_id_t motor)
{
    if (motor >= MOTOR_MANAGER_COUNT) return true;
    return !s_motors[motor].running;
}

esp_err_t motor_manager_apply_settings(motor_manager_id_t motor, const tmc_settings_t *settings)
{
    if (motor >= MOTOR_MANAGER_COUNT || settings == NULL) return ESP_ERR_INVALID_ARG;
    motor_t *m = &s_motors[motor];

    ESP_RETURN_ON_ERROR(tmc2209_set_run_current(&m->dev, settings->run_current_ma), TAG, "run");
    ESP_RETURN_ON_ERROR(tmc2209_set_hold_current(&m->dev, settings->hold_current_ma), TAG, "hold");
    ESP_RETURN_ON_ERROR(tmc2209_set_microsteps(&m->dev, settings->microsteps), TAG, "usteps");
    ESP_RETURN_ON_ERROR(tmc2209_set_stealthchop(&m->dev, settings->stealthchop), TAG, "chop");

    s_shadow[motor] = *settings;
    ESP_LOGI(TAG, "Motor %d: applied settings (run=%dmA hold=%dmA usteps=%d stealth=%s)",
             motor, settings->run_current_ma, settings->hold_current_ma,
             settings->microsteps, settings->stealthchop ? "ON" : "OFF");
    return ESP_OK;
}

esp_err_t motor_manager_get_pins(motor_manager_id_t motor, motor_pins_t *out)
{
    if (motor >= MOTOR_MANAGER_COUNT || out == NULL) return ESP_ERR_INVALID_ARG;
    *out = s_active_pins[motor];
    return ESP_OK;
}

esp_err_t motor_manager_get_position(motor_manager_id_t motor, int64_t *out_steps)
{
    if (motor >= MOTOR_MANAGER_COUNT || out_steps == NULL) return ESP_ERR_INVALID_ARG;
    motor_t *m = &s_motors[motor];

    if (m->mode == HW_MOTION_STEPDIR) {
        return tmc2209_stepdir_get_position(&m->dev, out_steps);
    }

    /* UART backend: position comes from velocity integration in motion_controller. */
    *out_steps = 0;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t motor_manager_read_state(motor_manager_id_t motor, motor_manager_report_t *out_report)
{
    if (motor >= MOTOR_MANAGER_COUNT || out_report == NULL) return ESP_ERR_INVALID_ARG;

    out_report->effective = s_shadow[motor];
    out_report->verified_fields = 0;
    out_report->shadowed_fields = TMC_F_RUN_CURRENT | TMC_F_HOLD_CURRENT |
                                  TMC_F_MICROSTEPS | TMC_F_STEALTHCHOP;
    return ESP_OK;
}