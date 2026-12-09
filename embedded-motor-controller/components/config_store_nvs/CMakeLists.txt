idf_component_register(
        SRCS "config_store_nvs.c"
        INCLUDE_DIRS "include"
        REQUIRES config_store nvs_flash
)