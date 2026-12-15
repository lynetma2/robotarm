#include "jog_controller.h"
#include "app_config.h"
#include "motor_manager.h"
#include "motor_config_service.h"
#include "rgb_led.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

static const char *TAG = "jog_ctrl";

typedef enum {
    PROFILE_MOTOR_1 = 0,
    PROFILE_MOTOR_2,
    PROFILE_BOTH,
} jog_profile_t;
#define PROFILE_COUNT 3

static jog_profile_t s_profile = PROFILE_MOTOR_1;
static int32_t s_current_speed = 0;
static int32_t s_target_speed  = 0;
static QueueHandle_t s_input_q = NULL;

static const uint8_t s_profile_color[PROFILE_COUNT][3] = {
    [PROFILE_MOTOR_1] = { 255, 0, 0 },
    [PROFILE_MOTOR_2] = { 0, 0, 255 },
    [PROFILE_BOTH]    = { 255, 0, 255 },
};

static inline int32_t i32_min(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t i32_max(int32_t a, int32_t b) { return a > b ? a : b; }

static motion_limits_t limits_for(uint8_t idx)
{
    motion_limits_t l = {
        .max_speed_usteps_s = JOG_MAX_SPEED,
        .accel_usteps_s2    = (int32_t)JOG_ACCEL,
        .min_speed_usteps_s = JOG_MIN_SPEED,
        .decel_usteps_s2    = (int32_t)JOG_ACCEL,
    };
    motion_limits_t got;
    if (motor_config_service_get_limits(idx, &got) == ESP_OK) l = got;
    return l;
}

static motion_limits_t effective_limits(void)
{
    motion_limits_t a = limits_for(0);
    if (s_profile == PROFILE_MOTOR_1) return a;

    motion_limits_t b = limits_for(1);
    if (s_profile == PROFILE_MOTOR_2) return b;

    motion_limits_t r;
    r.max_speed_usteps_s = i32_min(a.max_speed_usteps_s, b.max_speed_usteps_s);
    r.accel_usteps_s2    = i32_min(a.accel_usteps_s2,    b.accel_usteps_s2);
    r.decel_usteps_s2    = i32_min(a.decel_usteps_s2,    b.decel_usteps_s2);
    r.min_speed_usteps_s = i32_max(a.min_speed_usteps_s, b.min_speed_usteps_s);
    return r;
}

/**
 * Linear ramp with separate accel/decel.
 * On a sign reversal we aim at zero first (using decel), then accelerate
 * in the new direction on a later tick.
 */
static int32_t ramp_toward(int32_t current, int32_t target,
                           int32_t accel_step, int32_t decel_step)
{
    if (current == target) return current;

    bool crossing = (current > 0 && target < 0) || (current < 0 && target > 0);
    int32_t aim = crossing ? 0 : target;

    bool slowing = (aim == 0) ||
                   (current > 0 && aim < current) ||
                   (current < 0 && aim > current);
    int32_t step = slowing ? decel_step : accel_step;
    if (step < 1) step = 1;

    if (current < aim) {
        int32_t next = current + step;
        return next > aim ? aim : next;
    } else {
        int32_t next = current - step;
        return next < aim ? aim : next;
    }
}

static void apply_to_motors(int32_t speed)
{
    switch (s_profile) {
        case PROFILE_MOTOR_1:
            motor_manager_apply(MOTOR_MANAGER_MOTOR_1, speed);
            motor_manager_apply(MOTOR_MANAGER_MOTOR_2, 0);
            break;
        case PROFILE_MOTOR_2:
            motor_manager_apply(MOTOR_MANAGER_MOTOR_1, 0);
            motor_manager_apply(MOTOR_MANAGER_MOTOR_2, speed);
            break;
        case PROFILE_BOTH:
            motor_manager_apply(MOTOR_MANAGER_MOTOR_1, speed);
            motor_manager_apply(MOTOR_MANAGER_MOTOR_2, speed);
            break;
    }
}

static void apply_profile(jog_profile_t p)
{
    if (p == s_profile) return;
    s_profile = p;
    s_current_speed = 0;
    rgb_led_set(s_profile_color[s_profile][0],
                s_profile_color[s_profile][1],
                s_profile_color[s_profile][2]);
    ESP_LOGI(TAG, "Profile -> %s",
        s_profile == PROFILE_MOTOR_1 ? "Motor 1" :
        s_profile == PROFILE_MOTOR_2 ? "Motor 2" : "BOTH");
}

static void jog_task(void *arg)
{
    const float dt = 1.0f / JOG_TASK_RATE_HZ;
    const TickType_t input_timeout = pdMS_TO_TICKS(2000 / JOG_TASK_RATE_HZ);

    while (1) {
        jog_input_state_t input = {0};
        if (xQueueReceive(s_input_q, &input, input_timeout) != pdTRUE) {
            input.target_speed = 0;
            input.profile_cmd = INPUT_PROFILE_NONE;
        }

        switch (input.profile_cmd) {
            case INPUT_PROFILE_CYCLE: apply_profile((s_profile + 1) % PROFILE_COUNT); break;
            case INPUT_PROFILE_M1:    apply_profile(PROFILE_MOTOR_1); break;
            case INPUT_PROFILE_M2:    apply_profile(PROFILE_MOTOR_2); break;
            case INPUT_PROFILE_BOTH:  apply_profile(PROFILE_BOTH);    break;
            default: break;
        }

        motion_limits_t lim = effective_limits();

        int32_t target = input.target_speed;
        if (target >  lim.max_speed_usteps_s) target =  lim.max_speed_usteps_s;
        if (target < -lim.max_speed_usteps_s) target = -lim.max_speed_usteps_s;

        int32_t accel_step = (int32_t)(lim.accel_usteps_s2 * dt);
        int32_t decel_step = (int32_t)(lim.decel_usteps_s2 * dt);
        if (accel_step < 1) accel_step = 1;
        if (decel_step < 1) decel_step = 1;

        s_current_speed = ramp_toward(s_current_speed, target, accel_step, decel_step);
        s_target_speed  = target;

        apply_to_motors(s_current_speed);
    }
}

esp_err_t jog_controller_init(void)
{
    ESP_LOGI(TAG, "Initializing jog controller...");

    ESP_ERROR_CHECK(rgb_led_init());
    rgb_led_set(s_profile_color[PROFILE_MOTOR_1][0],
                s_profile_color[PROFILE_MOTOR_1][1],
                s_profile_color[PROFILE_MOTOR_1][2]);

    s_input_q = xQueueCreate(1, sizeof(jog_input_state_t));
    if (s_input_q == NULL) return ESP_ERR_NO_MEM;

    ESP_LOGI(TAG, "Jog controller ready.");
    return ESP_OK;
}

void jog_controller_start(void)
{
    xTaskCreate(jog_task, "jog_task", 4096, NULL, 5, NULL);
}

void jog_controller_post_input(const jog_input_state_t *input)
{
    if (input == NULL || s_input_q == NULL) return;
    xQueueOverwrite(s_input_q, input);
}

void jog_controller_get_motion(jog_motion_t *out)
{
    if (out == NULL) return;
    out->current_speed = s_current_speed;
    out->target_speed  = s_target_speed;
    out->profile       = (uint8_t)s_profile;
}