idf_component_register(SRCS "app_hid.c"
                             "src/esp_hid_gap.c"
    INCLUDE_DIRS "include" "src"
    REQUIRES esp_hid
    PRIV_REQUIRES bt nvs_flash log)
