#include "jog_controller.h"
#include "motion_controller.h"
#include "app_config.h"
#include "rgb_led.h"
#include "esp_log.h"

static const char *TAG = "jog_shim";

typedef enum { PROFILE_MOTOR_1 = 0, PROFILE_MOTOR_2, PROFILE_BOTH } jog_profile_t;
#define PROFILE_COUNT 3

static jog_profile_t s_profile = PROFILE_MOTOR_1;
static bool s_local_active = false;

static const uint8_t s_profile_color[PROFILE_COUNT][3] = {
    [PROFILE_MOTOR_1] = { 255, 0, 0 },
    [PROFILE_MOTOR_2] = { 0, 0, 255 },
    [PROFILE_BOTH]    = { 255, 0, 255 },
};

static uint8_t profile_mask(jog_profile_t p)
{
    switch (p) {
        case PROFILE_MOTOR_1: return MOTION_MOTOR_1_BIT;
        case PROFILE_MOTOR_2: return MOTION_MOTOR_2_BIT;
        default:              return MOTION_MOTOR_BOTH;
    }
}

static void apply_profile(jog_profile_t p)
{
    if (p == s_profile) return;
    s_profile = p;
    rgb_led_set(s_profile_color[p][0], s_profile_color[p][1], s_profile_color[p][2]);
    ESP_LOGI(TAG, "Profile -> %s", p == PROFILE_MOTOR_1 ? "M1" : p == PROFILE_MOTOR_2 ? "M2" : "BOTH");
}

esp_err_t jog_controller_init(void)
{
    ESP_ERROR_CHECK(rgb_led_init());
    rgb_led_set(s_profile_color[s_profile][0], s_profile_color[s_profile][1], s_profile_color[s_profile][2]);
    return motion_controller_init();
}

void jog_controller_start(void)
{
    motion_controller_start();
}

void jog_controller_post_input(const jog_input_state_t *input)
{
    if (!input) return;

    switch (input->profile_cmd) {
        case INPUT_PROFILE_CYCLE: apply_profile((s_profile + 1) % PROFILE_COUNT); break;
        case INPUT_PROFILE_M1:    apply_profile(PROFILE_MOTOR_1); break;
        case INPUT_PROFILE_M2:    apply_profile(PROFILE_MOTOR_2); break;
        case INPUT_PROFILE_BOTH:  apply_profile(PROFILE_BOTH); break;
        default: break;
    }

    uint8_t sel = profile_mask(s_profile);
    uint8_t other = (uint8_t)(MOTION_MOTOR_BOTH & ~sel);

    if (input->source_active) {
        // Physical input actively commanding: hard override.
        motion_controller_set_velocity(sel, input->target_speed);
        if (other) motion_controller_set_velocity(other, 0);
        s_local_active = true;
    } else if (s_local_active) {
        // Release edge: controlled stop once, then stay quiet so WS commands persist.
        motion_controller_stop(sel);
        if (other) motion_controller_stop(other);
        s_local_active = false;
    }
    // Steady inactive: ignore (do not clobber WS-driven motion).
}

void jog_controller_get_motion(jog_motion_t *out)
{
    if (!out) return;
    motion_feedback_t fb;
    motion_controller_get_feedback(&fb);
    uint8_t idx = (s_profile == PROFILE_MOTOR_2) ? 1 : 0;
    out->current_speed = (int32_t)fb.m[idx].velocity_deg_s;  // legacy display; unused by new WS
    out->target_speed  = out->current_speed;
    out->profile       = (uint8_t)s_profile;
}