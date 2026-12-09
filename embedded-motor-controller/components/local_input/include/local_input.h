//
// Created by 99sun on 09-12-2026.
//

#pragma once

#include "jog_input.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The concrete input provider for local hardware (buttons + potentiometer).
 *
 * This provider implements the jog_input_provider_t interface.
 * It sets source_active = true ONLY when a jog button is physically held,
 * enabling the "Physical > Wi-Fi" priority arbitration in main.c.
 */
extern const jog_input_provider_t local_hw_provider;

#ifdef __cplusplus
}
#endif