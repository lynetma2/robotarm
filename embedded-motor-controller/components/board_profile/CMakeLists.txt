idf_component_register(
        SRCS "board_profile.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_config app_config
)