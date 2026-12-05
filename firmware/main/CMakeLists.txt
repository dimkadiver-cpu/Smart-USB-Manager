idf_component_register(SRCS "main.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_sdmmc sdmmc fatfs esp_wifi esp_netif esp_event esp_http_server nvs_flash esp_timer esp_system heap freertos)
