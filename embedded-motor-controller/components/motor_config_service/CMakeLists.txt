idf_component_register(
        SRCS "motor_config_service.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_config config_store motor_manager esp_timer
)