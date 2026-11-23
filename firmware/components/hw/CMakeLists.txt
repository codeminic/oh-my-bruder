# espressif/led_strip (RMT backend) comes from idf_component.yml.
idf_component_register(SRCS "src/power.cpp" "src/led_out.cpp" "src/audio_out.cpp"
                            "src/touch_in.cpp" "src/accel_lis2dw12.cpp" "src/hall_in.cpp"
                            "src/sleep.cpp"
                       INCLUDE_DIRS include
                       PRIV_INCLUDE_DIRS src
                       REQUIRES logic esp_driver_gpio esp_timer
                       PRIV_REQUIRES esp_adc esp_driver_i2s esp_driver_i2c esp_driver_touch_sens)
