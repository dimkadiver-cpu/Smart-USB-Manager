#pragma once
#include "sdkconfig.h"
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#include "ota_stage.hpp"
#include "ota_expected_nvs.hpp"
namespace smartusb {
struct OtaBootSnapshot {
    ExpectedState record_state=ExpectedState::INVALID;
    ExpectedImage expected;
    BootObservation observed;
    BootDisposition disposition=BootDisposition::ERROR;
};
OtaBootSnapshot ota_boot_snapshot();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
bool c3_first_migration_ready();
bool ota_trial_image_verified(const ExpectedImage &image);
bool ota_select_trial_restore(Maintenance &maintenance,const MaintenanceFacts &facts);
#endif
bool ota_select_bootstrap(Maintenance &maintenance,uint32_t token,const MaintenanceFacts &facts);
bool ota_select_update(Maintenance &maintenance,const OtaStage &stage,uint32_t token,const MaintenanceFacts &facts);
bool ota_confirm_running(Maintenance &maintenance,const MaintenanceFacts &facts,bool self_tests_ok,bool authenticated_reconnect,uint64_t deadline_ms);
bool ota_acknowledge(Maintenance &maintenance,const MaintenanceFacts &facts);
bool ota_reboot_allowed(const MaintenanceFacts &facts);
// Calls native rollback/reboot only for actual PENDING_VERIFY with a usable
// previous slot. Caller owns the finite deadline and serialized execution.
bool ota_rollback_pending(Maintenance &maintenance,const MaintenanceFacts &facts);
}
#endif
