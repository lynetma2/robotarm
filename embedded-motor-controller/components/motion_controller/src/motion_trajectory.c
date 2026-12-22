#include "motion_trajectory.h"

int32_t motion_ramp_toward(int32_t current, int32_t target,
                           int32_t accel_step, int32_t decel_step)
{
    if (current == target) return current;

    bool crossing = (current > 0 && target < 0) || (current < 0 && target > 0);
    int32_t aim = crossing ? 0 : target;

    bool slowing = (aim == 0) ||
                   (current > 0 && aim < current) ||
                   (current < 0 && aim > current);
    int32_t step = slowing ? decel_step : accel_step;
    if (step < 1) step = 1;

    if (current < aim) {
        int32_t next = current + step;
        return next > aim ? aim : next;
    } else {
        int32_t next = current - step;
        return next < aim ? aim : next;
    }
}

bool motion_move_should_decel(int64_t remaining_steps,
                              int32_t current_vel_steps_s,
                              int32_t decel_steps_s2)
{
    if (remaining_steps <= 0) return true;
    if (decel_steps_s2 <= 0) return true;

    int64_t v = current_vel_steps_s;
    if (v < 0) v = -v;
    if (v == 0) return false;

    /* v^2 fits int64 for any realistic step rate (<= ~1e5). */
    int64_t stopping_distance = (v * v) / (2 * (int64_t)decel_steps_s2);
    return remaining_steps <= stopping_distance;
}

bool motion_deadman_expired(int64_t last_heartbeat_us,
                            int64_t now_us,
                            int64_t timeout_us)
{
    if (last_heartbeat_us == 0) return true;
    return (now_us - last_heartbeat_us) > timeout_us;
}