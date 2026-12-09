//
// Created by 99sun on 09-12-2026.
//

#pragma once
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    INPUT_PROFILE_NONE = 0,
    INPUT_PROFILE_M1,
    INPUT_PROFILE_M2,
    INPUT_PROFILE_BOTH,
    INPUT_PROFILE_CYCLE // A command to cycle to the next profile
} input_profile_cmd_t;

// The unified state that ANY input source must provide
typedef struct {
    int32_t target_speed;       // Signed: >0 = CW, <0 = CCW, 0 = Idle
    input_profile_cmd_t profile_cmd; // Profile request (or CYCLE)
    bool source_active;         // True if this input source currently has control
} jog_input_state_t;

// The interface for an input provider
typedef struct {
    const char* name;
    esp_err_t (*init)(void);
    esp_err_t (*read_state)(jog_input_state_t* out_state);
} jog_input_provider_t;