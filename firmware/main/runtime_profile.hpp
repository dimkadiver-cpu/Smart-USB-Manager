#pragma once
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
// Shared storage coordinator; transport-specific authentication remains separate.
#if defined(CONFIG_SMART_USB_OTA_INTEGRATED) || defined(CONFIG_SMART_USB_C3_INTEGRATED)
#define SMARTUSB_STORAGE_COORDINATOR 1
#endif
namespace smartusb {
inline constexpr const char *maintenance_namespace_for(bool c3){
    return c3?"c3_maintenance":"maintenance";
}
inline constexpr const char *maintenance_namespace(){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    return maintenance_namespace_for(true);
#else
    return maintenance_namespace_for(false);
#endif
}
}
