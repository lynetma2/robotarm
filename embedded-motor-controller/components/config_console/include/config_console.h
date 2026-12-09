//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Start the serial config console (REPL) on the console UART. */
esp_err_t config_console_init(void);

#ifdef __cplusplus
}
#endif
