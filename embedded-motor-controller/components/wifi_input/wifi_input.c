//
// Created by 99sun on 10-12-2026.
//

#include "wifi_input.h"
#include "app_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "motor_config_service.h"

static const char *TAG = "wifi_input";

// If no fresh jog command arrives within this window, fail safe to stop.
#define WIFI_JOG_TIMEOUT_MS 600

static SemaphoreHandle_t s_mutex = NULL;
static jog_input_state_t s_state = {0};
static int64_t s_last_us = 0;
static input_profile_cmd_t s_pending_profile = INPUT_PROFILE_NONE;

static esp_err_t wifi_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "WiFi jog input ready (timeout %d ms)", WIFI_JOG_TIMEOUT_MS);
    return ESP_OK;
}

static esp_err_t wifi_read(jog_input_state_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    jog_input_state_t r = {0};

    if (s_mutex && xSemaphoreTake(s_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        int64_t now = esp_timer_get_time();
        bool fresh = (now - s_last_us) <= ((int64_t)WIFI_JOG_TIMEOUT_MS * 1000);
        if (fresh) {
            r.target_speed  = s_state.target_speed;
            r.source_active = s_state.source_active;
        } else {
            r.target_speed  = 0;      // fail safe
            r.source_active = false;
        }
        r.profile_cmd = s_pending_profile;
        s_pending_profile = INPUT_PROFILE_NONE;
        xSemaphoreGive(s_mutex);
    }
    *out = r;
    return ESP_OK;
}

esp_err_t wifi_input_jog(int32_t speed)
{
    int32_t lim = motor_config_service_max_speed_any();
    if (lim <= 0) lim = JOG_MAX_SPEED;
    if (speed >  lim) speed =  lim;
    if (speed < -lim) speed = -lim;
    if (!s_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_state.target_speed  = speed;
    s_state.source_active = (speed != 0);
    s_last_us = esp_timer_get_time();
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

void wifi_input_stop(void)
{
    if (!s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_state.target_speed  = 0;
    s_state.source_active = false;
    s_last_us = esp_timer_get_time();
    xSemaphoreGive(s_mutex);
}

void wifi_input_request_profile(input_profile_cmd_t cmd)
{
    if (!s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_pending_profile = cmd;
    xSemaphoreGive(s_mutex);
}

int32_t wifi_input_max_speed(void)
{
    int32_t lim = motor_config_service_max_speed_any();
    return lim > 0 ? lim : JOG_MAX_SPEED;
}
const jog_input_provider_t wifi_input_provider = {
    .name = "WiFi",
    .init = wifi_init,
    .read_state = wifi_read,
};