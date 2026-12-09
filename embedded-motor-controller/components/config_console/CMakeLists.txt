idf_component_register(
        SRCS "config_console.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_config_service motor_manager motor_config console
)