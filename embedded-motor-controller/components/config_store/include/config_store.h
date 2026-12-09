//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "esp_err.h"
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Port for persistent configuration storage.
 * Implementations (like NVS) provide the concrete functions.
 */
typedef struct {
    void *ctx;
    esp_err_t (*load)(void *ctx, motor_config_set_t *out);
    esp_err_t (*save)(void *ctx, const motor_config_set_t *in);
    esp_err_t (*erase)(void *ctx);
} config_store_t;

#ifdef __cplusplus
}
#endif
