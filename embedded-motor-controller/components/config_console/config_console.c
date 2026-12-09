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