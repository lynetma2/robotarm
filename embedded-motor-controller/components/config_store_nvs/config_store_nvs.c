//
// Created by 99sun on 09-12-2026.
//

#include "config_store_nvs.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "esp_crc.h"
#include <string.h>
#include <stddef.h>

static const char *TAG = "cfg_nvs";
#define NVS_NAMESPACE "motor_cfg"
#define NVS_KEY       "config_v1"

// Wrapper struct for NVS blob to ensure integrity
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t crc32;
    motor_config_set_t payload;
} nvs_config_blob_t;

#define NVS_MAGIC 0xC0FFEE01

static esp_err_t nvs_load(void *ctx, motor_config_set_t *out) {
    (void)ctx;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) return ESP_ERR_NOT_FOUND;

    size_t required = 0;
    err = nvs_get_blob(handle, NVS_KEY, NULL, &required);
    if (err != ESP_OK) {
        nvs_close(handle);
        return ESP_ERR_NOT_FOUND;
    }

    const size_t header_len = offsetof(nvs_config_blob_t, payload);
    if (required != sizeof(nvs_config_blob_t)) {
        // Wrong size => a different (old) schema layout. Test device: ignore it.
        nvs_close(handle);
        ESP_LOGW(TAG, "Stored blob size %u != expected %u -> ignoring",
                 (unsigned)required, (unsigned)sizeof(nvs_config_blob_t));
        return ESP_ERR_NOT_FOUND;
    }

    uint8_t buf[sizeof(nvs_config_blob_t)];
    err = nvs_get_blob(handle, NVS_KEY, buf, &required);
    nvs_close(handle);
    if (err != ESP_OK) return ESP_ERR_NOT_FOUND;

    nvs_config_blob_t *blob = (nvs_config_blob_t *)buf;
    if (blob->magic != NVS_MAGIC) return ESP_ERR_NOT_FOUND;

    uint32_t calc_crc = esp_crc32_le(UINT32_MAX, buf + header_len, sizeof(motor_config_set_t));
    if (calc_crc != blob->crc32) {
        ESP_LOGE(TAG, "CRC32 mismatch! NVS config corrupted.");
        return ESP_ERR_INVALID_CRC;
    }

    // No migration on the test device: accept only the exact current schema.
    uint32_t schema;
    memcpy(&schema, buf + header_len, sizeof(schema));
    if (schema != MOTOR_CONFIG_SCHEMA_VERSION) {
        ESP_LOGW(TAG, "Stored schema v%lu != current v%u -> clearing",
                 (unsigned long)schema, (unsigned)MOTOR_CONFIG_SCHEMA_VERSION);
        return ESP_ERR_NOT_FOUND;
    }

    memcpy(out, buf + header_len, sizeof(motor_config_set_t));
    ESP_LOGI(TAG, "Loaded config from NVS (schema v%lu, rev %lu).",
             (unsigned long)out->schema_version, (unsigned long)out->revision);
    return ESP_OK;
}

static esp_err_t nvs_save(void *ctx, const motor_config_set_t *in) {
    (void)ctx;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS namespace for writing: %s", esp_err_to_name(err));
        return err;
    }

    nvs_config_blob_t blob = {
        .magic = NVS_MAGIC,
        .crc32 = esp_crc32_le(UINT32_MAX, (const uint8_t *)in, sizeof(*in)),
        .payload = *in
    };

    err = nvs_set_blob(handle, NVS_KEY, &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Successfully saved config to NVS (rev %lu).", in->revision);
    } else {
        ESP_LOGE(TAG, "Failed to save config to NVS: %s", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t nvs_erase(void *ctx) {
    (void)ctx;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;

    err = nvs_erase_key(handle, NVS_KEY);
    if (err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    ESP_LOGI(TAG, "Erased config from NVS.");
    return (err == ESP_ERR_NVS_NOT_FOUND) ? ESP_OK : err;
}

esp_err_t config_store_nvs_init(config_store_t *out_store) {
    if (out_store == NULL) return ESP_ERR_INVALID_ARG;

    // Initialize NVS flash partition
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition was truncated or version mismatch, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    out_store->ctx = NULL; // NVS uses its own handles per operation
    out_store->load = nvs_load;
    out_store->save = nvs_save;
    out_store->erase = nvs_erase;

    ESP_LOGI(TAG, "NVS config store initialized.");
    return ESP_OK;
}