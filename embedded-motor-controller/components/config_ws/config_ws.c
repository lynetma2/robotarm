//
// Created by 99sun on 09-12-2026.
//

#include "config_ws.h"
#include "esp_http_server.h"
#include "cJSON.h"
#include "esp_log.h"
#include "motor_config_service.h"
#include "motor_manager.h"
#include "motor_config_types.h"
#include <string.h>
#include <stdlib.h>

#include "app_config.h"
#include "wifi_input.h"
#include "jog_controller.h"

static const char* TAG = "config_ws";

extern const uint8_t index_html_start[] asm("_binary_index_html_start");

static esp_err_t index_handler(httpd_req_t* req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char*)index_html_start, HTTPD_RESP_USE_STRLEN);
}

static cJSON* mechanics_to_json(const motor_mechanics_t* m)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "full_steps_per_rev", m->full_steps_per_rev);
    cJSON_AddNumberToObject(o, "gear_ratio", m->gear_ratio);
    return o;
}

// ---------- JSON helpers ----------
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

static cJSON* limits_to_json(const motion_limits_t* l)
{
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "max_speed_usteps_s", l->max_speed_usteps_s);
    cJSON_AddNumberToObject(o, "accel_usteps_s2", l->accel_usteps_s2);
    cJSON_AddNumberToObject(o, "min_speed_usteps_s", l->min_speed_usteps_s);
    cJSON_AddNumberToObject(o, "decel_usteps_s2", l->decel_usteps_s2);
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
    for (uint8_t i = 0; i < cfg->count; i++)
    {
        cJSON* m = cJSON_CreateObject();
        cJSON_AddNumberToObject(m, "index", i);
        cJSON_AddItemToObject(m, "tmc", tmc_to_json(&cfg->motor[i].tmc));
        cJSON_AddItemToObject(m, "limits", limits_to_json(&cfg->motor[i].limits));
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
    if (str)
    {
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

// ---------- command dispatch ----------
static void handle_message(httpd_req_t* req, const char* msg)
{
    cJSON* root = cJSON_Parse(msg);
    if (!root)
    {
        send_error(req, 0, "invalid_json");
        return;
    }

    cJSON* jid = cJSON_GetObjectItem(root, "id");
    int id = cJSON_IsNumber(jid) ? jid->valueint : 0;
    cJSON* jcmd = cJSON_GetObjectItem(root, "cmd");
    const char* cmd = cJSON_IsString(jcmd) ? jcmd->valuestring : NULL;
    if (!cmd)
    {
        send_error(req, id, "missing_cmd");
        cJSON_Delete(root);
        return;
    }

    cJSON* resp = cJSON_CreateObject();
    cJSON_AddNumberToObject(resp, "id", id);

    if (strcmp(cmd, "get_config") == 0)
    {
        motor_config_set_t cfg;
        esp_err_t err = motor_config_service_get(&cfg);
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err == ESP_OK) cJSON_AddItemToObject(resp, "config", config_to_json(&cfg));
        else cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
        cJSON_AddBoolToObject(resp, "reboot_required", motor_config_service_reboot_required());
    }
    else if (strcmp(cmd, "get_state") == 0)
    {
        cJSON* jm = cJSON_GetObjectItem(root, "motor");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : -1;
        motor_manager_report_t report;
        esp_err_t err = motor_manager_read_state((motor_manager_id_t)motor, &report);
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err == ESP_OK) cJSON_AddItemToObject(resp, "state", state_to_json(&report));
        else cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, "update_tmc") == 0)
    {
        cJSON* jm = cJSON_GetObjectItem(root, "motor");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : -1;
        cJSON* fields = cJSON_GetObjectItem(root, "fields");
        if (motor < 0 || !cJSON_IsObject(fields))
        {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", "bad_args");
        }
        else
        {
            tmc_settings_t values = {0};
            uint32_t mask = 0;
            cJSON* it;
            if ((it = cJSON_GetObjectItem(fields, "run_current_ma")) && cJSON_IsNumber(it))
            {
                values.run_current_ma = (uint16_t)it->valueint;
                mask |= TMC_F_RUN_CURRENT;
            }
            if ((it = cJSON_GetObjectItem(fields, "hold_current_ma")) && cJSON_IsNumber(it))
            {
                values.hold_current_ma = (uint16_t)it->valueint;
                mask |= TMC_F_HOLD_CURRENT;
            }
            if ((it = cJSON_GetObjectItem(fields, "hold_delay")) && cJSON_IsNumber(it))
            {
                values.hold_delay = (uint8_t)it->valueint;
                mask |= TMC_F_HOLD_DELAY;
            }
            if ((it = cJSON_GetObjectItem(fields, "microsteps")) && cJSON_IsNumber(it))
            {
                values.microsteps = (uint16_t)it->valueint;
                mask |= TMC_F_MICROSTEPS;
            }
            if ((it = cJSON_GetObjectItem(fields, "tpwmthrs")) && cJSON_IsNumber(it))
            {
                values.tpwmthrs = (uint32_t)it->valueint;
                mask |= TMC_F_TPWMTHRS;
            }
            if ((it = cJSON_GetObjectItem(fields, "stealthchop")) && cJSON_IsBool(it))
            {
                values.stealthchop = cJSON_IsTrue(it);
                mask |= TMC_F_STEALTHCHOP;
            }
            if ((it = cJSON_GetObjectItem(fields, "dir_invert")) && cJSON_IsBool(it))
            {
                values.dir_invert = cJSON_IsTrue(it);
                mask |= TMC_F_DIR_INVERT;
            }

            if (mask == 0)
            {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", "no_fields");
            }
            else
            {
                bool apply_now = true, persist = true;
                cJSON* jan = cJSON_GetObjectItem(root, "apply_now");
                if (cJSON_IsBool(jan)) apply_now = cJSON_IsTrue(jan);
                cJSON* jp = cJSON_GetObjectItem(root, "persist");
                if (cJSON_IsBool(jp)) persist = cJSON_IsTrue(jp);

                config_update_result_t result;
                esp_err_t err = motor_config_service_update_tmc(
                    (uint8_t)motor, mask, &values, apply_now, persist, &result);
                cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
                if (err == ESP_OK)
                {
                    cJSON_AddNumberToObject(resp, "new_revision", result.new_revision);
                }
                else
                {
                    cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
                    cJSON_AddNumberToObject(resp, "rejected_fields", result.rejected_fields);
                }
            }
        }
    }
    else if (strcmp(cmd, "commit") == 0)
    {
        esp_err_t err = motor_config_service_commit();
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, "reset") == 0)
    {
        esp_err_t err = motor_config_service_reset_defaults();
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, "jog") == 0)
    {
        cJSON* js = cJSON_GetObjectItem(root, "speed");
        int32_t sp = cJSON_IsNumber(js) ? (int32_t)js->valuedouble : 0;
        esp_err_t err = wifi_input_jog(sp);
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
    }
    else if (strcmp(cmd, "jog_stop") == 0)
    {
        wifi_input_stop();
        cJSON_AddBoolToObject(resp, "ok", true);
    }
    else if (strcmp(cmd, "jog_info") == 0)
    {
        cJSON_AddBoolToObject(resp, "ok", true);
        cJSON_AddNumberToObject(resp, "max_speed", wifi_input_max_speed());
        cJSON_AddNumberToObject(resp, "task_rate_hz", JOG_TASK_RATE_HZ);
    }
    else if (strcmp(cmd, "set_profile") == 0)
    {
        cJSON* jp = cJSON_GetObjectItem(root, "profile");
        const char* p = cJSON_IsString(jp) ? jp->valuestring : "";
        input_profile_cmd_t pc = INPUT_PROFILE_NONE;
        if (strcmp(p, "m1") == 0) pc = INPUT_PROFILE_M1;
        else if (strcmp(p, "m2") == 0) pc = INPUT_PROFILE_M2;
        else if (strcmp(p, "both") == 0) pc = INPUT_PROFILE_BOTH;
        else if (strcmp(p, "cycle") == 0) pc = INPUT_PROFILE_CYCLE;
        if (pc == INPUT_PROFILE_NONE)
        {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", "bad_profile");
        }
        else
        {
            wifi_input_request_profile(pc);
            cJSON_AddBoolToObject(resp, "ok", true);
        }
    }
    else if (strcmp(cmd, "get_pins") == 0)
    {
        cJSON* jm = cJSON_GetObjectItem(root, "motor");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : 0;
        motor_config_set_t cfg;
        motor_config_service_get(&cfg);
        motor_pins_t active;
        bool ok = (motor >= 0 && motor < cfg.count);
        cJSON_AddBoolToObject(resp, "ok", ok);
        if (ok)
        {
            cJSON_AddNumberToObject(resp, "motor", motor);
            cJSON_AddItemToObject(resp, "desired", pins_to_json(&cfg.motor[motor].pins));
            if (motor_config_service_get_active_pins((uint8_t)motor, &active) == ESP_OK)
            {
                cJSON_AddItemToObject(resp, "active", pins_to_json(&active));
            }
            cJSON_AddBoolToObject(resp, "reboot_required", motor_config_service_reboot_required());
        }
        else
        {
            cJSON_AddStringToObject(resp, "error", "bad_motor");
        }
    }
    else if (strcmp(cmd, "set_backend") == 0)
    {
        cJSON* jm = cJSON_GetObjectItem(root, "motor");
        cJSON* jb = cJSON_GetObjectItem(root, "backend");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : -1;
        const char* b = cJSON_IsString(jb) ? jb->valuestring : "";
        motor_pins_t v = {0};
        bool valid = true;
        if (strcmp(b, "uart") == 0) v.backend = MOTION_BACKEND_UART;
        else if (strcmp(b, "stepdir") == 0) v.backend = MOTION_BACKEND_STEPDIR;
        else valid = false;

        if (motor < 0 || !valid)
        {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", "bad_args");
        }
        else
        {
            config_update_result_t r;
            esp_err_t err = motor_config_service_update_pins((uint8_t)motor, PIN_F_BACKEND, &v, &r);
            cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
            if (err == ESP_OK)
            {
                cJSON_AddNumberToObject(resp, "new_revision", r.new_revision);
                cJSON_AddBoolToObject(resp, "reboot_required", r.reboot_required);
            }
            else
            {
                cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
                cJSON_AddNumberToObject(resp, "rejected_fields", r.rejected_fields);
            }
        }
    }
    else if (strcmp(cmd, "set_pins") == 0)
    {
        cJSON* jm = cJSON_GetObjectItem(root, "motor");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : -1;
        cJSON* f = cJSON_GetObjectItem(root, "fields");
        if (motor < 0 || !cJSON_IsObject(f))
        {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", "bad_args");
        }
        else
        {
            motor_pins_t v = {0};
            motor_mechanics_t mech = {0};
            uint32_t mask = 0, mech_mask = 0;
            cJSON* it;

            if ((it = cJSON_GetObjectItem(f, "uart_port")) && cJSON_IsNumber(it))
            {
                v.uart_port = (int8_t)it->valueint;
                mask |= PIN_F_UART_PORT;
            }
            if ((it = cJSON_GetObjectItem(f, "tx_gpio")) && cJSON_IsNumber(it))
            {
                v.tx_gpio = (int8_t)it->valueint;
                mask |= PIN_F_TX;
            }
            if ((it = cJSON_GetObjectItem(f, "rx_gpio")) && cJSON_IsNumber(it))
            {
                v.rx_gpio = (int8_t)it->valueint;
                mask |= PIN_F_RX;
            }
            if ((it = cJSON_GetObjectItem(f, "en_gpio")) && cJSON_IsNumber(it))
            {
                v.en_gpio = (int8_t)it->valueint;
                mask |= PIN_F_EN;
            }
            if ((it = cJSON_GetObjectItem(f, "step_gpio")) && cJSON_IsNumber(it))
            {
                v.step_gpio = (int8_t)it->valueint;
                mask |= PIN_F_STEP;
            }
            if ((it = cJSON_GetObjectItem(f, "dir_gpio")) && cJSON_IsNumber(it))
            {
                v.dir_gpio = (int8_t)it->valueint;
                mask |= PIN_F_DIR;
            }
            if ((it = cJSON_GetObjectItem(f, "baud_rate")) && cJSON_IsNumber(it))
            {
                v.baud_rate = (uint32_t)it->valuedouble;
                mask |= PIN_F_BAUD;
            }
            if ((it = cJSON_GetObjectItem(f, "node_address")) && cJSON_IsNumber(it))
            {
                v.node_address = (uint8_t)it->valueint;
                mask |= PIN_F_NODE_ADDR;
            }
            if ((it = cJSON_GetObjectItem(f, "r_sense_mohm")) && cJSON_IsNumber(it))
            {
                v.r_sense_mohm = (uint16_t)it->valueint;
                mask |= PIN_F_R_SENSE;
            }
            if ((it = cJSON_GetObjectItem(f, "backend")))
            {
                if (cJSON_IsNumber(it))
                {
                    v.backend = it->valueint ? MOTION_BACKEND_UART : MOTION_BACKEND_STEPDIR;
                    mask |= PIN_F_BACKEND;
                }
                else if (cJSON_IsString(it))
                {
                    if (strcmp(it->valuestring, "uart") == 0)
                    {
                        v.backend = MOTION_BACKEND_UART;
                        mask |= PIN_F_BACKEND;
                    }
                    else if (strcmp(it->valuestring, "stepdir") == 0)
                    {
                        v.backend = MOTION_BACKEND_STEPDIR;
                        mask |= PIN_F_BACKEND;
                    }
                }
            }
            if ((it = cJSON_GetObjectItem(f, "full_steps_per_rev")) && cJSON_IsNumber(it))
            {
                mech.full_steps_per_rev = (uint16_t)it->valueint;
                mech_mask |= MECH_F_FULL_STEPS;
            }
            if ((it = cJSON_GetObjectItem(f, "gear_ratio")) && cJSON_IsNumber(it))
            {
                mech.gear_ratio = (float)it->valuedouble;
                mech_mask |= MECH_F_GEAR_RATIO;
            }

            if (mask == 0 && mech_mask == 0)
            {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", "no_fields");
            }
            else
            {
                config_update_result_t r;
                memset(&r, 0, sizeof(r));
                esp_err_t err = ESP_OK;

                if (mask != 0)
                {
                    err = motor_config_service_update_pins((uint8_t)motor, mask, &v, &r);
                }
                if (err == ESP_OK && mech_mask != 0)
                {
                    err = motor_config_service_update_mechanics((uint8_t)motor, mech_mask, &mech, &r);
                }

                cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
                if (err == ESP_OK)
                {
                    cJSON_AddNumberToObject(resp, "new_revision", r.new_revision);
                    cJSON_AddBoolToObject(resp, "reboot_required",
                                          motor_config_service_reboot_required());
                }
                else
                {
                    cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
                    cJSON_AddNumberToObject(resp, "rejected_fields", r.rejected_fields);
                }
            }
        }
    }
    else if (strcmp(cmd, "reboot") == 0)
    {
        esp_err_t err = motor_config_service_request_reboot();
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
        } else if (strcmp(cmd, "get_limits") == 0) {
        cJSON *jm = cJSON_GetObjectItem(root, "motor");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : 0;
        motion_limits_t l;
        esp_err_t err = motor_config_service_get_limits((uint8_t)motor, &l);
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err == ESP_OK) {
            cJSON_AddNumberToObject(resp, "motor", motor);
            cJSON_AddItemToObject(resp, "limits", limits_to_json(&l));
        } else {
            cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
        }

    } else if (strcmp(cmd, "set_limits") == 0) {
        cJSON *jm = cJSON_GetObjectItem(root, "motor");
        int motor = cJSON_IsNumber(jm) ? jm->valueint : -1;
        cJSON *f = cJSON_GetObjectItem(root, "fields");
        if (motor < 0 || !cJSON_IsObject(f)) {
            cJSON_AddBoolToObject(resp, "ok", false);
            cJSON_AddStringToObject(resp, "error", "bad_args");
        } else {
            motion_limits_t v = {0};
            uint32_t mask = 0;
            cJSON *it;
            if ((it = cJSON_GetObjectItem(f, "max_speed_usteps_s")) && cJSON_IsNumber(it)) {
                v.max_speed_usteps_s = (int32_t)it->valuedouble; mask |= LIM_F_MAX_SPEED;
            }
            if ((it = cJSON_GetObjectItem(f, "accel_usteps_s2")) && cJSON_IsNumber(it)) {
                v.accel_usteps_s2 = (int32_t)it->valuedouble; mask |= LIM_F_ACCEL;
            }
            if ((it = cJSON_GetObjectItem(f, "min_speed_usteps_s")) && cJSON_IsNumber(it)) {
                v.min_speed_usteps_s = (int32_t)it->valuedouble; mask |= LIM_F_MIN_SPEED;
            }
            if ((it = cJSON_GetObjectItem(f, "decel_usteps_s2")) && cJSON_IsNumber(it)) {
                v.decel_usteps_s2 = (int32_t)it->valuedouble; mask |= LIM_F_DECEL;
            }
            if (mask == 0) {
                cJSON_AddBoolToObject(resp, "ok", false);
                cJSON_AddStringToObject(resp, "error", "no_fields");
            } else {
                config_update_result_t r;
                esp_err_t err = motor_config_service_update_limits((uint8_t)motor, mask, &v, &r);
                cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
                if (err == ESP_OK) {
                    cJSON_AddNumberToObject(resp, "new_revision", r.new_revision);
                    cJSON_AddBoolToObject(resp, "reboot_required", r.reboot_required);
                } else {
                    cJSON_AddStringToObject(resp, "error", esp_err_to_name(err));
                    cJSON_AddNumberToObject(resp, "rejected_fields", r.rejected_fields);
                }
            }
        }

    } else if (strcmp(cmd, "get_motion") == 0) {
        jog_motion_t mo;
        jog_controller_get_motion(&mo);
        cJSON_AddBoolToObject(resp, "ok", true);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "current", mo.current_speed);
        cJSON_AddNumberToObject(o, "target", mo.target_speed);
        cJSON_AddNumberToObject(o, "profile", mo.profile);
        cJSON_AddItemToObject(resp, "motion", o);
    }
    else
    {
        cJSON_AddBoolToObject(resp, "ok", false);
        cJSON_AddStringToObject(resp, "error", "unknown_cmd");
    }

    send_json(req, resp);
    cJSON_Delete(root);
}

// ---------- WebSocket handler ----------
static esp_err_t ws_on_connect(httpd_req_t* req)
{
    ESP_LOGI(TAG, "WebSocket client connected");
    return ESP_OK;
}

static esp_err_t ws_handler(httpd_req_t* req)
{
    // v6.0.1+: called only for data frames, not the handshake.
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
    if (ret == ESP_OK)
    {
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
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to start HTTP server: %s", esp_err_to_name(err));
        return err;
    }

    // Serve the embedded web UI at GET /
    httpd_uri_t index_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = index_handler,
        .user_ctx = NULL,
    };
    err = httpd_register_uri_handler(server, &index_uri);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to register index handler: %s", esp_err_to_name(err));
        return err;
    }

    // WebSocket config endpoint at GET /ws
    httpd_uri_t ws_uri = {
        .uri = "/ws",
        .method = HTTP_GET,
        .handler = ws_handler,
        .user_ctx = NULL,
        .is_websocket = true,
        .handle_ws_control_frames = false,
        .ws_post_handshake_cb = ws_on_connect,
    };
    err = httpd_register_uri_handler(server, &ws_uri);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to register WS handler: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Config server ready: http://192.168.4.1/  ws://192.168.4.1/ws");
    return ESP_OK;
}
