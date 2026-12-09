#pragma once
#include "esp_err.h"
#include "jog_input.h"  // Add this include

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the jog controller (motors, LED, etc.)
 *
 * This no longer initializes buttons/pot - those are handled by input providers.
 */
esp_err_t jog_controller_init(void);

/**
 * @brief Start the jog controller task
 */
void jog_controller_start(void);

/**
 * @brief Update the jog controller with new input state
 *
 * Call this from your main loop or arbitrator task.
 * The jog controller will ramp and apply motor commands based on this state.
 */
void jog_controller_update(const jog_input_state_t* input_state);

#ifdef __cplusplus
}
#endif
