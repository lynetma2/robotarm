set(WWW_INDEX "${CMAKE_CURRENT_LIST_DIR}/www/index.html")

if(NOT EXISTS "${WWW_INDEX}")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/www")
    file(WRITE "${WWW_INDEX}"
            "<!doctype html><meta charset=utf-8><title>MotorBench</title>
<body style='font:14px system-ui;padding:32px;max-width:640px;margin:auto'>
<h1 style='font-size:18px'>Frontend not deployed</h1>
<pre style='background:#f1f4f9;padding:12px;border-radius:8px'>cd frontend
npm run build
Copy-Item dist/index.html ../components/config_ws/www/index.html -Force</pre>
</body>")
    message(WARNING "config_ws: www/index.html missing - placeholder written.")
endif()

idf_component_register(
        SRCS "config_ws.c"
        INCLUDE_DIRS "include"
        REQUIRES motor_config_service motor_manager motor_config jog_controller motion_controller device_protocol
        wifi_input esp_http_server
        EMBED_TXTFILES "www/index.html")