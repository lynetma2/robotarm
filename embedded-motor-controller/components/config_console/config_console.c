//
// Created by 99sun on 09-12-2026.
//

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_console.h"
#include "esp_log.h"
#include "motor_config_service.h"
#include "motor_manager.h"
#include "motor_config_types.h"

static const char *TAG = "cfg_console";


static const char *backend_name(motion_backend_t b)
{
    return b == MOTION_BACKEND_STEPDIR ? "STEP/DIR" : "UART";
}

static int cmd_backend(int argc, char **argv)
{
    if (argc < 4) { printf("usage: config backend <motor> <uart|stepdir>\n"); return 1; }
    uint8_t m = (uint8_t)strtol(argv[2], NULL, 10);
    motor_pins_t v = {0};
    if      (strcmp(argv[3], "uart") == 0)    v.backend = MOTION_BACKEND_UART;
    else if (strcmp(argv[3], "stepdir") == 0) v.backend = MOTION_BACKEND_STEPDIR;
    else { printf("backend must be uart or stepdir\n"); return 1; }

    config_update_result_t r;
    esp_err_t err = motor_config_service_update_pins(m, PIN_F_BACKEND, &v, &r);
    if (err == ESP_OK) printf("staged (rev %lu) — reboot to apply\n", (unsigned long)r.new_revision);
    else printf("FAILED: %s (rejected=0x%lx)\n", esp_err_to_name(err), (unsigned long)r.rejected_fields);
    return err == ESP_OK ? 0 : 1;
}

static int cmd_pin(int argc, char **argv)
{
    if (argc < 5) {
        printf("usage: config pin <motor> <field> <value>\n");
        printf("fields: tx rx en step dir uart_port baud node rsense\n");
        return 1;
    }
    uint8_t m = (uint8_t)strtol(argv[2], NULL, 10);
    const char *f = argv[3];
    long val = strtol(argv[4], NULL, 10);
    motor_pins_t v = {0};
    uint32_t mask = 0;

    if      (strcmp(f, "tx") == 0)        { v.tx_gpio = (int8_t)val;   mask = PIN_F_TX; }
    else if (strcmp(f, "rx") == 0)        { v.rx_gpio = (int8_t)val;   mask = PIN_F_RX; }
    else if (strcmp(f, "en") == 0)        { v.en_gpio = (int8_t)val;   mask = PIN_F_EN; }
    else if (strcmp(f, "step") == 0)      { v.step_gpio = (int8_t)val; mask = PIN_F_STEP; }
    else if (strcmp(f, "dir") == 0)       { v.dir_gpio = (int8_t)val;  mask = PIN_F_DIR; }
    else if (strcmp(f, "uart_port") == 0) { v.uart_port = (int8_t)val; mask = PIN_F_UART_PORT; }
    else if (strcmp(f, "baud") == 0)      { v.baud_rate = (uint32_t)val; mask = PIN_F_BAUD; }
    else if (strcmp(f, "node") == 0)      { v.node_address = (uint8_t)val; mask = PIN_F_NODE_ADDR; }
    else if (strcmp(f, "rsense") == 0)    { v.r_sense_mohm = (uint16_t)val; mask = PIN_F_R_SENSE; }
    else { printf("unknown field: %s\n", f); return 1; }

    config_update_result_t r;
    esp_err_t err = motor_config_service_update_pins(m, mask, &v, &r);
    if (err == ESP_OK) printf("staged (rev %lu) — reboot to apply\n", (unsigned long)r.new_revision);
    else printf("FAILED: %s (rejected=0x%lx)\n", esp_err_to_name(err), (unsigned long)r.rejected_fields);
    return err == ESP_OK ? 0 : 1;
}

static int cmd_reboot(int argc, char **argv)
{
    esp_err_t err = motor_config_service_request_reboot();
    printf("%s\n", err == ESP_OK ? "rebooting..." : esp_err_to_name(err));
    return err == ESP_OK ? 0 : 1;
}

static int cmd_pins(int argc, char **argv)
{
    if (argc < 3) { printf("usage: config pins <motor>\n"); return 1; }
    uint8_t m = (uint8_t)strtol(argv[2], NULL, 10);

    motor_config_set_t cfg;
    motor_config_service_get(&cfg);
    if (m >= cfg.count) { printf("bad motor\n"); return 1; }

    motor_pins_t active;
    bool have_active = (motor_config_service_get_active_pins(m, &active) == ESP_OK);
    const motor_pins_t *d = &cfg.motor[m].pins;

    printf("Motor %u pinout (desired / active):\n", m);
    printf("  backend   : %s / %s\n", backend_name(d->backend),
           have_active ? backend_name(active.backend) : "?");
    printf("  uart_port : %d / %d\n", d->uart_port, have_active ? active.uart_port : -1);
    printf("  tx / rx   : %d %d / %d %d\n", d->tx_gpio, d->rx_gpio,
           have_active ? active.tx_gpio : -1, have_active ? active.rx_gpio : -1);
    printf("  en        : %d / %d\n", d->en_gpio, have_active ? active.en_gpio : -1);
    printf("  step/dir  : %d %d / %d %d\n", d->step_gpio, d->dir_gpio,
           have_active ? active.step_gpio : -1, have_active ? active.dir_gpio : -1);
    printf("  baud      : %lu / %lu\n", (unsigned long)d->baud_rate,
           have_active ? (unsigned long)active.baud_rate : 0UL);
    printf("  node/Rs   : %u / %u mOhm\n", d->node_address, d->r_sense_mohm);
    printf("  reboot required: %s\n", motor_config_service_reboot_required() ? "YES" : "no");
    return 0;
}

// ---------- config get ----------
static int cmd_get(int argc, char **argv)
{
    motor_config_set_t cfg;
    motor_config_service_get(&cfg);
    printf("Config: schema v%lu, rev %lu, %u motor(s)\n",
           (unsigned long)cfg.schema_version, (unsigned long)cfg.revision, cfg.count);
    for (uint8_t i = 0; i < cfg.count; i++) {
        tmc_settings_t *t = &cfg.motor[i].tmc;
        printf("  Motor %u: run=%dmA hold=%dmA usteps=%d stealth=%s\n",
               i, t->run_current_ma, t->hold_current_ma, t->microsteps,
               t->stealthchop ? "ON" : "OFF");
    }
    return 0;
}

// ---------- config state <motor> ----------
static int cmd_state(int argc, char **argv)
{
    if (argc < 3) { printf("usage: config state <motor>\n"); return 1; }
    int motor = strtol(argv[2], NULL, 10);

    motor_manager_report_t report;
    if (motor_manager_read_state((motor_manager_id_t)motor, &report) != ESP_OK) {
        printf("failed to read motor %d\n", motor);
        return 1;
    }
    printf("Motor %d state:\n", motor);
    printf("  run_current: %d mA (%s)\n", report.effective.run_current_ma,
           (report.verified_fields & TMC_F_RUN_CURRENT) ? "DEVICE" : "SHADOW");
    printf("  stealthchop: %s (%s)\n", report.effective.stealthchop ? "ON" : "OFF",
           (report.verified_fields & TMC_F_STEALTHCHOP) ? "DEVICE" : "SHADOW");
    printf("  microsteps:  %d (%s)\n", report.effective.microsteps,
           (report.shadowed_fields & TMC_F_MICROSTEPS) ? "SHADOW" : "DEVICE");
    return 0;
}

// ---------- config set <motor> <field> <value> ----------
static int cmd_set(int argc, char **argv)
{
    if (argc < 5) {
        printf("usage: config set <motor> <field> <value>\n");
        printf("fields: run_current | hold_current | microsteps | stealthchop\n");
        return 1;
    }
    int motor = strtol(argv[2], NULL, 10);
    const char *field = argv[3];
    long value = strtol(argv[4], NULL, 10);

    uint32_t mask = 0;
    tmc_settings_t values = {0};
    if (strcmp(field, "run_current") == 0) {
        mask = TMC_F_RUN_CURRENT;  values.run_current_ma = (uint16_t)value;
    } else if (strcmp(field, "hold_current") == 0) {
        mask = TMC_F_HOLD_CURRENT; values.hold_current_ma = (uint16_t)value;
    } else if (strcmp(field, "microsteps") == 0) {
        mask = TMC_F_MICROSTEPS;   values.microsteps = (uint16_t)value;
    } else if (strcmp(field, "stealthchop") == 0) {
        mask = TMC_F_STEALTHCHOP;  values.stealthchop = (value != 0);
    } else {
        printf("unknown field: %s\n", field);
        return 1;
    }

    config_update_result_t result;
    esp_err_t err = motor_config_service_update_tmc(
        (uint8_t)motor, mask, &values, /*apply_now=*/true, /*persist=*/true, &result);

    if (err == ESP_OK) {
        printf("OK: motor %d %s updated (rev %lu)\n",
               motor, field, (unsigned long)result.new_revision);
    } else {
        printf("FAILED: %s (rejected_fields=0x%lx)\n",
               esp_err_to_name(err), (unsigned long)result.rejected_fields);
    }
    return 0;
}

// ---------- config commit ----------
static int cmd_commit(int argc, char **argv)
{
    esp_err_t err = motor_config_service_commit();
    printf("%s\n", err == ESP_OK ? "committed" : esp_err_to_name(err));
    return err == ESP_OK ? 0 : 1;
}

// ---------- config reset ----------
static int cmd_reset(int argc, char **argv)
{
    esp_err_t err = motor_config_service_reset_defaults();
    printf("%s\n", err == ESP_OK ? "reset to defaults" : esp_err_to_name(err));
    return err == ESP_OK ? 0 : 1;
}

// ---------- dispatcher ----------
static int cmd_config(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: config <get|state|set|commit|reset> ...\n");
        return 1;
    }
    if (strcmp(argv[1], "get") == 0)    return cmd_get(argc, argv);
    if (strcmp(argv[1], "state") == 0)  return cmd_state(argc, argv);
    if (strcmp(argv[1], "set") == 0)    return cmd_set(argc, argv);
    if (strcmp(argv[1], "commit") == 0) return cmd_commit(argc, argv);
    if (strcmp(argv[1], "reset") == 0)  return cmd_reset(argc, argv);
    if (strcmp(argv[1], "pins") == 0)   return cmd_pins(argc, argv);
    if (strcmp(argv[1], "backend") == 0) return cmd_backend(argc, argv);
    if (strcmp(argv[1], "pin") == 0)     return cmd_pin(argc, argv);
    if (strcmp(argv[1], "reboot") == 0)  return cmd_reboot(argc, argv);
    printf("unknown subcommand: %s\n", argv[1]);
    return 1;
}

static const esp_console_cmd_t s_config_cmd = {
    .command = "config",
    .help = "Motor config: get | state <m> | set <m> <field> <val> | commit | reset",
    .func = &cmd_config,
};

esp_err_t config_console_init(void)
{
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "motor> ";

    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();

    esp_console_repl_t *repl = NULL;
    esp_err_t err = esp_console_new_repl_uart(&uart_config, &repl_config, &repl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create REPL: %s", esp_err_to_name(err));
        return err;
    }

    esp_console_cmd_register(&s_config_cmd);

    err = esp_console_start_repl(repl);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Config console started. Type 'help' or 'config get'.");
    }
    return err;
}
