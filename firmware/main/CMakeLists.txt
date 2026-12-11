set(smb_requires "")
if("$ENV{SMARTUSB_SMB_TEST_ENABLED}" STREQUAL "1")
    set(smb_requires libsmb2)
endif()
idf_component_register(SRCS "main.cpp" "ota_stage.cpp" "ota_boot.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_sdmmc sdmmc fatfs esp_wifi esp_netif esp_event esp_http_server nvs_flash esp_timer esp_system heap freertos esp_hw_support esp_driver_gpio esp_driver_ledc lwip json nvs_sec_provider efuse esp_https_server mbedtls app_update bootloader_support esp_partition esp_app_format ${smb_requires})
if("$ENV{SMARTUSB_SMB_TEST_ENABLED}" STREQUAL "1")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SMARTUSB_SMB_TEST=1)
endif()

idf_build_get_property(python PYTHON)
set(root "${CMAKE_CURRENT_LIST_DIR}/../..")
set(generator "${root}/firmware/tools/build_field_report.py")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/field_report_generated.h")
file(GLOB report_sources CONFIGURE_DEPENDS "${root}/report-manager/src/*.mjs"
     "${root}/report-manager/collab/*.js" "${root}/report-manager/collab/*.html"
     "${root}/report-manager/field/*.js")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${generator} ${report_sources} "${root}/docs/mockups/smart-usb-manager.html")
execute_process(COMMAND "${python}" "${generator}" "${generated}" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Failed to generate field report page")
endif()
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
