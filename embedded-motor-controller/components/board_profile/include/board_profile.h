//
// Created by 99sun on 10-12-2026.
//

#pragma once
#include <stddef.h>
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Factory defaults for THIS board: real pins, currents, limits from app_config. */
void board_profile_defaults(motor_config_set_t *out);

/** GPIOs the motors must never claim (buttons, pot, LED). Returns count written. */
size_t board_profile_reserved_gpios(int *buf, size_t cap);

#ifdef __cplusplus
}
#endif