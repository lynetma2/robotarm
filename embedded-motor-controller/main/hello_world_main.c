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
#include "config_store_nvs.h"
#include "motor_config_service.h"
#include "config_console.h"
#include "wifi_ap.h"
#include "config_ws.h"
#include "wifi_input.h"
#include "board_profile.h"

static const char *TAG = "main";

/**
 * @brief Arbitrator task: reads all input sources and enforces priority
 */
static void input_arbitrator_task(void *arg)
{
    jog_input_state_t local_state = {0};
    jog_input_state_t wifi_state  = {0};
    jog_input_state_t final_state = {0};

    while (1) {
        if (local_hw_provider.read_state(&local_state) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to read local input");
        }
        wifi_input_provider.read_state(&wifi_state);

        if (local_state.source_active) {
            // Physical buttons held: hard override.
            final_state = local_state;
        } else {
            final_state = wifi_state;
            // Local profile button still works while WiFi drives motion.
            if (local_state.profile_cmd != INPUT_PROFILE_NONE) {
                final_state.profile_cmd = local_state.profile_cmd;
            }
        }

        jog_controller_post_input(&final_state);
        vTaskDelay(pdMS_TO_TICKS(1000 / JOG_TASK_RATE_HZ));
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

    config_store_t store;
    ESP_ERROR_CHECK(config_store_nvs_init(&store));

    ESP_ERROR_CHECK(local_hw_provider.init());
    ESP_ERROR_CHECK(wifi_input_provider.init());

    static int reserved[8];
    size_t reserved_n = board_profile_reserved_gpios(reserved, 8);

    motor_config_service_deps_t svc_deps = {
        .store = &store,
        .default_motor_count = 2,
        .board_defaults = board_profile_defaults,
        .reserved_gpios = reserved,
        .reserved_count = reserved_n,
    };
    ESP_ERROR_CHECK(motor_config_service_init(&svc_deps));
    ESP_ERROR_CHECK(motor_config_service_apply_boot());   // motors come up from config

    ESP_ERROR_CHECK(jog_controller_init());
    jog_controller_start();
    xTaskCreate(input_arbitrator_task, "arbitrator", 4096, NULL, 5, NULL);

    ESP_ERROR_CHECK(wifi_ap_init());
    ESP_ERROR_CHECK(config_ws_init());
    ESP_ERROR_CHECK(config_console_init());

    if (motor_config_service_reboot_required()) {
        ESP_LOGW(TAG, "Stored pinout differs from active — reboot to apply.");
    }
    ESP_LOGI(TAG, "System ready.");

    // Main thread can just idle or handle WiFi/OTA later
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}