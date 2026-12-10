//
// Created by 99sun on 07-08-2026.
//

#include <string.h>
#include <math.h>
#include "tmc2209_dev.h"
#include "tmc2209_port.h"
#include "TMC2209.h"        // The vendor header (Layer 1)
#include "esp_log.h"
#include "driver/gpio.h"

static const char *TAG = "tmc2209_dev";

#ifndef TMC2209_FCLK_HZ
#define TMC2209_FCLK_HZ 12000000u   /* typical internal clock; override if needed */
#endif

static int32_t usteps_s_to_vactual(int32_t v_ext, uint16_t microsteps)
{
    if (microsteps == 0) microsteps = 256;

    /* TMC2209 internal velocity uses 256 microsteps/fullstep.
       v256 = v_ext * 256 / microsteps
       VACTUAL = v256 * 2^24 / fCLK */
    int64_t num = (int64_t)v_ext * 256 * 16777216LL;
    int64_t den = (int64_t)microsteps * TMC2209_FCLK_HZ;
    int64_t vact = (num >= 0) ? (num + den / 2) / den : (num - den / 2) / den;

    if (vact >  8388607) vact =  8388607;
    if (vact < -8388608) vact = -8388608;
    return (int32_t)vact;
}

// ============================================================
// Internal Helpers: Current Calculation
// ============================================================

/**
 * @brief Calculates the IRUN register value and the required VSENSE bit.
 *
 * The TMC2209 datasheet formula is:
 * IRUN = (I_rms * 32 * sqrt(2) * (R_sense + R_internal)) / V_FS - 1
 *
 * Where:
 * - R_internal is ~0.02 ohms (20 milliohms)
 * - V_FS is 0.325V if VSENSE=0 (low sensitivity)
 * - V_FS is 0.180V if VSENSE=1 (high sensitivity)
 *
 * @param current_ma     Desired RMS current in milliamps
 * @param r_sense_mohm   Sense resistor value in milliohms
 * @param out_high_vsense Pointer to store whether VSENSE should be 1
 * @return The 5-bit IRUN value (0-31)
 */
static bool choose_vsense(uint32_t current_ma, uint16_t r_sense_mohm)
{
    float r_total = ((float)r_sense_mohm / 1000.0f) + 0.02f;
    float cs_low  = (32.0f * 1.414213f * ((float)current_ma / 1000.0f) * r_total) / 0.325f - 1.0f;
    return cs_low < 16.0f;   // high sensitivity gives better resolution at low currents
}

static uint8_t current_to_cs(uint32_t current_ma, uint16_t r_sense_mohm, bool vsense)
{
    float v_fs    = vsense ? 0.180f : 0.325f;
    float r_total = ((float)r_sense_mohm / 1000.0f) + 0.02f;
    float cs = (32.0f * 1.414213f * ((float)current_ma / 1000.0f) * r_total) / v_fs - 1.0f;

    cs = roundf(cs);
    if (cs > 31.0f) cs = 31.0f;
    if (cs < 0.0f)  cs = 0.0f;
    return (uint8_t)cs;
}

/**
 * @brief Inverse of calculate_irun(): converts a 5-bit current scale (CS)
 *        back to RMS milliamps.
 *
 * I_rms = (CS + 1) / 32 * V_FS / (R_sense + R_internal) / sqrt(2)
 */
static uint32_t cs_to_current_ma(uint8_t cs, uint16_t r_sense_mohm, bool high_vsense)
{
    float v_fs    = high_vsense ? 0.180f : 0.325f;
    float r_total = ((float)r_sense_mohm / 1000.0f) + 0.02f;

    float current_a = ((float)(cs + 1) / 32.0f) * (v_fs / r_total) / 1.414213f;
    return (uint32_t)(current_a * 1000.0f + 0.5f);
}

/**
 * @brief Claim STEP/DIR pins and hold them at a safe idle level.
 *
 * A floating STEP pin causes phantom steps whenever VACTUAL == 0,
 * so the library owns these pins from init time, even when the
 * RMT pulse engine is not running.
 */
static void stepdir_pins_idle(const tmc2209_dev_t *dev)
{
    if (!dev->stepdir_cfg.enabled) {
        return;
    }
    if (dev->stepdir_cfg.step_gpio >= 0) {
        gpio_set_direction((gpio_num_t)dev->stepdir_cfg.step_gpio, GPIO_MODE_OUTPUT);
        gpio_set_level((gpio_num_t)dev->stepdir_cfg.step_gpio, 0);
    }
    if (dev->stepdir_cfg.dir_gpio >= 0) {
        gpio_set_direction((gpio_num_t)dev->stepdir_cfg.dir_gpio, GPIO_MODE_OUTPUT);
        gpio_set_level((gpio_num_t)dev->stepdir_cfg.dir_gpio, 0);
    }
}

// ============================================================
// Internal Helpers: Microstep Conversion
// ============================================================

/**
 * @brief Converts a user-friendly microstep count to the MRES register value.
 *
 * The MRES field in CHOPCONF is inverted:
 * 0 = 256 microsteps, 1 = 128, ..., 8 = Full step
 *
 * @param microsteps Desired microstep resolution (1, 2, 4, 8, 16, 32, 64, 128, 256)
 * @return The 4-bit MRES register value
 */
static uint8_t microsteps_to_mres(uint16_t microsteps)
{
    switch (microsteps) {
    case 256: return 0;
    case 128: return 1;
    case 64:  return 2;
    case 32:  return 3;
    case 16:  return 4;
    case 8:   return 5;
    case 4:   return 6;
    case 2:   return 7;
    case 1:   return 8;
    default:
        ESP_LOGW(TAG, "Invalid microstep value %u, defaulting to 16", microsteps);
        return 4; // Default to 16 microsteps
    }
}

// ============================================================
// Lifecycle
// ============================================================

esp_err_t tmc2209_init(tmc2209_dev_t *dev, const tmc2209_config_t *config)
{
    if (dev == NULL || config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (config->r_sense_mohm == 0) {
        ESP_LOGE(TAG, "r_sense_mohm cannot be 0");
        return ESP_ERR_INVALID_ARG;
    }

    // Copy configuration into the device struct
    dev->uart_port = config->uart_port;
    dev->ic_id = config->ic_id;
    dev->r_sense_mohm = config->r_sense_mohm;
    dev->node_address = config->node_address;
    dev->enable_gpio = config->enable_gpio;
    dev->enable_active_high = config->enable_active_high;
    dev->stepdir_cfg = config->stepdir;
    dev->internal_running = false;
    dev->microsteps = 0;   /* must be set via tmc2209_set_microsteps() before UART motion */

    // Hold STEP/DIR at a safe idle level so they can never float
    stepdir_pins_idle(dev);

    // Configure ENN pin if provided, and start DISABLED for safety
    if (dev->enable_gpio >= 0) {
        esp_err_t err = gpio_set_direction((gpio_num_t)dev->enable_gpio, GPIO_MODE_OUTPUT);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to configure enable GPIO %d", dev->enable_gpio);
            return err;
        }
        tmc2209_set_enabled(dev, false);  // safe default: outputs off
    }

    // Create the mutex to protect UART access for this specific motor
    if (dev->mutex == NULL) {
        dev->mutex = xSemaphoreCreateMutex();
        if (dev->mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create mutex for icID %u", dev->ic_id);
            return ESP_ERR_NO_MEM;
        }
    }

    // Register this icID, uart_port, and node_address with the port layer
    esp_err_t err = tmc2209_port_register(config->ic_id, config->uart_port, config->node_address);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register driver with port layer");
        return err;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) == pdTRUE) {
        tmc2209_fieldWrite(dev->ic_id, TMC2209_PDN_DISABLE_FIELD, 1);       // UART mode
        tmc2209_fieldWrite(dev->ic_id, TMC2209_MSTEP_REG_SELECT_FIELD, 1);  // use MRES, not MS1/MS2 pins
        tmc2209_fieldWrite(dev->ic_id, TMC2209_I_SCALE_ANALOG_FIELD, 0);    // internal reference, matches your 0.325/0.18 V_FS
        xSemaphoreGive(dev->mutex);
    }

    ESP_LOGI(TAG, "Initialized TMC2209 (icID=%u, node_addr=%u, uart=%d)",
             dev->ic_id, dev->node_address, dev->uart_port);

    return ESP_OK;
}

esp_err_t tmc2209_deinit(tmc2209_dev_t *dev)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Disable the driver
    tmc2209_set_enabled(dev, false);

    // Deinit the step dir engine
    tmc2209_stepdir_deinit(dev);

    stepdir_pins_idle(dev);

    // Unregister from the port layer (ic_id is unique, so we don't need to pass uart_port)
    tmc2209_port_unregister(dev->ic_id);

    // Free the mutex
    if (dev->mutex != NULL) {
        vSemaphoreDelete(dev->mutex);
        dev->mutex = NULL; // Set to NULL to allow safe re-initialization later
    }

    ESP_LOGI(TAG, "Deinitialized TMC2209 (icID=%u, uart=%d)", dev->ic_id, dev->uart_port);

    return ESP_OK;
}

// ============================================================
// Driver Enable (ENN pin)
// ============================================================

esp_err_t tmc2209_set_enabled(tmc2209_dev_t *dev, bool enabled)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // No EN pin wired: nothing to do
    if (dev->enable_gpio < 0) {
        return ESP_OK;
    }

    // Translate the semantic "enabled" into the electrical level
    int level;
    if (dev->enable_active_high) {
        level = enabled ? 1 : 0;
    } else {
        level = enabled ? 0 : 1;   // TMC2209 ENN is active-low
    }

    return gpio_set_level((gpio_num_t)dev->enable_gpio, (uint32_t)level);
}

// ============================================================
// Current Control
// ============================================================

esp_err_t tmc2209_set_run_current(tmc2209_dev_t *dev, uint32_t current_ma)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    // 1. Calculate the 5-bit register value and the VSENSE mode
    bool high_vsense = choose_vsense(current_ma, dev->r_sense_mohm);
    uint8_t irun_val = current_to_cs(current_ma, dev->r_sense_mohm, high_vsense);

    // 2. Lock the mutex (prevents other tasks from interrupting our UART transactions)
    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to acquire mutex for set_run_current");
        return ESP_ERR_TIMEOUT;
    }

    // 3. Update the VSENSE bit in the GCONF register
    // The vendor library handles the read-modify-write automatically!
    tmc2209_fieldWrite(dev->ic_id, TMC2209_VSENSE_FIELD, high_vsense ? 1 : 0);

    // 4. Update the IRUN field in the IHOLD_IRUN register
    tmc2209_fieldWrite(dev->ic_id, TMC2209_IRUN_FIELD, irun_val);

    // 5. Release the mutex
    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Set run current to %lu mA (IRUN=%u, VSENSE=%d)",
             (unsigned long)current_ma, irun_val, high_vsense);

    return ESP_OK;
}

esp_err_t tmc2209_set_hold_current(tmc2209_dev_t *dev, uint32_t current_ma)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }



    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to acquire mutex for set_hold_current");
        return ESP_ERR_TIMEOUT;
    }

    // Note: Technically VSENSE applies to both hold and run.
    // If the user sets a run current of 2000mA (low vsense) and a hold current of 10mA (high vsense),
    // the hardware can only be in one vsense state at a time.
    // In practice, hold current is usually a fraction of run current, so run current dictates vsense.
    // For safety, we won't touch vsense here, we just update the IHOLD field.
    // inside the mutex:
    bool vsense = tmc2209_fieldRead(dev->ic_id, TMC2209_VSENSE_FIELD) != 0;
    uint8_t ihold_val = current_to_cs(current_ma, dev->r_sense_mohm, vsense);
    tmc2209_fieldWrite(dev->ic_id, TMC2209_IHOLD_FIELD, ihold_val);

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Set hold current to %lu mA (IHOLD=%u)",
             (unsigned long)current_ma, ihold_val);

    return ESP_OK;
}

esp_err_t tmc2209_get_run_current(tmc2209_dev_t *dev, uint32_t *current_ma)
{
    if (dev == NULL || current_ma == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // IHOLD_IRUN is write-only on the TMC2209, so this is served from the
    // vendor library's shadow cache. VSENSE (CHOPCONF) is a real read.
    uint32_t irun   = tmc2209_fieldRead(dev->ic_id, TMC2209_IRUN_FIELD);
    uint32_t vsense = tmc2209_fieldRead(dev->ic_id, TMC2209_VSENSE_FIELD);

    xSemaphoreGive(dev->mutex);

    *current_ma = cs_to_current_ma((uint8_t)irun, dev->r_sense_mohm, vsense != 0);
    return ESP_OK;
}

esp_err_t tmc2209_get_actual_current(tmc2209_dev_t *dev, uint32_t *current_ma)
{
    if (dev == NULL || current_ma == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    uint32_t drv_status = tmc2209_readRegister(dev->ic_id, TMC2209_DRV_STATUS);
    uint32_t vsense     = tmc2209_fieldRead(dev->ic_id, TMC2209_VSENSE_FIELD);

    xSemaphoreGive(dev->mutex);

    uint8_t cs_actual = (drv_status >> 16) & 0x1F;   // CS_ACTUAL = bits 20..16
    *current_ma = cs_to_current_ma(cs_actual, dev->r_sense_mohm, vsense != 0);
    return ESP_OK;
}

// ============================================================
// Motor Configuration
// ============================================================

esp_err_t tmc2209_set_microsteps(tmc2209_dev_t *dev, uint16_t microsteps)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t mres_val = microsteps_to_mres(microsteps);

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Write the MRES field in the CHOPCONF register
    // The vendor library handles the read-modify-write automatically
    tmc2209_fieldWrite(dev->ic_id, TMC2209_MRES_FIELD, mres_val);
    dev->microsteps = microsteps;

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Set microsteps to %u (MRES=%u)", microsteps, mres_val);
    return ESP_OK;
}

esp_err_t tmc2209_set_stealthchop(tmc2209_dev_t *dev, bool enable)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // en_spreadcycle = 0 means StealthChop is ON
    // en_spreadcycle = 1 means StealthChop is OFF (SpreadCycle is ON)
    // So we invert the user's boolean: enable=true -> spreadcycle=0
    tmc2209_fieldWrite(dev->ic_id, TMC2209_EN_SPREADCYCLE_FIELD, enable ? 0 : 1);

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "StealthChop %s", enable ? "enabled" : "disabled");
    return ESP_OK;
}

esp_err_t tmc2209_is_stealthchop_enabled(tmc2209_dev_t *dev, bool *enabled)
{
    if (dev == NULL || enabled == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Read the en_spreadcycle bit from GCONF
    uint32_t spreadcycle_val = tmc2209_fieldRead(dev->ic_id, TMC2209_EN_SPREADCYCLE_FIELD);

    xSemaphoreGive(dev->mutex);

    // If spreadcycle is 0, stealthchop is enabled
    *enabled = (spreadcycle_val == 0);

    return ESP_OK;
}

esp_err_t tmc2209_set_standstill_mode(tmc2209_dev_t *dev, uint8_t mode)
{
    if (dev == NULL || dev->mutex == NULL) return ESP_ERR_INVALID_STATE;
    if (mode > 3) return ESP_ERR_INVALID_ARG;

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) return ESP_ERR_TIMEOUT;

    tmc2209_fieldWrite(dev->ic_id, TMC2209_FREEWHEEL_FIELD, mode);

    xSemaphoreGive(dev->mutex);
    return ESP_OK;
}

// ============================================================
// StallGuard (Sensorless Homing / Stall Detection)
// ============================================================

esp_err_t tmc2209_set_stallguard_enabled(tmc2209_dev_t *dev, bool enabled)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    if (enabled) {
        // To enable StallGuard, we set TCOOLTHRS to a reasonable default.
        // StallGuard is only active when velocity > TCOOLTHRS.
        // A typical starting value is around 50000, but the user should
        // tune this with tmc2209_set_stallguard_velocity_threshold().
        tmc2209_writeRegister(dev->ic_id, TMC2209_TCOOLTHRS, 50000);
        ESP_LOGI(TAG, "StallGuard enabled (TCOOLTHRS=50000)");
    } else {
        // To disable StallGuard, set TCOOLTHRS to 0
        tmc2209_writeRegister(dev->ic_id, TMC2209_TCOOLTHRS, 0);
        ESP_LOGI(TAG, "StallGuard disabled (TCOOLTHRS=0)");
    }

    xSemaphoreGive(dev->mutex);
    return ESP_OK;
}

esp_err_t tmc2209_set_stallguard_threshold(tmc2209_dev_t *dev, uint8_t threshold)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    tmc2209_writeRegister(dev->ic_id, TMC2209_SGTHRS, threshold);

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Set StallGuard threshold to %d (register value: %u)",
             threshold, threshold);
    return ESP_OK;
}

esp_err_t tmc2209_set_stallguard_velocity_threshold(tmc2209_dev_t *dev, uint32_t velocity)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // TCOOLTHRS is a 20-bit register
    // Clamp to 20-bit max value (0xFFFFF = 1048575)
    if (velocity > 0xFFFFF) {
        velocity = 0xFFFFF;
    }

    tmc2209_writeRegister(dev->ic_id, TMC2209_TCOOLTHRS, velocity);

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Set StallGuard velocity threshold to %lu", (unsigned long)velocity);
    return ESP_OK;
}

esp_err_t tmc2209_get_stallguard_result(tmc2209_dev_t *dev, uint16_t *result)
{
    if (dev == NULL || result == NULL || dev->mutex == NULL) return ESP_ERR_INVALID_ARG;

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) return ESP_ERR_TIMEOUT;

    uint32_t raw = tmc2209_readRegister(dev->ic_id, TMC2209_SG_RESULT);
    *result = (uint16_t)(raw & 0x3FF);

    xSemaphoreGive(dev->mutex);
    return ESP_OK;
}

// ============================================================
// Internal Motion Controller (Velocity Only)
// ============================================================

esp_err_t tmc2209_set_internal_velocity(tmc2209_dev_t *dev, int32_t velocity)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    // VACTUAL is a 24-bit signed register.
    // Clamp to valid range: -8388608 to +8388607
    if (velocity > 8388607) velocity = 8388607;
    if (velocity < -8388608) velocity = -8388608;

    // Store the velocity in the struct.
    dev->internal_velocity = velocity;

    // If the motor is currently running, apply the new velocity live.
    // This is what makes ramping possible: the jog task calls this
    // repeatedly with gradually increasing values.
    if (dev->internal_running) {
        if (dev->mutex != NULL) {
            if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
                return ESP_ERR_TIMEOUT;
            }
        }
        if (dev->microsteps == 0) {
            return ESP_ERR_INVALID_STATE;
        }
        int32_t vact = usteps_s_to_vactual(velocity, dev->microsteps);
        tmc2209_writeRegister(dev->ic_id, TMC2209_VACTUAL, (uint32_t)vact);        if (dev->mutex != NULL) {
            xSemaphoreGive(dev->mutex);
        }
    }

    // Downgraded to ESP_LOGD to avoid spamming the log during ramping
    ESP_LOGD(TAG, "Internal velocity set to %ld", (long)velocity);
    return ESP_OK;
}

esp_err_t tmc2209_start_internal_motion(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (dev->internal_velocity == 0) {
        ESP_LOGW(TAG, "Cannot start internal motion: velocity is 0. Call set_internal_velocity first.");
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Write the stored velocity to VACTUAL.
    if (dev->microsteps == 0) {
        xSemaphoreGive(dev->mutex);
        return ESP_ERR_INVALID_STATE;
    }
    int32_t vact = usteps_s_to_vactual(dev->internal_velocity, dev->microsteps);
    tmc2209_writeRegister(dev->ic_id, TMC2209_VACTUAL, (uint32_t)vact);
    dev->internal_running = true;

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Internal motion started (velocity=%ld)", (long)dev->internal_velocity);
    return ESP_OK;
}

esp_err_t tmc2209_stop_internal_motion(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Write 0 to VACTUAL to stop the internal pulse generator
    tmc2209_writeRegister(dev->ic_id, TMC2209_VACTUAL, 0);

    dev->internal_running = false;

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Internal motion stopped");
    return ESP_OK;
}

// ============================================================
// Step/Dir Mode (External Pulse Generation)
// ============================================================

esp_err_t tmc2209_enable_step_dir(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // 1. Hand control of the motor back to the STEP pin.
    //    VACTUAL == 0 is the only thing that selects STEP/DIR operation.
    tmc2209_writeRegister(dev->ic_id, TMC2209_VACTUAL, 0);

    // 2. Clear the flag while still holding the mutex, so a concurrent
    //    tmc2209_set_internal_velocity() can't write VACTUAL behind our back.
    dev->internal_running = false;

    // 3. Keep UART mode correct. pdn_disable must be 1 when using UART.
    //    This is normally already set in tmc2209_init(); it's idempotent here.
    tmc2209_fieldWrite(dev->ic_id, TMC2209_PDN_DISABLE_FIELD, 1);

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Step/Dir mode enabled (VACTUAL=0)");
    return ESP_OK;
}

esp_err_t tmc2209_disable_step_dir(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Disable the STEP/DIR interface by setting pdn_disable in GCONF
    // pdn_disable = 1 means STEP/DIR pins are ignored (UART control only)
    tmc2209_fieldWrite(dev->ic_id, TMC2209_PDN_DISABLE_FIELD, 1);

    xSemaphoreGive(dev->mutex);

    ESP_LOGI(TAG, "Step/Dir mode disabled");
    return ESP_OK;
}

// ============================================================
// Diagnostics & Status
// ============================================================

esp_err_t tmc2209_get_driver_status(tmc2209_dev_t *dev, uint32_t *status)
{
    if (dev == NULL || status == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Read the entire DRV_STATUS register (32 bits)
    *status = tmc2209_readRegister(dev->ic_id, TMC2209_DRV_STATUS);

    xSemaphoreGive(dev->mutex);
    return ESP_OK;
}

esp_err_t tmc2209_has_error(tmc2209_dev_t *dev, bool *has_error)
{
    if (dev == NULL || has_error == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Read DRV_STATUS to check for real-time errors
    uint32_t drv_status = tmc2209_readRegister(dev->ic_id, TMC2209_DRV_STATUS);

    // Read GSTAT to check for latched errors
    uint32_t gstat = tmc2209_readRegister(dev->ic_id, TMC2209_GSTAT);

    xSemaphoreGive(dev->mutex);

    // Check for any error condition:
    // - Overtemperature shutdown (ot)
    // - Short to ground (s2ga or s2gb)
    // - Open load (ola or olb)
    // - Latched driver error (drv_err)
    // - Undervoltage on charge pump (uv_cp)

    // DRV_STATUS: 0 otpw, 1 ot, 2 s2ga, 3 s2gb, 4 s2vsa, 5 s2vsb, 6 ola, 7 olb, 16..20 CS_ACTUAL
    bool ot    = (drv_status >> 1) & 1;
    bool s2ga  = (drv_status >> 2) & 1;
    bool s2gb  = (drv_status >> 3) & 1;
    bool s2vsa = (drv_status >> 4) & 1;
    bool s2vsb = (drv_status >> 5) & 1;
    // Open load (bits 6/7) is deliberately excluded: the datasheet says it is only
    // reliable while moving at moderate speed, so it false-triggers at standstill.
    bool drv_err = (gstat >> 1) & 1;   // GSTAT bit 1
    bool uv_cp   = (gstat >> 2) & 1;   // GSTAT bit 2

    *has_error = (ot || s2ga || s2gb || s2vsa || s2vsb || drv_err || uv_cp);

    if (*has_error) {
        ESP_LOGW(TAG, "Error detected! DRV_STATUS=0x%08lX, GSTAT=0x%08lX",
                 (unsigned long)drv_status, (unsigned long)gstat);
    }

    return ESP_OK;
}

esp_err_t tmc2209_is_stalled(tmc2209_dev_t *dev, bool *is_stalled)
{
    if (dev == NULL || is_stalled == NULL || dev->mutex == NULL) return ESP_ERR_INVALID_ARG;

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) return ESP_ERR_TIMEOUT;

    uint32_t sg_result = tmc2209_readRegister(dev->ic_id, TMC2209_SG_RESULT) & 0x3FF;
    uint32_t sgthrs = tmc2209_readRegister(dev->ic_id, TMC2209_SGTHRS) & 0xFF;

    // A stall occurs when the measured load is less than or equal to the threshold
    *is_stalled = (sg_result <= sgthrs);

    xSemaphoreGive(dev->mutex);
    return ESP_OK;
}

esp_err_t tmc2209_is_overtemp(tmc2209_dev_t *dev, bool *overtemp)
{
    if (dev == NULL || overtemp == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // Read the ot (overtemperature) flag from DRV_STATUS (bit 1)
    uint32_t ot_flag = tmc2209_fieldRead(dev->ic_id, TMC2209_OT_FIELD);

    xSemaphoreGive(dev->mutex);

    *overtemp = (ot_flag != 0);

    if (*overtemp) {
        ESP_LOGE(TAG, "OVERTEMPERATURE DETECTED! Motor driver has shut down.");
    }

    return ESP_OK;
}

esp_err_t tmc2209_clear_errors(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(dev->mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    // GSTAT uses "write-1-to-clear" behavior.
    // To clear all latched error flags, we read the current GSTAT
    // and write it back. This clears any flags that are set.
    uint32_t gstat = tmc2209_readRegister(dev->ic_id, TMC2209_GSTAT);

    // Write the error bits back to clear them
    // We only write bits that are actually set (to avoid accidentally triggering something)
    if (gstat != 0) {
        tmc2209_writeRegister(dev->ic_id, TMC2209_GSTAT, gstat);
        ESP_LOGI(TAG, "Cleared GSTAT error flags (was 0x%08lX)", (unsigned long)gstat);
    }

    xSemaphoreGive(dev->mutex);
    return ESP_OK;
}

// ============================================================
// Bus Lifecycle (public wrappers around the private port layer)
// ============================================================

esp_err_t tmc2209_init_bus(const tmc2209_bus_config_t *config)
{
    // All the real work happens in the port layer
    return tmc2209_port_init_bus(config);
}

esp_err_t tmc2209_deinit_bus(void)
{
    return tmc2209_port_deinit();
}