idf_component_register(
        SRCS "jog_controller.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_manager motor_config_service rgb_led app_config motion_controller
)