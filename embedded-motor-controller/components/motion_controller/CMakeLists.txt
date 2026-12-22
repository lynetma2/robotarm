idf_component_register(
        SRCS
        "src/motion_trajectory.c"
        "src/motion_controller.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_config_service motor_config motor_manager device_protocol app_config
)