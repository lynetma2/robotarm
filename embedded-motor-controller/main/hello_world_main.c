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

static const char *TAG = "main_test";

// Temporary spy task to verify local_input works
static void input_spy_task(void *arg)
{
    // 1. Initialize the hardware provider
    ESP_ERROR_CHECK(local_hw_provider.init());

    jog_input_state_t state = {0};

    while (1) {
        // 2. Read the state every 200ms
        if (local_hw_provider.read_state(&state) == ESP_OK) {
            ESP_LOGI(TAG, "Speed: %5ld | Active: %s | Profile Cmd: %d",
                     state.target_speed,
                     state.source_active ? "YES" : "NO ",
                     state.profile_cmd);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
        state.profile_cmd = INPUT_PROFILE_NONE; // Reset cycle command after logging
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

    ESP_LOGI(TAG, "Starting Input Spy Test...");

    // Start the spy task
    xTaskCreate(input_spy_task, "input_spy", 4096, NULL, 5, NULL);

    //printf("Doing motor jog now\n");

    // Initialize and start the application, commented out while testing...
    // ESP_ERROR_CHECK(jog_controller_init());
    // jog_controller_start();

    // Main thread can just idle or handle WiFi/OTA later
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}