#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "esp_log.h"
#include "jog_controller.h"
#include "local_input.h"
#include "app_config.h"
#include "motor_manager.h"
#include "config_store_nvs.h"
#include "motor_config_defaults.h"
#include "motor_config_service.h"

static const char *TAG = "main";

/**
 * @brief Arbitrator task: reads all input sources and enforces priority
 */
static void input_arbitrator_task(void *arg)
{
    jog_input_state_t local_state = {0};
    jog_input_state_t final_state = {0};

    while (1) {
        if (local_hw_provider.read_state(&local_state) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to read local input");
        }

        // Priority: Physical > Wi-Fi
        if (local_state.source_active) {
            final_state = local_state;
        } else {
            // No physical command yet; Wi-Fi would go here later.
            final_state = local_state;
            // Future: final_state = wifi_state;
        }

        jog_controller_post_input(&final_state);

        vTaskDelay(pdMS_TO_TICKS(1000 / JOG_TASK_RATE_HZ));
    }
}

static void state_monitor_task(void *arg)
{
    motor_manager_report_t report;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(2000));

        for (int i = 0; i < MOTOR_MANAGER_COUNT; i++) {
            if (motor_manager_read_state(i, &report) == ESP_OK) {
                ESP_LOGI("monitor", "Motor %d: Run=%dmA (%s), Stealth=%s (%s), uSteps=%d (%s)",
                    i,
                    report.effective.run_current_ma,
                    (report.verified_fields & TMC_F_RUN_CURRENT) ? "DEVICE" : "SHADOW",
                    report.effective.stealthchop ? "ON" : "OFF",
                    (report.verified_fields & TMC_F_STEALTHCHOP) ? "DEVICE" : "SHADOW",
                    report.effective.microsteps,
                    (report.shadowed_fields & TMC_F_MICROSTEPS) ? "SHADOW" : "DEFAULT"
                );
            }
        }
    }
}

void app_main(void)
{
    printf("Hello world!\n");

    esp_chip_info_t chip_info;
    uint32_t flash_size;
    esp_chip_info(&chip_info);
    printf("This is %s chip with %d CPU core(s), %s%s%s%s, ",
           CONFIG_IDF_TARGET, chip_info.cores,
           (chip_info.features & CHIP_FEATURE_WIFI_BGN) ? "WiFi/" : "",
           (chip_info.features & CHIP_FEATURE_BT) ? "BT" : "",
           (chip_info.features & CHIP_FEATURE_BLE) ? "BLE" : "",
           (chip_info.features & CHIP_FEATURE_IEEE802154) ? ", 802.15.4 (Zigbee/Thread)" : "");

    unsigned major_rev = chip_info.revision / 100;
    unsigned minor_rev = chip_info.revision % 100;
    printf("silicon revision v%d.%d, ", major_rev, minor_rev);

    if (esp_flash_get_size(NULL, &flash_size) != ESP_OK) {
        printf("Get flash size failed");
        return;
    }
    printf("%" PRIu32 "MB %s flash\n", flash_size / (uint32_t)(1024 * 1024),
           (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "embedded" : "external");
    printf("Minimum free heap size: %" PRIu32 " bytes\n", esp_get_minimum_free_heap_size());

    ESP_LOGI(TAG, "Starting motor controller...");

    // 1. Storage
    config_store_t store;
    ESP_ERROR_CHECK(config_store_nvs_init(&store));

    // 2. Inputs + motors (motor_manager hardware comes up with safe defaults)
    ESP_ERROR_CHECK(local_hw_provider.init());
    ESP_ERROR_CHECK(jog_controller_init());

    // 3. Config service: load config, then apply it to the motors
    motor_config_service_deps_t svc_deps = {
        .store = &store,
        .default_motor_count = 2,   // this bench has two motors
    };
    ESP_ERROR_CHECK(motor_config_service_init(&svc_deps));
    ESP_ERROR_CHECK(motor_config_service_apply_boot());

    // 4. Start tasks
    jog_controller_start();
    xTaskCreate(input_arbitrator_task, "arbitrator", 4096, NULL, 5, NULL);
    xTaskCreate(state_monitor_task, "monitor", 4096, NULL, 3, NULL);

    ESP_LOGI(TAG, "System ready.");

    // Main thread can just idle or handle WiFi/OTA later
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}