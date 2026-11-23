idf_component_register(SRCS "src/app_settings.cpp"
                       INCLUDE_DIRS include
                       REQUIRES logic
                       PRIV_REQUIRES nvs_flash)
