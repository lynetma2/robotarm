//
// Created by 99sun on 08-08-2026.
//

#include <stdint.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "driver/rmt_tx.h"
#include "driver/gpio.h"
#include "tmc2209_dev.h"
#include "TMC2209.h"

static const char *TAG = "tmc2209_stepdir";

#define STEPDIR_RESOLUTION_HZ  1000000u
#define STEPDIR_BUF_MAX        48u
#define STEPDIR_MIN_RATE       16u
#define STEPDIR_MAX_RATE       100000u
#define STEPDIR_INFINITE       INT64_MAX

// ============================================================
// Private pulse-engine state
// ============================================================

struct tmc2209_stepdir {
    rmt_channel_handle_t chan;
    rmt_encoder_handle_t enc;
    gpio_num_t step_pin;
    gpio_num_t dir_pin;

    uint32_t rate;
    volatile uint32_t period;
    volatile int64_t remaining;
    volatile bool running;
    volatile bool busy;

    /* Position tracking (3.2) */
    volatile int64_t emitted;     // signed cumulative microsteps since init
    volatile uint32_t last_n;     // steps in the chunk most recently transmitted
    volatile int8_t dir_sign;     // +1 forward, -1 reverse (matches DIR pin)

    rmt_symbol_word_t symbols[STEPDIR_BUF_MAX];
};

// ============================================================
// Internal helpers
// ============================================================

static uint32_t IRAM_ATTR rate_to_period(uint32_t rate)
{
    return STEPDIR_RESOLUTION_HZ / rate;
}

static uint32_t IRAM_ATTR chunk_steps(const struct tmc2209_stepdir *sd)
{
    uint32_t n = sd->rate / 50;   // ~20 ms worth of steps
    if (n < 1) n = 1;
    if (n > STEPDIR_BUF_MAX) n = STEPDIR_BUF_MAX;
    return n;
}

static void IRAM_ATTR encode_chunk(struct tmc2209_stepdir *sd, uint32_t n)
{
    uint32_t half = sd->period / 2;
    if (half < 1) half = 1;

    for (uint32_t i = 0; i < n; i++) {
        sd->symbols[i].duration0 = half;
        sd->symbols[i].level0    = 1;
        sd->symbols[i].duration1 = half;
        sd->symbols[i].level1    = 0;
    }
}

static esp_err_t IRAM_ATTR transmit_chunk(struct tmc2209_stepdir *sd, uint32_t n)
{
    encode_chunk(sd, n);

    rmt_transmit_config_t cfg = {
        .loop_count = 0,
        .flags.eot_level = 0,
    };
    return rmt_transmit(sd->chan, sd->enc, sd->symbols,
                        n * sizeof(rmt_symbol_word_t), &cfg);
}

// ============================================================
// Refill callback (ISR context)
// ============================================================
static bool IRAM_ATTR stepdir_tx_done_cb(rmt_channel_handle_t chan,
                                         const rmt_tx_done_event_data_t *edata,
                                         void *user_ctx)
{
    struct tmc2209_stepdir *sd = (struct tmc2209_stepdir *)user_ctx;

    // The chunk that just completed had size last_n: count it as emitted.
    sd->emitted += (int64_t)sd->last_n * (int64_t)sd->dir_sign;
    sd->last_n = 0;

    if (!sd->running) {
        return false;
    }

    uint32_t n = chunk_steps(sd);

    if (sd->remaining != STEPDIR_INFINITE) {
        if (sd->remaining <= 0) {
            sd->running = false;
            sd->busy = false;
            return false;
        }
        if ((int64_t)n > sd->remaining) {
            n = (uint32_t)sd->remaining;
        }
        sd->remaining -= n;
    }

    sd->last_n = n;          // remember so the next completion can count it
    transmit_chunk(sd, n);
    return false;
}

// ============================================================
// Internal cleanup helper
// ============================================================

static void stepdir_destroy(struct tmc2209_stepdir *sd)
{
    if (sd == NULL) return;
    if (sd->enc != NULL) rmt_del_encoder(sd->enc);
    if (sd->chan != NULL) {
        rmt_disable(sd->chan);
        rmt_del_channel(sd->chan);
    }
    free(sd);
}

// ============================================================
// Lifecycle
// ============================================================

esp_err_t tmc2209_stepdir_init(tmc2209_dev_t *dev)
{
    if (dev == NULL) return ESP_ERR_INVALID_ARG;
    if (dev->stepdir != NULL) {
        ESP_LOGW(TAG, "stepdir already initialized");
        return ESP_OK;
    }
    if (!dev->stepdir_cfg.enabled) {
        ESP_LOGE(TAG, "stepdir not enabled in tmc2209_config_t");
        return ESP_ERR_INVALID_STATE;
    }

    const tmc2209_stepdir_config_t *cfg = &dev->stepdir_cfg;
    if (cfg->step_gpio < 0 || cfg->dir_gpio < 0) {
        ESP_LOGE(TAG, "step/dir GPIOs not configured (set them in tmc2209_config_t)");
        return ESP_ERR_INVALID_ARG;
    }

    struct tmc2209_stepdir *sd = calloc(1, sizeof(*sd));
    if (sd == NULL) return ESP_ERR_NO_MEM;

    sd->step_pin = (gpio_num_t)cfg->step_gpio;
    sd->dir_pin  = (gpio_num_t)cfg->dir_gpio;
    sd->dir_sign = 1;        // idle forward
    sd->emitted  = 0;
    sd->last_n   = 0;

    esp_err_t err = gpio_set_direction(sd->dir_pin, GPIO_MODE_OUTPUT);
    if (err != ESP_OK) { stepdir_destroy(sd); return err; }
    gpio_set_level(sd->dir_pin, 0);

    rmt_tx_channel_config_t chan_cfg = {
        .gpio_num = sd->step_pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = STEPDIR_RESOLUTION_HZ,
        .mem_block_symbols = STEPDIR_BUF_MAX,
        .trans_queue_depth = 4,
    };
    err = rmt_new_tx_channel(&chan_cfg, &sd->chan);
    if (err != ESP_OK) { stepdir_destroy(sd); return err; }

    rmt_copy_encoder_config_t enc_cfg;
    err = rmt_new_copy_encoder(&enc_cfg, &sd->enc);
    if (err != ESP_OK) { stepdir_destroy(sd); return err; }

    rmt_tx_event_callbacks_t cbs = { .on_trans_done = stepdir_tx_done_cb };
    err = rmt_tx_register_event_callbacks(sd->chan, &cbs, sd);
    if (err != ESP_OK) { stepdir_destroy(sd); return err; }

    err = rmt_enable(sd->chan);
    if (err != ESP_OK) { stepdir_destroy(sd); return err; }

    // Force the TMC2209 to listen to the STEP pin (VACTUAL = 0)
    if (dev->mutex != NULL) xSemaphoreTake(dev->mutex, portMAX_DELAY);
    tmc2209_writeRegister(dev->ic_id, TMC2209_VACTUAL, 0);
    if (dev->mutex != NULL) xSemaphoreGive(dev->mutex);

    dev->stepdir = sd;
    ESP_LOGI(TAG, "stepdir initialized (step=%d, dir=%d)", cfg->step_gpio, cfg->dir_gpio);
    return ESP_OK;
}

esp_err_t tmc2209_stepdir_deinit(tmc2209_dev_t *dev)
{
    if (dev == NULL) return ESP_ERR_INVALID_ARG;
    struct tmc2209_stepdir *sd = dev->stepdir;
    if (sd == NULL) return ESP_ERR_INVALID_STATE;

    sd->running = false;
    sd->busy = false;

    gpio_num_t step_pin = sd->step_pin;
    stepdir_destroy(sd);
    dev->stepdir = NULL;

    gpio_set_direction(step_pin, GPIO_MODE_OUTPUT);
    gpio_set_level(step_pin, 0);

    ESP_LOGI(TAG, "stepdir deinitialized");
    return ESP_OK;
}

// ============================================================
// Direction & rate
// ============================================================

esp_err_t tmc2209_set_direction(tmc2209_dev_t *dev, bool forward)
{
    if (dev == NULL || dev->stepdir == NULL) return ESP_ERR_INVALID_STATE;
    struct tmc2209_stepdir *sd = dev->stepdir;

    sd->dir_sign = forward ? 1 : -1;
    gpio_set_level(sd->dir_pin, forward ? 1 : 0);
    esp_rom_delay_us(2);   // DIR setup time before the next step edge
    return ESP_OK;
}

esp_err_t tmc2209_set_step_rate(tmc2209_dev_t *dev, uint32_t steps_per_sec)
{
    if (dev == NULL || dev->stepdir == NULL) return ESP_ERR_INVALID_STATE;
    struct tmc2209_stepdir *sd = dev->stepdir;

    if (steps_per_sec < STEPDIR_MIN_RATE) steps_per_sec = STEPDIR_MIN_RATE;
    if (steps_per_sec > STEPDIR_MAX_RATE) steps_per_sec = STEPDIR_MAX_RATE;

    sd->rate = steps_per_sec;
    sd->period = rate_to_period(steps_per_sec);
    return ESP_OK;
}

// ============================================================
// Starting / stopping
// ============================================================

esp_err_t tmc2209_start_stepping(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->stepdir == NULL) return ESP_ERR_INVALID_STATE;
    struct tmc2209_stepdir *sd = dev->stepdir;

    if (sd->rate == 0) {
        ESP_LOGE(TAG, "call tmc2209_set_step_rate() first");
        return ESP_ERR_INVALID_STATE;
    }
    if (sd->busy) {
        ESP_LOGE(TAG, "a counted move is already running");
        return ESP_ERR_INVALID_STATE;
    }

    sd->remaining = STEPDIR_INFINITE;
    sd->busy = false;
    sd->running = true;

    uint32_t n = chunk_steps(sd);
    sd->last_n = n;
    return transmit_chunk(sd, n);
}

esp_err_t tmc2209_stop_stepping(tmc2209_dev_t *dev)
{
    if (dev == NULL || dev->stepdir == NULL) return ESP_ERR_INVALID_STATE;
    struct tmc2209_stepdir *sd = dev->stepdir;

    sd->running = false;   // callback stops refilling after current chunk
    sd->busy = false;
    sd->remaining = 0;
    return ESP_OK;
}

esp_err_t tmc2209_move_steps(tmc2209_dev_t *dev, int32_t steps)
{
    if (dev == NULL || dev->stepdir == NULL) return ESP_ERR_INVALID_STATE;
    struct tmc2209_stepdir *sd = dev->stepdir;

    if (steps == 0) return ESP_OK;
    if (sd->rate == 0) {
        ESP_LOGE(TAG, "call tmc2209_set_step_rate() first");
        return ESP_ERR_INVALID_STATE;
    }
    if (sd->running) {
        ESP_LOGE(TAG, "already stepping; stop first");
        return ESP_ERR_INVALID_STATE;
    }

    bool forward = (steps > 0);
    sd->dir_sign = forward ? 1 : -1;
    gpio_set_level(sd->dir_pin, forward ? 1 : 0);
    esp_rom_delay_us(2);

    int64_t n = (steps > 0) ? (int64_t)steps : -(int64_t)steps;

    sd->remaining = n;
    sd->busy = true;
    sd->running = true;

    uint32_t first = chunk_steps(sd);
    sd->last_n = first;
    return transmit_chunk(sd, first);
}

esp_err_t tmc2209_stepdir_is_busy(tmc2209_dev_t *dev, bool *busy)
{
    if (dev == NULL || busy == NULL) return ESP_ERR_INVALID_ARG;
    if (dev->stepdir == NULL) {
        *busy = false;
        return ESP_ERR_INVALID_STATE;
    }
    *busy = dev->stepdir->busy;
    return ESP_OK;
}

esp_err_t tmc2209_stepdir_get_position(tmc2209_dev_t *dev, int64_t *out_steps)
{
    if (dev == NULL || out_steps == NULL) return ESP_ERR_INVALID_ARG;
    if (dev->stepdir == NULL) return ESP_ERR_INVALID_STATE;

    /* Best-effort 64-bit snapshot on a 32-bit target (feedback, not metrology). */
    *out_steps = dev->stepdir->emitted;
    return ESP_OK;
}