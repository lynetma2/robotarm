#include "jog_controller.h"
#include "app_config.h"
#include "motor_manager.h"
#include "rgb_led.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

static const char *TAG = "jog_ctrl";

// ============================================================
// Profile state (owned exclusively by jog_task)
// ============================================================
typedef enum {
    PROFILE_MOTOR_1 = 0,
    PROFILE_MOTOR_2,
    PROFILE_BOTH,
} jog_profile_t;
#define PROFILE_COUNT 3

static jog_profile_t s_profile = PROFILE_MOTOR_1;
static int32_t s_current_speed = 0;   // signed, usteps/s
static QueueHandle_t s_input_q = NULL;

static const uint8_t s_profile_color[PROFILE_COUNT][3] = {
    [PROFILE_MOTOR_1] = { 255, 0, 0 },   // Red
    [PROFILE_MOTOR_2] = { 0, 0, 255 },   // Blue
    [PROFILE_BOTH]    = { 255, 0, 255 }, // Magenta
};

// ============================================================
// Route the ramped speed to the active motor(s)
// ============================================================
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
    s_current_speed = 0; // safety ramp reset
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
    const int32_t ramp_step = (int32_t)(JOG_ACCEL * dt);
    // Tolerate a little scheduling jitter; safe-stop if the producer stalls.
    const TickType_t input_timeout = pdMS_TO_TICKS(2000 / JOG_TASK_RATE_HZ);

    while (1) {
        jog_input_state_t input = {0};

        // Block until the arbitrator posts a fresh state. The arbitrator posts
        // at JOG_TASK_RATE_HZ, so this also sets our loop rate. On timeout we
        // fall through with target_speed = 0 (safe stop).
        if (xQueueReceive(s_input_q, &input, input_timeout) != pdTRUE) {
            input.target_speed = 0;
            input.profile_cmd = INPUT_PROFILE_NONE;
        }

        // 1. Profile change
        switch (input.profile_cmd) {
            case INPUT_PROFILE_CYCLE: apply_profile((s_profile + 1) % PROFILE_COUNT); break;
            case INPUT_PROFILE_M1:    apply_profile(PROFILE_MOTOR_1); break;
            case INPUT_PROFILE_M2:    apply_profile(PROFILE_MOTOR_2); break;
            case INPUT_PROFILE_BOTH:  apply_profile(PROFILE_BOTH);    break;
            default: break;
        }

        // 2. Ramp toward target
        int32_t target = input.target_speed;
        int32_t speed = s_current_speed;
        if (speed < target) {
            speed = (speed + ramp_step > target) ? target : speed + ramp_step;
        } else if (speed > target) {
            speed = (speed - ramp_step < target) ? target : speed - ramp_step;
        }
        s_current_speed = speed;

        // 3. Apply
        apply_to_motors(speed);
    }
}

// ============================================================
// Public API
// ============================================================
esp_err_t jog_controller_init(void)
{
    ESP_LOGI(TAG, "Initializing jog controller...");

    ESP_ERROR_CHECK(motor_manager_init());
    ESP_ERROR_CHECK(rgb_led_init());

    rgb_led_set(s_profile_color[PROFILE_MOTOR_1][0],
                s_profile_color[PROFILE_MOTOR_1][1],
                s_profile_color[PROFILE_MOTOR_1][2]);

    // Length 1: latest input wins (xQueueOverwrite requires length 1).
    s_input_q = xQueueCreate(1, sizeof(jog_input_state_t));
    if (s_input_q == NULL) {
        ESP_LOGE(TAG, "Failed to create input queue");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Jog controller ready.");
    return ESP_OK;
}

void jog_controller_start(void)
{
    xTaskCreate(jog_task, "jog_task", 4096, NULL, 5, NULL);
}

void jog_controller_post_input(const jog_input_state_t *input)
{
    if (input == NULL || s_input_q == NULL) {
        return;
    }
    xQueueOverwrite(s_input_q, input);
}