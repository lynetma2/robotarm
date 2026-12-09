//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "config_store.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize the NVS config store.
 * Call this once at boot.
 */
esp_err_t config_store_nvs_init(config_store_t *out_store);

#ifdef __cplusplus
}
#endif
