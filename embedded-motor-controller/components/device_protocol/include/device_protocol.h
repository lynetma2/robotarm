//
// device_protocol.h — frozen wire contract (firmware mirror of device.types.ts)
//
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define DEVICE_SCHEMA_VERSION      4u

/* Timing — must match device.types.ts */
#define DEVICE_DEADMAN_MS          600
#define DEVICE_JOG_HEARTBEAT_MS    150
#define DEVICE_MOTION_POLL_MS      110

/* Motor selection / direction */
#define DEVICE_SEL_M1              "m1"
#define DEVICE_SEL_M2              "m2"
#define DEVICE_SEL_BOTH            "both"

/* Motion commands */
#define DEVICE_CMD_JOG             "jog"
#define DEVICE_CMD_STOP            "stop"
#define DEVICE_CMD_EMERGENCY_STOP  "emergency_stop"
#define DEVICE_CMD_MOVE_TO         "move_to"
#define DEVICE_CMD_MOVE_BY         "move_by"
#define DEVICE_CMD_SET_ZERO        "set_zero"
#define DEVICE_CMD_GET_MOTION      "get_motion"

/* Config / device commands */
#define DEVICE_CMD_GET_CONFIG      "get_config"
#define DEVICE_CMD_GET_STATE       "get_state"
#define DEVICE_CMD_GET_PINS        "get_pins"
#define DEVICE_CMD_GET_LIMITS      "get_limits"
#define DEVICE_CMD_GET_PROFILE     "get_motion_profile"
#define DEVICE_CMD_GET_INFO        "get_info"
#define DEVICE_CMD_UPDATE_TMC      "update_tmc"
#define DEVICE_CMD_SET_LIMITS      "set_limits"
#define DEVICE_CMD_SET_PROFILE     "set_motion_profile"
#define DEVICE_CMD_SET_PINS        "set_pins"
#define DEVICE_CMD_SET_BACKEND     "set_backend"
#define DEVICE_CMD_COMMIT          "commit"
#define DEVICE_CMD_RESET           "reset"
#define DEVICE_CMD_REBOOT          "reboot"

/* Frozen error codes (frontend branches on these exact strings) */
#define DEVICE_ERR_INVALID_JSON    "invalid_json"
#define DEVICE_ERR_MISSING_CMD     "missing_cmd"
#define DEVICE_ERR_UNKNOWN_CMD     "unknown_cmd"
#define DEVICE_ERR_BAD_ARGS        "bad_args"
#define DEVICE_ERR_BAD_MOTOR       "bad_motor"
#define DEVICE_ERR_NO_FIELDS       "no_fields"
#define DEVICE_ERR_BAD_STATE       "bad_state"   /* e.g. set_zero while moving */
/* Internal failures pass through esp_err_to_name(). */

#ifdef __cplusplus
}
#endif