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

static const char *TAG = "main";

/**
 * @brief Arbitrator task: reads all input sources and enforces priority
 */
static void input_arbitrator_task(void *arg)
{
    jog_input_state_t local_state = {0};
    jog_input_state_t final_state = {0};

    while (1) {
        // 1. Read from local hardware
        if (local_hw_provider.read_state(&local_state) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to read local input");
        }

        // 2. Future: Read from Wi-Fi
        // jog_input_state_t wifi_state = {0};
        // wifi_provider.read_state(&wifi_state);

        // 3. Apply priority: Physical > Wi-Fi
        if (local_state.source_active) {
            // User is physically interacting: HARD OVERRIDE
            final_state = local_state;
        } else {
            // User is not touching controls: allow Wi-Fi (or idle)
            // For now, just use local_state (which will be 0/safe)
            final_state = local_state;

            // Future: final_state = wifi_state;
        }

        // 4. Feed the arbitrated state to the jog controller
        jog_controller_update(&final_state);

        // Run at the same rate as the jog controller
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

    // 1. Initialize input providers
    ESP_ERROR_CHECK(local_hw_provider.init());
    // Future: ESP_ERROR_CHECK(wifi_provider.init());

    // 2. Initialize and start the jog controller
    ESP_ERROR_CHECK(jog_controller_init());
    jog_controller_start();

    // 3. Start the arbitrator task
    xTaskCreate(input_arbitrator_task, "arbitrator", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "System ready.");

    // Main thread can just idle or handle WiFi/OTA later
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}