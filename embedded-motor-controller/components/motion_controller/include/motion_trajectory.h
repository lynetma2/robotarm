//
// motion_trajectory.h — pure ramp / trapezoid / dead-man math (hardware units)
//
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Linear ramp with separate accel/decel steps (per tick).
 * On a sign reversal it aims at zero first, then accelerates the other way
 * on a later tick. Steps are clamped to >= 1.
 */
int32_t motion_ramp_toward(int32_t current, int32_t target,
                           int32_t accel_step, int32_t decel_step);

/**
 * Trapezoidal move decision: true when we must start decelerating now to
 * stop at (or before) the remaining distance.
 * stopping_distance = v^2 / (2 * decel).
 * remaining_steps and current_vel are magnitudes/signs in µsteps and µsteps/s.
 * A non-positive decel is treated as "stop immediately" (returns true).
 */
bool motion_move_should_decel(int64_t remaining_steps,
                              int32_t current_vel_steps_s,
                              int32_t decel_steps_s2);

/**
 * Dead-man expiry. All values in microseconds.
 * last_heartbeat_us == 0 means "never received" -> expired.
 */
bool motion_deadman_expired(int64_t last_heartbeat_us,
                            int64_t now_us,
                            int64_t timeout_us);

#ifdef __cplusplus
}
#endif