idf_component_register(
        SRCS "config_store_nvs.c"
        INCLUDE_DIRS "include"
        REQUIRES config_store motor_config nvs_flash
)