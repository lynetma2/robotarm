idf_component_register(
        SRCS "config_ws.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_config_service motor_manager motor_config esp_http_server wifi_input
        EMBED_TXTFILES "index.html"
)