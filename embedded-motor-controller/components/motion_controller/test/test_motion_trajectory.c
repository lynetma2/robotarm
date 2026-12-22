//
// test_motion_trajectory.c — host unit tests for the pure motion math
//
#include <stdio.h>
#include "motion_trajectory.h"

static int g_failures = 0;
#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failures++; } \
} while (0)

static void test_ramp(void)
{
    /* accelerate toward target, clamped at target */
    CHECK(motion_ramp_toward(0, 100, 10, 10) == 10);
    CHECK(motion_ramp_toward(95, 100, 10, 10) == 100);
    CHECK(motion_ramp_toward(100, 100, 10, 10) == 100);

    /* decelerate toward zero */
    CHECK(motion_ramp_toward(100, 0, 10, 10) == 90);
    CHECK(motion_ramp_toward(5, 0, 10, 10) == 0);

    /* sign reversal aims at zero first (uses decel) */
    CHECK(motion_ramp_toward(50, -50, 10, 20) == 30);
    CHECK(motion_ramp_toward(-50, 50, 10, 20) == -30);

    /* negative-direction acceleration */
    CHECK(motion_ramp_toward(0, -100, 10, 10) == -10);
    CHECK(motion_ramp_toward(-95, -100, 10, 10) == -100);

    /* steps clamped to >= 1 */
    CHECK(motion_ramp_toward(0, 100, 0, 0) == 1);
}

static void test_should_decel(void)
{
    /* v=1000, decel=1000 -> stopping distance = 500 steps */
    CHECK(motion_move_should_decel(501, 1000, 1000) == false);
    CHECK(motion_move_should_decel(500, 1000, 1000) == true);
    CHECK(motion_move_should_decel(100, 1000, 1000) == true);

    /* sign of velocity does not matter (magnitude used) */
    CHECK(motion_move_should_decel(500, -1000, 1000) == true);

    /* already at / past target -> decel (stop) */
    CHECK(motion_move_should_decel(0, 1000, 1000) == true);
    CHECK(motion_move_should_decel(-5, 1000, 1000) == true);

    /* stationary with distance left -> keep accelerating */
    CHECK(motion_move_should_decel(1000, 0, 1000) == false);

    /* invalid decel -> fail safe to stop */
    CHECK(motion_move_should_decel(1000, 1000, 0) == true);
}

static void test_deadman(void)
{
    const int64_t timeout = 600 * 1000; /* 600 ms expressed in microseconds */
    const int64_t last = 1000;

    CHECK(motion_deadman_expired(0, 1000, timeout) == true);                 /* never received */
    CHECK(motion_deadman_expired(last, last + 1, timeout) == false);         /* fresh heartbeat */
    CHECK(motion_deadman_expired(last, last + timeout, timeout) == false);   /* exactly at window edge */
    CHECK(motion_deadman_expired(last, last + timeout + 1, timeout) == true);/* just past window */
}

int main(void)
{
    test_ramp();
    test_should_decel();
    test_deadman();
    if (g_failures) { printf("%d check(s) FAILED\n", g_failures); return 1; }
    printf("All checks passed\n");
    return 0;
}