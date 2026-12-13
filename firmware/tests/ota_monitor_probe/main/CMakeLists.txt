idf_component_register(SRCS "main.cpp" INCLUDE_DIRS "../../../main"
    REQUIRES esp_http_server esp_wifi esp_netif esp_event esp_timer esp_system esp_hw_support nvs_flash heap freertos esp_driver_gpio esp_driver_ledc lwip)
target_compile_definitions(${COMPONENT_LIB} PRIVATE CONFIG_SMART_USB_POC_LCD=1)
