cmake_minimum_required(VERSION 3.16)
set(IDF_TARGET esp32s3 CACHE STRING "Target")
# ESP-IDF resolves component dependencies in a child CMake script before
# sdkconfig and ordinary cache variables are available there.
option(SMARTUSB_SMB_TEST "Link optional isolated SMB test adapter" OFF)
if(SMARTUSB_SMB_TEST)
    set(ENV{SMARTUSB_SMB_TEST_ENABLED} "1")
else()
    set(ENV{SMARTUSB_SMB_TEST_ENABLED} "0")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(smart_usb_manager)
