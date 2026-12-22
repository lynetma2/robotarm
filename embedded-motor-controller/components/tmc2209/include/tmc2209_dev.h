#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================
// UART Bus Setup
// ============================================================

typedef struct {
    uart_port_t uart_port;
    int tx_pin;
    int rx_pin;
    uint32_t baud_rate;
    bool discard_echo;
    uint32_t timeout_ms;
} tmc2209_bus_config_t;

esp_err_t tmc2209_init_bus(const tmc2209_bus_config_t *config);
esp_err_t tmc2209_deinit_bus(void);

// ============================================================
// Configuration
// ============================================================

typedef struct {
    bool enabled;
    int step_gpio;
    int dir_gpio;
} tmc2209_stepdir_config_t;

typedef struct {
    uart_port_t uart_port;
    uint16_t ic_id;
    uint16_t r_sense_mohm;
    uint8_t node_address;
    int enable_gpio;
    bool enable_active_high;
    tmc2209_stepdir_config_t stepdir;
} tmc2209_config_t;

// ============================================================
// Device Context
// ============================================================

typedef struct tmc2209_stepdir tmc2209_stepdir_t;

typedef struct {
    uart_port_t uart_port;
    uint16_t ic_id;
    uint16_t r_sense_mohm;
    uint8_t node_address;
    int32_t internal_velocity;
    bool internal_running;
    int enable_gpio;
    bool enable_active_high;
    tmc2209_stepdir_config_t stepdir_cfg;
    tmc2209_stepdir_t *stepdir;
    SemaphoreHandle_t mutex;
    uint16_t microsteps;
} tmc2209_dev_t;

// ============================================================
// Lifecycle
// ============================================================

esp_err_t tmc2209_init(tmc2209_dev_t *dev, const tmc2209_config_t *config);
esp_err_t tmc2209_deinit(tmc2209_dev_t *dev);

// ============================================================
// Driver Enable (ENN pin)
// ============================================================

esp_err_t tmc2209_set_enabled(tmc2209_dev_t *dev, bool enabled);

// ============================================================
// Current Control
// ============================================================

esp_err_t tmc2209_set_run_current(tmc2209_dev_t *dev, uint32_t current_ma);
esp_err_t tmc2209_set_hold_current(tmc2209_dev_t *dev, uint32_t current_ma);
esp_err_t tmc2209_get_run_current(tmc2209_dev_t *dev, uint32_t *current_ma);
esp_err_t tmc2209_get_actual_current(tmc2209_dev_t *dev, uint32_t *current_ma);

// ============================================================
// Motor Configuration
// ============================================================

esp_err_t tmc2209_set_microsteps(tmc2209_dev_t *dev, uint16_t microsteps);
esp_err_t tmc2209_set_stealthchop(tmc2209_dev_t *dev, bool enable);
esp_err_t tmc2209_is_stealthchop_enabled(tmc2209_dev_t *dev, bool *enabled);
esp_err_t tmc2209_set_standstill_mode(tmc2209_dev_t *dev, uint8_t mode);

// ============================================================
// StallGuard
// ============================================================

esp_err_t tmc2209_set_stallguard_enabled(tmc2209_dev_t *dev, bool enabled);
esp_err_t tmc2209_set_stallguard_threshold(tmc2209_dev_t *dev, uint8_t threshold);
esp_err_t tmc2209_set_stallguard_velocity_threshold(tmc2209_dev_t *dev, uint32_t velocity);
esp_err_t tmc2209_get_stallguard_result(tmc2209_dev_t *dev, uint16_t *result);

// ============================================================
// Internal Motion Controller (Velocity Only, via UART)
// ============================================================

esp_err_t tmc2209_set_internal_velocity(tmc2209_dev_t *dev, int32_t velocity);
esp_err_t tmc2209_start_internal_motion(tmc2209_dev_t *dev);
esp_err_t tmc2209_stop_internal_motion(tmc2209_dev_t *dev);

// ============================================================
// Step/Dir Motion (External Pulse Generation, RMT backend)
// ============================================================

esp_err_t tmc2209_stepdir_init(tmc2209_dev_t *dev);
esp_err_t tmc2209_stepdir_deinit(tmc2209_dev_t *dev);
esp_err_t tmc2209_set_direction(tmc2209_dev_t *dev, bool forward);
esp_err_t tmc2209_set_step_rate(tmc2209_dev_t *dev, uint32_t steps_per_sec);
esp_err_t tmc2209_start_stepping(tmc2209_dev_t *dev);
esp_err_t tmc2209_stop_stepping(tmc2209_dev_t *dev);
esp_err_t tmc2209_move_steps(tmc2209_dev_t *dev, int32_t steps);
esp_err_t tmc2209_stepdir_is_busy(tmc2209_dev_t *dev, bool *busy);

/**
 * @brief Cumulative signed microsteps emitted since stepdir_init.
 *
 * Forward adds, reverse subtracts. Counted per completed RMT chunk, so it
 * reflects pulses actually generated (not queued). Best-effort 64-bit read
 * on a 32-bit target; intended for motion feedback, not metrology.
 *
 * @return ESP_ERR_INVALID_STATE if the stepdir engine is not initialized.
 */
esp_err_t tmc2209_stepdir_get_position(tmc2209_dev_t *dev, int64_t *out_steps);

// ============================================================
// Diagnostics & Status
// ============================================================

esp_err_t tmc2209_get_driver_status(tmc2209_dev_t *dev, uint32_t *status);
esp_err_t tmc2209_has_error(tmc2209_dev_t *dev, bool *has_error);
esp_err_t tmc2209_is_stalled(tmc2209_dev_t *dev, bool *is_stalled);
esp_err_t tmc2209_is_overtemp(tmc2209_dev_t *dev, bool *overtemp);
esp_err_t tmc2209_clear_errors(tmc2209_dev_t *dev);

#ifdef __cplusplus
}
#endif