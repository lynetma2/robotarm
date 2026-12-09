idf_component_register(
        SRCS "motor_manager.c"
        INCLUDE_DIRS "include"
        REQUIRES tmc2209 app_config motor_config
)