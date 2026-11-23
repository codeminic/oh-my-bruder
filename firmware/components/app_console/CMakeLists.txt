idf_component_register(SRCS "src/app_console.cpp" "src/cmd_power.cpp" "src/cmd_led.cpp"
                            "src/cmd_audio.cpp" "src/cmd_touch.cpp" "src/cmd_accel.cpp"
                            "src/cmd_hall.cpp" "src/console_io.cpp"
                       INCLUDE_DIRS include
                       PRIV_INCLUDE_DIRS src
                       REQUIRES logic freertos
                       PRIV_REQUIRES console hw sounds nvs_flash)
