idf_component_register(
        SRCS "wifi_input.c"
        INCLUDE_DIRS "include"
        REQUIRES jog_controller app_config esp_timer motor_config_service
)