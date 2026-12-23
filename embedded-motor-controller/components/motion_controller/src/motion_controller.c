//
// motion_controller.c — single motion task, per-motor state machines
//
#include "motion_controller.h"
#include "motion_trajectory.h"
#include "motor_config_service.h"
#include "motor_config_derive.h"
#include "motor_manager.h"
#include "device_protocol.h"
#include "app_config.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "motion_ctrl";

#define MOVE_DONE_TOL_STEPS  2   // snap to IDLE within this many steps of target

typedef enum { MODE_IDLE = 0, MODE_JOG, MODE_MOVE, MODE_STOP } mode_t;

typedef struct {
    mode_t   mode;
    int32_t  current_vel;
    int32_t  target_vel;
    int64_t  position_steps;
    int64_t  zero_offset;
    int64_t  move_target_steps;
    int64_t  last_heartbeat_us;
    bool     move_decel;          // true once a move has entered its decel phase

    tmc_settings_t      tmc;
    motor_mechanics_t   mechanics;
    float    k;
    float    max_speed_deg_s;
    float    accel_deg_s2;
    float    decel_deg_s2;
    uint16_t last_microsteps;
    uint16_t last_full_steps;
    bool     have_cache;
} motor_state_t;

static motor_state_t s_m[MOTION_MOTOR_COUNT];
static SemaphoreHandle_t s_lock = NULL;

#define LOCK()   do { if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY); } while (0)
#define UNLOCK() do { if (s_lock) xSemaphoreGive(s_lock); } while (0)

static bool mask_valid(uint8_t mask) { return mask != 0 && (mask & ~MOTION_MOTOR_BOTH) == 0; }

static void refresh_params(motor_state_t *st, const motor_config_t *cfg)
{
    uint16_t micro = cfg->tmc.microsteps;
    uint16_t full  = cfg->mechanics.full_steps_per_rev;

    if (st->have_cache && (micro != st->last_microsteps || full != st->last_full_steps)) {
        st->zero_offset = st->position_steps;   // reference lost -> zero
    }
    st->last_microsteps = micro;
    st->last_full_steps = full;
    st->have_cache = true;

    st->tmc = cfg->tmc;
    st->mechanics = cfg->mechanics;
    st->k = motor_usteps_per_output_deg(&cfg->tmc, &cfg->mechanics);
    float pmax = cfg->profile.max_speed_deg_s;
    float lmax = cfg->limits_deg.max_speed_deg_s;
    st->max_speed_deg_s = (pmax < lmax) ? pmax : lmax;
    st->accel_deg_s2 = cfg->profile.acceleration_deg_s2;
    st->decel_deg_s2 = cfg->profile.deceleration_deg_s2;
}

static void apply_hw(uint8_t idx, int32_t vel)
{
    motor_manager_apply((motor_manager_id_t)idx, vel);
}

static void emergency_action(uint8_t idx)
{
    s_m[idx].current_vel = 0;
    s_m[idx].target_vel = 0;
    s_m[idx].mode = MODE_IDLE;
    s_m[idx].move_decel = false;
    apply_hw(idx, 0);
}

static void tick_motor(uint8_t idx, const motor_config_t *cfg, float dt, int64_t now_us)
{
    motor_state_t *st = &s_m[idx];
    refresh_params(st, cfg);

    motor_pins_t active;
    bool stepdir = (motor_manager_get_pins((motor_manager_id_t)idx, &active) == ESP_OK)
                   && active.backend == MOTION_BACKEND_STEPDIR;
    if (stepdir) {
        int64_t hw = 0;
        if (motor_manager_get_position((motor_manager_id_t)idx, &hw) == ESP_OK)
            st->position_steps = hw;
    } else {
        st->position_steps += (int64_t)(st->current_vel * dt);
    }

    float k = st->k > 0 ? st->k : 1.0f;
    int32_t max_u  = (int32_t)(st->max_speed_deg_s * k);
    int32_t acc_st = (int32_t)(st->accel_deg_s2 * k * dt);
    int32_t dec_st = (int32_t)(st->decel_deg_s2 * k * dt);
    if (max_u < 1) max_u = 1;

    switch (st->mode) {
        case MODE_JOG:
            if (st->last_heartbeat_us != 0 &&
                motion_deadman_expired(st->last_heartbeat_us, now_us,
                                       (int64_t)DEVICE_DEADMAN_MS * 1000)) {
                st->mode = MODE_STOP;
                st->target_vel = 0;
            }
            break;

        case MODE_MOVE: {
            int64_t remaining = st->move_target_steps - st->position_steps;
            int64_t mag = remaining < 0 ? -remaining : remaining;
            int32_t dir = remaining >= 0 ? 1 : -1;
            int32_t decel_u = (int32_t)(st->decel_deg_s2 * k);

            if (mag <= MOVE_DONE_TOL_STEPS) {
                st->mode = MODE_IDLE; st->target_vel = 0; st->move_decel = false;
            } else if (st->move_decel && st->current_vel == 0) {
                // finished decelerating near the target -> done (no re-accel dither)
                st->mode = MODE_IDLE; st->target_vel = 0; st->move_decel = false;
            } else if (motion_move_should_decel(mag, st->current_vel, decel_u)) {
                st->target_vel = 0; st->move_decel = true;
            } else {
                st->target_vel = dir * max_u; st->move_decel = false;
            }
            break;
        }

        case MODE_STOP:
            st->target_vel = 0;
            st->move_decel = false;
            if (st->current_vel == 0) st->mode = MODE_IDLE;
            break;

        case MODE_IDLE:
        default:
            st->target_vel = 0;
            break;
    }

    st->current_vel = motion_ramp_toward(st->current_vel, st->target_vel, acc_st, dec_st);
    apply_hw(idx, st->current_vel);
}

static void motion_task(void *arg)
{
    const float dt = 1.0f / (float)MOTION_TASK_RATE_HZ;
    TickType_t last = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(1000 / MOTION_TASK_RATE_HZ);

    for (;;) {
        motor_config_set_t cfg;
        if (motor_config_service_get(&cfg) == ESP_OK) {
            int64_t now = esp_timer_get_time();
            LOCK();
            for (uint8_t i = 0; i < MOTION_MOTOR_COUNT && i < cfg.count; i++)
                tick_motor(i, &cfg.motor[i], dt, now);
            UNLOCK();
        }
        vTaskDelayUntil(&last, period);
    }
}

esp_err_t motion_controller_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) return ESP_ERR_NO_MEM;
    }
    memset(s_m, 0, sizeof(s_m));
    ESP_LOGI(TAG, "motion controller ready");
    return ESP_OK;
}

void motion_controller_start(void)
{
    xTaskCreate(motion_task, "motion_task", 4096, NULL, 5, NULL);
}

esp_err_t motion_controller_jog(uint8_t mask, int8_t direction)
{
    if (!mask_valid(mask) || (direction != 1 && direction != -1)) return ESP_ERR_INVALID_ARG;
    int64_t now = esp_timer_get_time();
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        motor_state_t *st = &s_m[i];
        float k = st->k > 0 ? st->k : 1.0f;
        st->target_vel = (int32_t)(direction * st->max_speed_deg_s * k);
        st->mode = MODE_JOG;
        st->move_decel = false;
        st->last_heartbeat_us = now;
    }
    UNLOCK();
    return ESP_OK;
}

esp_err_t motion_controller_set_velocity(uint8_t mask, int32_t speed)
{
    if (!mask_valid(mask)) return ESP_ERR_INVALID_ARG;
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        s_m[i].target_vel = speed;
        s_m[i].mode = (speed == 0) ? MODE_STOP : MODE_JOG;
        s_m[i].move_decel = false;
        s_m[i].last_heartbeat_us = 0;
    }
    UNLOCK();
    return ESP_OK;
}

esp_err_t motion_controller_stop(uint8_t mask)
{
    if (!mask_valid(mask)) return ESP_ERR_INVALID_ARG;
    ESP_LOGI(TAG, "stop mask=0x%02x", mask);
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        s_m[i].mode = MODE_STOP;
        s_m[i].target_vel = 0;
        s_m[i].move_decel = false;
        s_m[i].move_target_steps = s_m[i].position_steps;  // cancel pending move
        s_m[i].last_heartbeat_us = 0;
    }
    UNLOCK();
    return ESP_OK;
}

esp_err_t motion_controller_emergency_stop(uint8_t mask)
{
    if (!mask_valid(mask)) return ESP_ERR_INVALID_ARG;
    ESP_LOGI(TAG, "emergency_stop mask=0x%02x", mask);
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++)
        if (mask & (1u << i)) emergency_action(i);
    UNLOCK();
    return ESP_OK;
}

esp_err_t motion_controller_move_to(uint8_t mask, double angle)
{
    if (!mask_valid(mask)) return ESP_ERR_INVALID_ARG;
    ESP_LOGI(TAG, "move_to mask=0x%02x angle=%.2f", mask, angle);
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        motor_state_t *st = &s_m[i];
        st->move_target_steps = st->zero_offset + motor_output_deg_to_steps(angle, &st->tmc, &st->mechanics);
        st->mode = MODE_MOVE;
        st->move_decel = false;
        st->last_heartbeat_us = 0;
    }
    UNLOCK();
    return ESP_OK;
}

esp_err_t motion_controller_move_by(uint8_t mask, double angle)
{
    if (!mask_valid(mask)) return ESP_ERR_INVALID_ARG;
    ESP_LOGI(TAG, "move_by mask=0x%02x angle=%.2f", mask, angle);
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        motor_state_t *st = &s_m[i];
        st->move_target_steps = st->position_steps + motor_output_deg_to_steps(angle, &st->tmc, &st->mechanics);
        st->mode = MODE_MOVE;
        st->move_decel = false;
        st->last_heartbeat_us = 0;
    }
    UNLOCK();
    return ESP_OK;
}

esp_err_t motion_controller_set_zero(uint8_t mask)
{
    if (!mask_valid(mask)) return ESP_ERR_INVALID_ARG;
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        if (s_m[i].mode != MODE_IDLE || s_m[i].current_vel != 0) {
            UNLOCK();
            return ESP_ERR_INVALID_STATE;   // WS maps to bad_state
        }
    }
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++)
        if (mask & (1u << i)) s_m[i].zero_offset = s_m[i].position_steps;
    UNLOCK();
    ESP_LOGI(TAG, "set_zero mask=0x%02x", mask);
    return ESP_OK;
}

void motion_controller_get_feedback(motion_feedback_t *out)
{
    if (!out) return;
    LOCK();
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++) {
        motor_state_t *st = &s_m[i];
        float k = st->k > 0 ? st->k : 1.0f;
        out->m[i].angle_deg = (double)(st->position_steps - st->zero_offset) / (double)k;
        out->m[i].velocity_deg_s = (float)st->current_vel / k;
        out->m[i].moving = (st->mode != MODE_IDLE) || (st->current_vel != 0);
    }
    UNLOCK();
}

bool motion_controller_is_idle(uint8_t mask)
{
    if (!mask_valid(mask)) return false;
    LOCK();
    bool idle = true;
    for (uint8_t i = 0; i < MOTION_MOTOR_COUNT; i++)
        if (mask & (1u << i))
            if (s_m[i].mode != MODE_IDLE || s_m[i].current_vel != 0) idle = false;
    UNLOCK();
    return idle;
}