//
// local_input.c — buttons jog via motion_controller; pot edits profile.max_speed
//
#include "local_input.h"
#include "app_config.h"
#include "pot.h"
#include "app_buttons.h"
#include "rgb_led.h"
#include "motion_controller.h"
#include "motor_config_service.h"
#include "motor_config_types.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_check.h"

static const char *TAG = "local_input";

#define LOCAL_TASK_RATE_HZ   MOTION_TASK_RATE_HZ
#define POT_DEADBAND_DEG_S   5.0f          // ignore tiny speed noise
#define POT_MOVE_DELTA       0.02f         // normalized knob movement to count as "turned"
#define POT_SETTLE_US        (2500LL * 1000)

typedef enum { SEL_M1 = 0, SEL_M2, SEL_BOTH } local_sel_t;
#define SEL_COUNT 3

static pot_t *s_pot = NULL;
static volatile bool s_btn1_clicked = false;
static volatile bool s_btn2_held = false;
static volatile bool s_btn3_held = false;

static local_sel_t s_sel = SEL_M1;
static bool s_jog_active = false;
static bool s_led_ok = false;

static float s_applied[2];
static float s_persisted[2];
static int64_t s_last_change_us[2];
static float s_last_pot_f = -1.0f;

static const uint8_t s_sel_color[SEL_COUNT][3] = {
    [SEL_M1]   = { 255, 0, 0 },
    [SEL_M2]   = { 0, 0, 255 },
    [SEL_BOTH] = { 255, 0, 255 },
};

static uint8_t sel_mask(local_sel_t s)
{
    switch (s) {
        case SEL_M1: return MOTION_MOTOR_1_BIT;
        case SEL_M2: return MOTION_MOTOR_2_BIT;
        default:     return MOTION_MOTOR_BOTH;
    }
}

static void show_sel(void)
{
    if (!s_led_ok) return;
    rgb_led_set(s_sel_color[s_sel][0], s_sel_color[s_sel][1], s_sel_color[s_sel][2]);
}

static float fabsf_local(float x) { return x < 0 ? -x : x; }

static void on_btn1_single_click(void *arg, void *usr) { s_btn1_clicked = true; }
static void on_btn2_down(void *arg, void *usr) { s_btn2_held = true; }
static void on_btn2_up(void *arg, void *usr)   { s_btn2_held = false; }
static void on_btn3_down(void *arg, void *usr) { s_btn3_held = true; }
static void on_btn3_up(void *arg, void *usr)   { s_btn3_held = false; }

static void pot_update_profile(uint8_t mask, int64_t now)
{
    float f = 0.0f;
    if (pot_read(s_pot, &f) != ESP_OK) return;
    if (f < 0) f = 0;
    if (f > 1) f = 1;

    // First read just seeds the reference; no write.
    if (s_last_pot_f < 0.0f) { s_last_pot_f = f; return; }

    // Only act when the knob actually moved. Otherwise leave the profile alone
    // so web-UI edits are not clobbered by the physical knob position.
    bool moved = fabsf_local(f - s_last_pot_f) > POT_MOVE_DELTA;
    if (moved) {
        s_last_pot_f = f;
        for (uint8_t i = 0; i < 2; i++) {
            if (!(mask & (1u << i))) continue;
            motion_limits_deg_t lim;
            if (motor_config_service_get_limits_deg(i, &lim) != ESP_OK) continue;
            float lo = lim.min_speed_deg_s, hi = lim.max_speed_deg_s;
            if (hi < lo) hi = lo;
            float target = lo + f * (hi - lo);

            motion_profile_t p = { .max_speed_deg_s = target };
            config_update_result_t r;
            if (motor_config_service_update_profile(i, PROF_F_MAX_SPEED, &p,
                                                    true, false, &r) == ESP_OK) {
                s_applied[i] = target;
                s_last_change_us[i] = now;
            }
        }
    }

    // Conservative persist: only after a real movement has settled.
    for (uint8_t i = 0; i < 2; i++) {
        if (!(mask & (1u << i))) continue;
        if ((now - s_last_change_us[i]) > POT_SETTLE_US &&
            fabsf_local(s_applied[i] - s_persisted[i]) > POT_DEADBAND_DEG_S) {
            motion_profile_t p = { .max_speed_deg_s = s_applied[i] };
            config_update_result_t r;
            if (motor_config_service_update_profile(i, PROF_F_MAX_SPEED, &p,
                                                    true, true, &r) == ESP_OK) {
                s_persisted[i] = s_applied[i];
                ESP_LOGI(TAG, "pot profile persisted motor %u: %.1f deg/s", i, s_applied[i]);
            }
        }
    }
}

static void local_task(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS(1000 / LOCAL_TASK_RATE_HZ);
    TickType_t last = xTaskGetTickCount();

    for (uint8_t i = 0; i < 2; i++) {
        motion_profile_t p;
        if (motor_config_service_get_profile(i, &p) == ESP_OK) {
            s_applied[i] = p.max_speed_deg_s;
            s_persisted[i] = p.max_speed_deg_s;
        }
        s_last_change_us[i] = esp_timer_get_time();
    }

    for (;;) {
        int64_t now = esp_timer_get_time();

        if (s_btn1_clicked) {
            s_btn1_clicked = false;
            s_sel = (local_sel_t)((s_sel + 1) % SEL_COUNT);
            show_sel();
        }

        uint8_t mask = sel_mask(s_sel);
        int8_t dir = 0;
        if (s_btn2_held && !s_btn3_held) dir = 1;
        else if (s_btn3_held && !s_btn2_held) dir = -1;

        if (dir != 0) {
            motion_controller_jog(mask, dir);
            s_jog_active = true;
        } else if (s_jog_active) {
            motion_controller_stop(mask);
            s_jog_active = false;
        }

        pot_update_profile(mask, now);

        vTaskDelayUntil(&last, period);
    }
}

esp_err_t local_input_init(void)
{
    ESP_LOGI(TAG, "Initializing local hardware inputs...");

    pot_config_t pot_cfg = {
        .unit = HW_POT_ADC_UNIT,
        .channel = HW_POT_ADC_CHANNEL,
        .samples = 8,
    };
    ESP_RETURN_ON_ERROR(pot_create(&pot_cfg, &s_pot), TAG, "pot create failed");

    ESP_RETURN_ON_ERROR(app_buttons_init(), TAG, "buttons init failed");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_1, BUTTON_SINGLE_CLICK, on_btn1_single_click, NULL), TAG, "btn1");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_2, BUTTON_PRESS_DOWN, on_btn2_down, NULL), TAG, "btn2 down");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_2, BUTTON_PRESS_UP, on_btn2_up, NULL), TAG, "btn2 up");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_3, BUTTON_PRESS_DOWN, on_btn3_down, NULL), TAG, "btn3 down");
    ESP_RETURN_ON_ERROR(app_buttons_register_cb(APP_BTN_3, BUTTON_PRESS_UP, on_btn3_up, NULL), TAG, "btn3 up");

    // RGB is cosmetic and shares RMT with stepdir; never abort boot on it.
    esp_err_t led = rgb_led_init();
    if (led == ESP_OK) { s_led_ok = true; show_sel(); }
    else ESP_LOGW(TAG, "RGB LED unavailable (%s) — continuing without it", esp_err_to_name(led));

    ESP_LOGI(TAG, "Local hardware inputs ready.");
    return ESP_OK;
}

void local_input_start(void)
{
    xTaskCreate(local_task, "local_input", 4096, NULL, 5, NULL);
}