# espressif/led_strip (RMT backend) comes from idf_component.yml.
idf_component_register(SRCS "src/power.cpp" "src/led_out.cpp" "src/audio_out.cpp"
                       INCLUDE_DIRS include
                       PRIV_INCLUDE_DIRS src
                       REQUIRES logic esp_driver_gpio esp_timer
                       PRIV_REQUIRES esp_adc esp_driver_i2s)
