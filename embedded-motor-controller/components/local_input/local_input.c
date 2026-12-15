//
// Created by 99sun on 09-12-2026.
//

#include "local_input.h"
#include "app_config.h"
#include "pot.h"
#include "app_buttons.h"
#include "motor_config_service.h"

#include "esp_log.h"
#include "esp_check.h"

static const char *TAG = "local_input";

// ============================================================
// Private State (Hidden from the rest of the app)
// ============================================================
static pot_t *s_pot = NULL;
static volatile bool s_btn1_clicked = false;
static volatile bool s_btn2_held = false;
static volatile bool s_btn3_held = false;

// ============================================================
// Helpers
// ============================================================
static int32_t pot_to_speed(float f)
{
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;

    int32_t lo = JOG_MIN_SPEED, hi = JOG_MAX_SPEED;
    motion_limits_t lim;
    if (motor_config_service_common_limits(&lim) == ESP_OK) {
        lo = lim.min_speed_usteps_s;
        hi = lim.max_speed_usteps_s;
    }
    if (hi < lo) hi = lo;
    return lo + (int32_t)(f * (float)(hi - lo));
}

// ============================================================
// Button Callbacks (Run in iot_button task: keep them trivial!)
// ============================================================
static void on_btn1_single_click(void *arg, void *usr_data)
{
    s_btn1_clicked = true;
}

static void on_btn2_down(void *arg, void *usr_data) { s_btn2_held = true; }
static void on_btn2_up(void *arg, void *usr_data)   { s_btn2_held = false; }
static void on_btn3_down(void *arg, void *usr_data) { s_btn3_held = true; }
static void on_btn3_up(void *arg, void *usr_data)   { s_btn3_held = false; }

// ============================================================
// jog_input_provider_t Implementation
// ============================================================
static esp_err_t local_init(void)
{
    ESP_LOGI(TAG, "Initializing local hardware inputs...");

    // 1. Initialize Potentiometer
    pot_config_t pot_cfg = {
        .unit = HW_POT_ADC_UNIT,
        .channel = HW_POT_ADC_CHANNEL,
        .samples = 8,
    };
    ESP_RETURN_ON_ERROR(pot_create(&pot_cfg, &s_pot), TAG, "Failed to create pot");

    // 2. Initialize Buttons
    ESP_RETURN_ON_ERROR(app_buttons_init(), TAG, "Failed to init buttons");

    // 3. Register Callbacks
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_1, BUTTON_SINGLE_CLICK, on_btn1_single_click, NULL), TAG, "Btn 1 reg failed");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_2, BUTTON_PRESS_DOWN, on_btn2_down, NULL), TAG, "Btn 2 down reg failed");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_2, BUTTON_PRESS_UP, on_btn2_up, NULL), TAG, "Btn 2 up reg failed");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_3, BUTTON_PRESS_DOWN, on_btn3_down, NULL), TAG, "Btn 3 down reg failed");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_3, BUTTON_PRESS_UP, on_btn3_up, NULL), TAG, "Btn 3 up reg failed");

    ESP_LOGI(TAG, "Local hardware inputs ready.");
    return ESP_OK;
}

static esp_err_t local_read_state(jog_input_state_t *out_state)
{
    if (out_state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // 1. Read Potentiometer (defaults to 0.0 on error for safety)
    float pot_val = 0.0f;
    pot_read(s_pot, &pot_val); // Ignoring return for brevity; pot_read handles internal errors gracefully

    int32_t magnitude = pot_to_speed(pot_val);

    // 2. Determine Direction and Active State
    // Note: If BOTH are held, it falls through to IDLE (target=0), which is a safe default.
    if (s_btn2_held && !s_btn3_held) {
        out_state->target_speed = magnitude;
        out_state->source_active = true; // Physical input is actively commanding motion
    } else if (s_btn3_held && !s_btn2_held) {
        out_state->target_speed = -magnitude;
        out_state->source_active = true; // Physical input is actively commanding motion
    } else {
        out_state->target_speed = 0;
        out_state->source_active = false; // No physical jog command; Wi-Fi can take over
    }

    // 3. Handle Profile Cycle (consume the flag atomically)
    if (s_btn1_clicked) {
        out_state->profile_cmd = INPUT_PROFILE_CYCLE;
        s_btn1_clicked = false; // Consume the event
    } else {
        out_state->profile_cmd = INPUT_PROFILE_NONE;
    }

    return ESP_OK;
}

// ============================================================
// Public Provider Instance
// ============================================================
const jog_input_provider_t local_hw_provider = {
    .name = "Local Hardware (Pot + Buttons)",
    .init = local_init,
    .read_state = local_read_state,
};