//
// Created by 99sun on 09-12-2026.
//

#include "config_ws.h"
#include "esp_http_server.h"
#include "cJSON.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "motor_config_service.h"
#include "motor_manager.h"
#include "motor_config_types.h"
#include "motion_controller.h"
#include "device_protocol.h"
#include <string.h>
#include <stdlib.h>

#include "app_config.h"

static const char* TAG = "config_ws";

extern const uint8_t* index_html_start[] asm("_binary_index_html_start");

static esp_err_t index_handler(httpd_req_t* req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char*)index_html_start, HTTPD_RESP_USE_STRLEN);
}

/* ---------- JSON helpers ---------- */

static cJSON* mechanics_to_json(const motor_mechanics_t* m)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "full_steps_per_rev", m->full_steps_per_rev);
    cJSON_AddNumberToObject(o, "gear_ratio", m->gear_ratio);
    return o;
}

static cJSON* tmc_to_json(const tmc_settings_t* t)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "run_current_ma", t->run_current_ma);
    cJSON_AddNumberToObject(o, "hold_current_ma", t->hold_current_ma);
    cJSON_AddNumberToObject(o, "hold_delay", t->hold_delay);
    cJSON_AddNumberToObject(o, "microsteps", t->microsteps);
    cJSON_AddBoolToObject(o, "stealthchop", t->stealthchop);
    cJSON_AddNumberToObject(o, "tpwmthrs", t->tpwmthrs);
    cJSON_AddBoolToObject(o, "dir_invert", t->dir_invert);
    return o;
}

static cJSON* limits_to_json(const motion_limits_deg_t* l)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "max_speed_deg_s", l->max_speed_deg_s);
    cJSON_AddNumberToObject(o, "min_speed_deg_s", l->min_speed_deg_s);
    return o;
}

static cJSON* profile_to_json(const motion_profile_t* p)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "max_speed_deg_s", p->max_speed_deg_s);
    cJSON_AddNumberToObject(o, "acceleration_deg_s2", p->acceleration_deg_s2);
    cJSON_AddNumberToObject(o, "deceleration_deg_s2", p->deceleration_deg_s2);
    return o;
}

static cJSON* pins_to_json(const motor_pins_t* p)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "uart_port", p->uart_port);
    cJSON_AddNumberToObject(o, "tx_gpio", p->tx_gpio);
    cJSON_AddNumberToObject(o, "rx_gpio", p->rx_gpio);
    cJSON_AddNumberToObject(o, "en_gpio", p->en_gpio);
    cJSON_AddNumberToObject(o, "step_gpio", p->step_gpio);
    cJSON_AddNumberToObject(o, "dir_gpio", p->dir_gpio);
    cJSON_AddNumberToObject(o, "baud_rate", p->baud_rate);
    cJSON_AddNumberToObject(o, "node_address", p->node_address);
    cJSON_AddNumberToObject(o, "r_sense_mohm", p->r_sense_mohm);
    cJSON_AddNumberToObject(o, "backend", p->backend);
    return o;
}

static cJSON* config_to_json(const motor_config_set_t* cfg)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "schema_version", cfg->schema_version);
    cJSON_AddNumberToObject(o, "revision", cfg->revision);
    cJSON_AddNumberToObject(o, "count", cfg->count);
    cJSON* arr = cJSON_CreateArray();
    for (uint8_t i = 0; i < cfg->count; i++) {
        cJSON* m = cJSON_CreateObject();
        cJSON_AddNumberToObject(m, "index", i);
        cJSON_AddItemToObject(m, "tmc", tmc_to_json(&cfg->motor[i].tmc));
        cJSON_AddItemToObject(m, "limits", limits_to_json(&cfg->motor[i].limits_deg));
        cJSON_AddItemToObject(m, "profile", profile_to_json(&cfg->motor[i].profile));
        cJSON_AddItemToObject(m, "pins", pins_to_json(&cfg->motor[i].pins));
        cJSON_AddItemToObject(m, "mechanics", mechanics_to_json(&cfg->motor[i].mechanics));
        cJSON_AddItemToArray(arr, m);
    }
    cJSON_AddItemToObject(o, "motors", arr);
    return o;
}

static cJSON* state_to_json(const motor_manager_report_t* r)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "effective", tmc_to_json(&r->effective));
    cJSON_AddNumberToObject(o, "verified_fields", r->verified_fields);
    cJSON_AddNumberToObject(o, "shadowed_fields", r->shadowed_fields);
    return o;
}

static void send_json(httpd_req_t* req, cJSON* json)
{
    char* str = cJSON_PrintUnformatted(json);
    if (str) {
        httpd_ws_frame_t frame = {
            .final = true,
            .type = HTTPD_WS_TYPE_TEXT,
            .payload = (uint8_t*)str,
            .len = strlen(str),
        };
        httpd_ws_send_frame(req, &frame);
        free(str);
    }
    cJSON_Delete(json);
}

static void send_error(httpd_req_t* req, int id, const char* err)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", id);
    cJSON_AddBoolToObject(o, "ok", false);
    cJSON_AddStringToObject(o, "error", err);
    send_json(req, o);
}

/* ---------- small parsing helpers ---------- */

static int json_int(const cJSON* root, const char* key, int def)
{
    cJSON* j = cJSON_GetObjectItem(root, key);
    return cJSON_IsNumber(j) ? j->valueint : def;
}

static bool parse_selection(const cJSON* root, bool required, uint8_t* out)
{
    cJSON* j = cJSON_GetObjectItem(root, "motors");
    if (!cJSON_IsString(j)) {
        if (required) return false;
        *out = MOTION_MOTOR_BOTH;   // omitted = all motors
        return true;
    }
    const char* s = j->valuestring;
    if (strcmp(s, DEVICE_SEL_M1) == 0)      *out = MOTION_MOTOR_1_BIT;
    else if (strcmp(s, DEVICE_SEL_M2) == 0) *out = MOTION_MOTOR_2_BIT;
    else if (strcmp(s, DEVICE_SEL_BOTH) == 0) *out = MOTION_MOTOR_BOTH;
    else return false;
    return true;
}

static const char* motion_err(esp_err_t err)
{
    if (err == ESP_ERR_INVALID_STATE) return DEVICE_ERR_BAD_STATE;
    if (err == ESP_ERR_INVALID_ARG)   return DEVICE_ERR_BAD_ARGS;
    return esp_err_to_name(err);
}

static void add_mutation(cJSON* resp, const config_update_result_t* r, esp_err_t err)
{
    cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
    if (err == ESP_OK) {
        cJSON_AddNumberToObject(resp, "new_revision", r->new_revision);
        cJSON_AddBoolToObject(resp, "reboot_required", r->reboot_required);
    } else {
        cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
        cJSON_AddNumberToObject(resp, "rejected_fields", r->rejected_fields);
    }
}

static int required_motor(const cJSON* root)
{
    return json_int(root, "motor", -1);
}

/* ---------- command dispatch ---------- */

static void handle_message(httpd_req_t* req, const char* msg)
{
    cJSON* root = cJSON_Parse(msg);
    if (!root) { send_error(req, 0, DEVICE_ERR_INVALID_JSON); return; }

    int id = json_int(root, "id", 0);
    cJSON* jcmd = cJSON_GetObjectItem(root, "cmd");
    const char* cmd = cJSON_IsString(jcmd) ? jcmd->valuestring : NULL;
    if (!cmd) { send_error(req, id, DEVICE_ERR_MISSING_CMD); cJSON_Delete(root); return; }

    cJSON* resp = cJSON_CreateObject();
    cJSON_AddNumberToObject(resp, "id", id);

    /* ================= MOTION (finalized contract) ================= */

    if (strcmp(cmd, DEVICE_CMD_JOG) == 0) {
        uint8_t mask;
        int dir = json_int(root, "direction", 0);
        if (!parse_selection(root, true, &mask) || (dir != 1 && dir != -1)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            esp_err_t err = motion_controller_jog(mask, (int8_t)dir);
            cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
            if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", motion_err(err));
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_STOP) == 0 || strcmp(cmd, DEVICE_CMD_EMERGENCY_STOP) == 0) {
        uint8_t mask;
        if (!parse_selection(root, false, &mask)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            esp_err_t err = (strcmp(cmd, DEVICE_CMD_STOP) == 0)
                ? motion_controller_stop(mask)
                : motion_controller_emergency_stop(mask);
            cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
            if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", motion_err(err));
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_MOVE_TO) == 0 || strcmp(cmd, DEVICE_CMD_MOVE_BY) == 0) {
        uint8_t mask;
        cJSON* ja = cJSON_GetObjectItem(root, "angle_deg");
        if (!parse_selection(root, true, &mask) || !cJSON_IsNumber(ja)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            double angle = ja->valuedouble;
            esp_err_t err = (strcmp(cmd, DEVICE_CMD_MOVE_TO) == 0)
                ? motion_controller_move_to(mask, angle)
                : motion_controller_move_by(mask, angle);
            cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
            if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", motion_err(err));
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_SET_ZERO) == 0) {
        uint8_t mask;
        if (!parse_selection(root, false, &mask)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            esp_err_t err = motion_controller_set_zero(mask);
            cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
            if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", motion_err(err));
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_GET_MOTION) == 0) {
        motion_feedback_t fb;
        motion_controller_get_feedback(&fb);
        cJSON* motion = cJSON_CreateObject();
        cJSON* motors = cJSON_CreateObject();
        const char* names[2] = { "m1", "m2" };
        for (int i = 0; i < 2; i++) {
            cJSON* mo = cJSON_CreateObject();
            cJSON_AddNumberToObject(mo, "angle_deg", fb.m[i].angle_deg);
            cJSON_AddNumberToObject(mo, "velocity_deg_s", fb.m[i].velocity_deg_s);
            cJSON_AddBoolToObject(mo, "moving", fb.m[i].moving);
            cJSON_AddItemToObject(motors, names[i], mo);
        }
        cJSON_AddItemToObject(motion, "motors", motors);
        cJSON_AddBoolToObject(resp, "ok", true);
        cJSON_AddItemToObject(resp, "motion", motion);
    }

    /* ================= CONFIG / DEVICE ================= */

    else if (strcmp(cmd, DEVICE_CMD_GET_CONFIG) == 0) {
        motor_config_set_t cfg;
        esp_err_t err = motor_config_service_get(&cfg);
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err == ESP_OK) cJSON_AddItemToObject(resp, "config", config_to_json(&cfg));
        else cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
        cJSON_AddBoolToObject(resp, "reboot_required", motor_config_service_reboot_required());
    }
    else if (strcmp(cmd, DEVICE_CMD_GET_STATE) == 0) {
        int motor = required_motor(root);
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        if (motor < 0 || motor >= cfg.count) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_MOTOR);
        } else {
            motor_manager_report_t report;
            esp_err_t err = motor_manager_read_state((motor_manager_id_t)motor, &report);
            cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
            if (err == ESP_OK) cJSON_AddItemToObject(resp, "state", state_to_json(&report));
            else cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_UPDATE_TMC) == 0) {
        int motor = required_motor(root);
        cJSON* fields = cJSON_GetObjectItem(root, "fields");
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        if (motor < 0 || motor >= cfg.count || !cJSON_IsObject(fields)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            tmc_settings_t values = {0};
            uint32_t mask = 0;
            cJSON* it;
            if ((it = cJSON_GetObjectItem(fields, "run_current_ma")) && cJSON_IsNumber(it)) { values.run_current_ma = (uint16_t)it->valueint; mask |= TMC_F_RUN_CURRENT; }
            if ((it = cJSON_GetObjectItem(fields, "hold_current_ma")) && cJSON_IsNumber(it)) { values.hold_current_ma = (uint16_t)it->valueint; mask |= TMC_F_HOLD_CURRENT; }
            if ((it = cJSON_GetObjectItem(fields, "hold_delay")) && cJSON_IsNumber(it)) { values.hold_delay = (uint8_t)it->valueint; mask |= TMC_F_HOLD_DELAY; }
            if ((it = cJSON_GetObjectItem(fields, "microsteps")) && cJSON_IsNumber(it)) { values.microsteps = (uint16_t)it->valueint; mask |= TMC_F_MICROSTEPS; }
            if ((it = cJSON_GetObjectItem(fields, "tpwmthrs")) && cJSON_IsNumber(it)) { values.tpwmthrs = (uint32_t)it->valueint; mask |= TMC_F_TPWMTHRS; }
            if ((it = cJSON_GetObjectItem(fields, "stealthchop")) && cJSON_IsBool(it)) { values.stealthchop = cJSON_IsTrue(it); mask |= TMC_F_STEALTHCHOP; }
            if ((it = cJSON_GetObjectItem(fields, "dir_invert")) && cJSON_IsBool(it)) { values.dir_invert = cJSON_IsTrue(it); mask |= TMC_F_DIR_INVERT; }

            if (mask == 0) {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", DEVICE_ERR_NO_FIELDS);
            } else {
                bool apply_now = true, persist = true;
                cJSON* jan = cJSON_GetObjectItem(root, "apply_now"); if (cJSON_IsBool(jan)) apply_now = cJSON_IsTrue(jan);
                cJSON* jp = cJSON_GetObjectItem(root, "persist"); if (cJSON_IsBool(jp)) persist = cJSON_IsTrue(jp);
                config_update_result_t r;
                esp_err_t err = motor_config_service_update_tmc((uint8_t)motor, mask, &values, apply_now, persist, &r);
                add_mutation(resp, &r, err);
            }
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_GET_LIMITS) == 0) {
        int motor = required_motor(root);
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        motion_limits_deg_t l;
        esp_err_t err = (motor >= 0 && motor < cfg.count)
            ? motor_config_service_get_limits_deg((uint8_t)motor, &l) : ESP_ERR_INVALID_ARG;
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err == ESP_OK) {
            cJSON_AddNumberToObject(resp, "motor", motor);
            cJSON_AddItemToObject(resp, "limits", limits_to_json(&l));
        } else cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_MOTOR);
    }
    else if (strcmp(cmd, DEVICE_CMD_SET_LIMITS) == 0) {
        int motor = required_motor(root);
        cJSON* f = cJSON_GetObjectItem(root, "fields");
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        if (motor < 0 || motor >= cfg.count || !cJSON_IsObject(f)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            motion_limits_deg_t v = {0};
            uint32_t mask = 0; cJSON* it;
            if ((it = cJSON_GetObjectItem(f, "max_speed_deg_s")) && cJSON_IsNumber(it)) { v.max_speed_deg_s = (float)it->valuedouble; mask |= LIMDEG_F_MAX_SPEED; }
            if ((it = cJSON_GetObjectItem(f, "min_speed_deg_s")) && cJSON_IsNumber(it)) { v.min_speed_deg_s = (float)it->valuedouble; mask |= LIMDEG_F_MIN_SPEED; }
            if (mask == 0) {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", DEVICE_ERR_NO_FIELDS);
            } else {
                config_update_result_t r;
                esp_err_t err = motor_config_service_update_limits_deg((uint8_t)motor, mask, &v, &r);
                add_mutation(resp, &r, err);
            }
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_GET_PROFILE) == 0) {
        int motor = required_motor(root);
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        motion_profile_t p;
        esp_err_t err = (motor >= 0 && motor < cfg.count)
            ? motor_config_service_get_profile((uint8_t)motor, &p) : ESP_ERR_INVALID_ARG;
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err == ESP_OK) {
            cJSON_AddNumberToObject(resp, "motor", motor);
            cJSON_AddItemToObject(resp, "profile", profile_to_json(&p));
        } else cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_MOTOR);
    }
    else if (strcmp(cmd, DEVICE_CMD_SET_PROFILE) == 0) {
        int motor = required_motor(root);
        cJSON* f = cJSON_GetObjectItem(root, "fields");
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        if (motor < 0 || motor >= cfg.count || !cJSON_IsObject(f)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            motion_profile_t v = {0};
            uint32_t mask = 0; cJSON* it;
            if ((it = cJSON_GetObjectItem(f, "max_speed_deg_s")) && cJSON_IsNumber(it)) { v.max_speed_deg_s = (float)it->valuedouble; mask |= PROF_F_MAX_SPEED; }
            if ((it = cJSON_GetObjectItem(f, "acceleration_deg_s2")) && cJSON_IsNumber(it)) { v.acceleration_deg_s2 = (float)it->valuedouble; mask |= PROF_F_ACCEL; }
            if ((it = cJSON_GetObjectItem(f, "deceleration_deg_s2")) && cJSON_IsNumber(it)) { v.deceleration_deg_s2 = (float)it->valuedouble; mask |= PROF_F_DECEL; }
            if (mask == 0) {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", DEVICE_ERR_NO_FIELDS);
            } else {
                bool apply_now = true, persist = true;
                cJSON* jan = cJSON_GetObjectItem(root, "apply_now"); if (cJSON_IsBool(jan)) apply_now = cJSON_IsTrue(jan);
                cJSON* jp = cJSON_GetObjectItem(root, "persist"); if (cJSON_IsBool(jp)) persist = cJSON_IsTrue(jp);
                config_update_result_t r;
                esp_err_t err = motor_config_service_update_profile((uint8_t)motor, mask, &v, apply_now, persist, &r);
                add_mutation(resp, &r, err);
            }
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_GET_PINS) == 0) {
        int motor = required_motor(root);
        motor_config_set_t cfg;
        esp_err_t cfg_err = motor_config_service_get(&cfg);
        motor_pins_t active;
        bool ok = (cfg_err == ESP_OK && motor >= 0 && motor < cfg.count);
        cJSON_AddBoolToObject(resp, "ok", ok);
        if (ok) {
            cJSON_AddNumberToObject(resp, "motor", motor);
            cJSON_AddItemToObject(resp, "desired", pins_to_json(&cfg.motor[motor].pins));
            if (motor_config_service_get_active_pins((uint8_t)motor, &active) == ESP_OK)
                cJSON_AddItemToObject(resp, "active", pins_to_json(&active));
            cJSON_AddBoolToObject(resp, "reboot_required", motor_config_service_reboot_required());
        } else cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_MOTOR);
    }
    else if (strcmp(cmd, DEVICE_CMD_SET_BACKEND) == 0) {
        int motor = required_motor(root);
        cJSON* jb = cJSON_GetObjectItem(root, "backend");
        const char* b = cJSON_IsString(jb) ? jb->valuestring : "";
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        motor_pins_t v = {0};
        bool valid = true;
        if (strcmp(b, "uart") == 0) v.backend = MOTION_BACKEND_UART;
        else if (strcmp(b, "stepdir") == 0) v.backend = MOTION_BACKEND_STEPDIR;
        else valid = false;
        if (motor < 0 || motor >= cfg.count || !valid) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            config_update_result_t r;
            esp_err_t err = motor_config_service_update_pins((uint8_t)motor, PIN_F_BACKEND, &v, &r);
            add_mutation(resp, &r, err);
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_SET_PINS) == 0) {
        int motor = required_motor(root);
        cJSON* f = cJSON_GetObjectItem(root, "fields");
        motor_config_set_t cfg; motor_config_service_get(&cfg);
        if (motor < 0 || motor >= cfg.count || !cJSON_IsObject(f)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", DEVICE_ERR_BAD_ARGS);
        } else {
            motor_pins_t v = {0};
            motor_mechanics_t mech = {0};
            uint32_t mask = 0, mech_mask = 0;
            cJSON* it;
            if ((it = cJSON_GetObjectItem(f, "uart_port")) && cJSON_IsNumber(it)) { v.uart_port = (int8_t)it->valueint; mask |= PIN_F_UART_PORT; }
            if ((it = cJSON_GetObjectItem(f, "tx_gpio")) && cJSON_IsNumber(it)) { v.tx_gpio = (int8_t)it->valueint; mask |= PIN_F_TX; }
            if ((it = cJSON_GetObjectItem(f, "rx_gpio")) && cJSON_IsNumber(it)) { v.rx_gpio = (int8_t)it->valueint; mask |= PIN_F_RX; }
            if ((it = cJSON_GetObjectItem(f, "en_gpio")) && cJSON_IsNumber(it)) { v.en_gpio = (int8_t)it->valueint; mask |= PIN_F_EN; }
            if ((it = cJSON_GetObjectItem(f, "step_gpio")) && cJSON_IsNumber(it)) { v.step_gpio = (int8_t)it->valueint; mask |= PIN_F_STEP; }
            if ((it = cJSON_GetObjectItem(f, "dir_gpio")) && cJSON_IsNumber(it)) { v.dir_gpio = (int8_t)it->valueint; mask |= PIN_F_DIR; }
            if ((it = cJSON_GetObjectItem(f, "baud_rate")) && cJSON_IsNumber(it)) { v.baud_rate = (uint32_t)it->valuedouble; mask |= PIN_F_BAUD; }
            if ((it = cJSON_GetObjectItem(f, "node_address")) && cJSON_IsNumber(it)) { v.node_address = (uint8_t)it->valueint; mask |= PIN_F_NODE_ADDR; }
            if ((it = cJSON_GetObjectItem(f, "r_sense_mohm")) && cJSON_IsNumber(it)) { v.r_sense_mohm = (uint16_t)it->valueint; mask |= PIN_F_R_SENSE; }
            if ((it = cJSON_GetObjectItem(f, "backend"))) {
                if (cJSON_IsNumber(it)) { v.backend = it->valueint ? MOTION_BACKEND_UART : MOTION_BACKEND_STEPDIR; mask |= PIN_F_BACKEND; }
                else if (cJSON_IsString(it)) {
                    if (strcmp(it->valuestring, "uart") == 0) { v.backend = MOTION_BACKEND_UART; mask |= PIN_F_BACKEND; }
                    else if (strcmp(it->valuestring, "stepdir") == 0) { v.backend = MOTION_BACKEND_STEPDIR; mask |= PIN_F_BACKEND; }
                }
            }
            if ((it = cJSON_GetObjectItem(f, "full_steps_per_rev")) && cJSON_IsNumber(it)) { mech.full_steps_per_rev = (uint16_t)it->valueint; mech_mask |= MECH_F_FULL_STEPS; }
            if ((it = cJSON_GetObjectItem(f, "gear_ratio")) && cJSON_IsNumber(it)) { mech.gear_ratio = (float)it->valuedouble; mech_mask |= MECH_F_GEAR_RATIO; }

            if (mask == 0 && mech_mask == 0) {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", DEVICE_ERR_NO_FIELDS);
            } else {
                config_update_result_t r; memset(&r, 0, sizeof(r));
                esp_err_t err = ESP_OK;
                if (mask != 0) err = motor_config_service_update_pins((uint8_t)motor, mask, &v, &r);
                if (err == ESP_OK && mech_mask != 0) err = motor_config_service_update_mechanics((uint8_t)motor, mech_mask, &mech, &r);
                cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
                if (err == ESP_OK) {
                    cJSON_AddNumberToObject(resp, "new_revision", r.new_revision);
                    cJSON_AddBoolToObject(resp, "reboot_required", motor_config_service_reboot_required());
                } else {
                    cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
                    cJSON_AddNumberToObject(resp, "rejected_fields", r.rejected_fields);
                }
            }
        }
    }
    else if (strcmp(cmd, DEVICE_CMD_COMMIT) == 0) {
        esp_err_t err = motor_config_service_commit();
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, DEVICE_CMD_RESET) == 0) {
        esp_err_t err = motor_config_service_reset_defaults();
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, DEVICE_CMD_REBOOT) == 0) {
        esp_err_t err = motor_config_service_request_reboot();
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, DEVICE_CMD_GET_INFO) == 0) {
        motor_config_set_t cfg;
        motor_config_service_get(&cfg);
        cJSON* info = cJSON_CreateObject();
        cJSON_AddStringToObject(info, "idf_version", esp_get_idf_version());
        cJSON_AddStringToObject(info, "target", CONFIG_IDF_TARGET);
        cJSON_AddNumberToObject(info, "schema_version", cfg.schema_version);
        cJSON_AddNumberToObject(info, "revision", cfg.revision);
        cJSON_AddNumberToObject(info, "motor_count", cfg.count);
        cJSON_AddNumberToObject(info, "uptime_ms", (double)(esp_timer_get_time() / 1000));
        cJSON_AddNumberToObject(info, "free_heap", esp_get_free_heap_size());
        cJSON_AddBoolToObject(resp, "ok", true);
        cJSON_AddItemToObject(resp, "info", info);
    }
    else {
        cJSON_AddBoolToObject(resp, "ok", false);
        cJSON_AddStringToObject(resp, "error", DEVICE_ERR_UNKNOWN_CMD);
    }

    send_json(req, resp);
    cJSON_Delete(root);
}

/* ---------- WebSocket handler ---------- */

static esp_err_t ws_on_connect(httpd_req_t* req)
{
    ESP_LOGI(TAG, "WebSocket client connected");
    return ESP_OK;
}

static esp_err_t ws_handler(httpd_req_t* req)
{
    httpd_ws_frame_t frame = {0};
    frame.type = HTTPD_WS_TYPE_TEXT;
    esp_err_t ret = httpd_ws_recv_frame(req, &frame, 0);
    if (ret != ESP_OK) return ret;
    if (frame.len == 0) return ESP_OK;
    if (frame.len > 2048) return ESP_ERR_INVALID_SIZE;

    char* buf = calloc(1, frame.len + 1);
    if (!buf) return ESP_ERR_NO_MEM;
    frame.payload = (uint8_t*)buf;

    ret = httpd_ws_recv_frame(req, &frame, frame.len);
    if (ret == ESP_OK) {
        buf[frame.len] = '\0';
        handle_message(req, buf);
    }
    free(buf);
    return ret;
}

esp_err_t config_ws_init(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.stack_size = 8192;
    config.max_uri_handlers = 8;

    httpd_handle_t server = NULL;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t index_uri = {
        .uri = "/", .method = HTTP_GET, .handler = index_handler, .user_ctx = NULL,
    };
    err = httpd_register_uri_handler(server, &index_uri);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register index handler: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t ws_uri = {
        .uri = "/ws", .method = HTTP_GET, .handler = ws_handler, .user_ctx = NULL,
        .is_websocket = true, .handle_ws_control_frames = false, .ws_post_handshake_cb = ws_on_connect,
    };
    err = httpd_register_uri_handler(server, &ws_uri);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register WS handler: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Config server ready: http://192.168.4.1/  ws://192.168.4.1/ws");
    return ESP_OK;
}