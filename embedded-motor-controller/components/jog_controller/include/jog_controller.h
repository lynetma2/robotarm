#pragma once
#include <stdint.h>
#include "esp_err.h"
#include "jog_input.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t jog_controller_init(void);
void jog_controller_start(void);
void jog_controller_post_input(const jog_input_state_t *input);

typedef struct {
    int32_t current_speed;
    int32_t target_speed;
    uint8_t profile;      /* 0 = M1, 1 = M2, 2 = BOTH */
} jog_motion_t;

/** Best-effort snapshot for display only. */
void jog_controller_get_motion(jog_motion_t *out);

#ifdef __cplusplus
}
#endif