//
// Created by 99sun on 10-12-2026.
//

#pragma once
#include <stddef.h>
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Migrate a raw stored payload into the current motor_config_set_t.
 * Accepts current schema, or upgrades schema v1 -> v2.
 */
motor_cfg_status_t motor_config_migrate(const void *payload, size_t payload_len,
                                        motor_config_set_t *out);

#ifdef __cplusplus
}
#endif
