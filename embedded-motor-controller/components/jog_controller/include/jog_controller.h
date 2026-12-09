#pragma once
#include "esp_err.h"
#include "jog_input.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize motors (via motor_manager), RGB LED, and the input queue.
 * Does NOT initialize buttons/pot - those belong to input providers.
 */
esp_err_t jog_controller_init(void);

/** Start the single jog task (owns ramp + motor application). */
void jog_controller_start(void);

/**
 * Submit the latest arbitrated input state. Safe to call from another task.
 * Latest value wins; the jog task consumes it at its own fixed rate.
 */
void jog_controller_post_input(const jog_input_state_t *input);

#ifdef __cplusplus
}
#endif
