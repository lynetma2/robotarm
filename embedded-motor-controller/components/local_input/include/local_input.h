//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize pot + buttons + RGB selection LED. */
esp_err_t local_input_init(void);

/** Start the local input task (buttons -> motion, pot -> profile). */
void local_input_start(void);

#ifdef __cplusplus
}
#endif