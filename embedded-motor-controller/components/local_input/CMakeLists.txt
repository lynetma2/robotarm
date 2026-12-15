idf_component_register(
        SRCS "local_input.c"
        INCLUDE_DIRS "include"
        REQUIRES
        jog_controller   # For jog_input.h
        pot              # For pot.h
        app_buttons      # For app_buttons.h
        app_config       # For HW_* macros and JOG_* macros
        motor_config_service
)