//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include "motor_config_types.h"

#ifdef __cplusplus
extern "C" {
#endif

motor_cfg_status_t motor_cfg_validate_tmc(const tmc_settings_t *s,
                                          uint32_t *rejected_mask);

motor_cfg_status_t motor_cfg_validate_limits(const motion_limits_t *l,
                                             uint32_t *rejected_mask);

motor_cfg_status_t motor_cfg_validate_pins(const motor_pins_t *p,
                                           uint32_t *rejected_mask,
                                           uint32_t *warning_mask);

/* One motor, including conflicts against caller-supplied reserved pins. */
motor_cfg_status_t motor_cfg_validate_motor(const motor_config_t *m,
                                            const int *reserved_gpios,
                                            size_t reserved_count,
                                            motor_cfg_motor_report_t *report);

/* Whole document: schema, count, per-motor checks, cross-motor pin conflicts. */
motor_cfg_status_t motor_cfg_validate_set(const motor_config_set_t *set,
                                          const int *reserved_gpios,
                                          size_t reserved_count,
                                          motor_cfg_set_report_t *report);

#ifdef __cplusplus
}
#endif