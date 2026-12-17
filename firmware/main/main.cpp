#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <atomic>
#include "device_policy.hpp"
#include "esp_random.h"
#include "sdkconfig.h"
#include "runtime_profile.hpp"
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_storage_guard_nvs.hpp"
#include "c3_close_outcome_nvs.hpp"
#include "c3_storage_boot_policy.hpp"
#include "c3_fat32_audit.hpp"
#include "c3_ota_trial_nvs.hpp"
#include "c3_ota_trial_compat.hpp"
#include "c3_pc_recovery_inspection.hpp"
#endif
#if defined(CONFIG_PARTITION_TABLE_CUSTOM) && !defined(CONFIG_SMART_USB_OTA_FOUNDATION)
#error "Custom OTA layout requires isolated foundation profile until release adapter is implemented"
#endif
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#if !defined(CONFIG_SMART_USB_OTA_FOUNDATION) || !defined(CONFIG_SECURE_SIGNED_ON_UPDATE) || !defined(CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME) || !defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) || defined(CONFIG_SECURE_BOOT) || defined(CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK) || defined(CONFIG_NVS_ENCRYPTION)
#error "Signed OTA probe must remain isolated with signature verification and rollback, without hardware security provisioning"
#endif
#endif
#include "ownership.hpp"
#include "field_archive.hpp"
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_local_archive_receipt_sha.hpp"
#endif
#include "field_led.hpp"
#include "field_lcd.hpp"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "esp_vfs_fat.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "nvs_flash.h"
#ifdef CONFIG_SMART_USB_C3_FOUNDATION
#include "c3_factory_setup.hpp"
#include "c3_admin_password.hpp"
#endif
#ifdef CONFIG_SMART_USB_OTA_FOUNDATION
#include "interlock_nvs.hpp"
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#include "ota_boot.hpp"
#endif
#ifdef CONFIG_SMART_USB_SECURE_STORE_PROBE
#include "secure_sta_store.hpp"
#endif
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

using smartusb::Owner;
using smartusb::Ownership;
static const char *TAG = "smart_usb_poc";
static const char *MOUNT = "/sd";
static const char *FIXTURE = "/sd/logger/POC.CSV";
static uint32_t field_revision=0;
static smartusb::FieldLed field_led;
static smartusb::FieldLcd field_lcd;
static smartusb::DeviceSettings device_settings;
static smartusb::DisplayPower display_power;
static bool device_config_valid=true;
static std::atomic<bool> device_tick_ready{false};
static std::atomic<bool> device_work_queued{false};
static std::atomic<bool> button_ready{false};
static const char *button_result="NONE";
static uint64_t setup_until_ms=0;
static bool device_starting=true;
static smartusb::PanelWork panel_work=smartusb::PanelWork::NONE;
static std::atomic<uint32_t> button_context{0};
static esp_netif_t *field_sta=nullptr;
static esp_netif_t *field_ap=nullptr;
static Ownership ownership; // app_main before server start, then single HTTP server task
static sdmmc_card_t usb_card{};
// Passive notification of successful SD sector writes to the MSC card only.
// Never access FAT or the display, ownership or NVS from the USB task.
static std::atomic<bool> usb_write_activity{false};
extern "C" esp_err_t __real_sdmmc_write_sectors(sdmmc_card_t*,const void*,size_t,size_t);
extern "C" esp_err_t __wrap_sdmmc_write_sectors(sdmmc_card_t *card,const void *src,size_t start,size_t count){
    const esp_err_t result=__real_sdmmc_write_sectors(card,src,start,count);
    if(result==ESP_OK&&count&&card==&usb_card)usb_write_activity.store(true,std::memory_order_relaxed);
    return result;
}
static void consume_usb_write_activity(uint64_t now){
    if(usb_write_activity.exchange(false,std::memory_order_relaxed)&&ownership.owner()==Owner::USB_HOST&&!ownership.busy()&&!ownership.failed())
        display_power.activity(now);
}
static sdmmc_card_t *fat_card = nullptr;
static tinyusb_msc_storage_handle_t storage = nullptr;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// Historical restricted OTA trial only. Ordinary operation does not qualify a card.
static bool c3_trial_marker=false;
static bool c3_trial_pc_only(){
    using namespace smartusb::c3;
    TrialRecord r;
    return TrialNvs::read(r)==TrialLoad::VALID&&pc_test_trial(r);
}
static const char *c3_storage_recovery_result="NONE";
static bool c3_close_outcome_warning=false;
static unsigned c3_fat_audit_reads=0,c3_fat_audit_ms=0;
// RAM-only display snapshot; disk receipt is the authority on the job.
struct C3CloseSnapshot {
    bool valid=false;
    smartusb::c3::ClosePhase phase=smartusb::c3::ClosePhase::PREPARING;
    std::string job,month;
};
static C3CloseSnapshot c3_close_snapshot;
static void c3_note_close(const std::string &job,const std::string &month,smartusb::c3::ClosePhase phase){
    c3_close_snapshot={true,phase,job,month};
}
static bool c3_recovery_archive_checkpoint(const std::string &job,const std::string &month,void *){
    using namespace smartusb::archive_test;
    namespace lr=smartusb::archive_test::local_receipt;
    if(!lr::canonical_job(job)||!valid_month(month))return false;
    const auto work=work_root(MOUNT,Mode::PC_WORKFLOW)+"/"+job;
    std::string payload;Corrections edits;
    const bool saved=small(work+"/payload",payload,MAX_PAYLOAD)&&load_corrections(work,edits)&&
        lr::persist_verified(MOUNT,job,month,payload,edits,lr::sha256_file);
    c3_close_outcome_warning=!saved;
    if(saved)c3_note_close(job,month,smartusb::c3::ClosePhase::ARCHIVED);
    return saved;
}
static bool c3_local_recovery_allowed(const smartusb::c3::PcRecoveryPlan &plan){
    using smartusb::c3::RecoveryWork;
    namespace lr=smartusb::archive_test::local_receipt;
    if(plan.work==RecoveryWork::NO_PENDING)return true;
    lr::Receipt receipt;
    const auto state=lr::load(MOUNT,plan.job,receipt);
    if(plan.work==RecoveryWork::READY)return state==lr::Load::ABSENT;
    if(plan.work==RecoveryWork::DONE)return state!=lr::Load::INVALID;
    if(plan.work==RecoveryWork::CLEANUP)return state==lr::Load::VALID&&
        lr::verify_outputs(MOUNT,receipt,lr::sha256_file);
    return false;
}
static void c3_record_usb_restored(){
    if(c3_close_snapshot.valid&&c3_close_snapshot.phase==smartusb::c3::ClosePhase::ARCHIVED)
        c3_close_snapshot.phase=smartusb::c3::ClosePhase::USB_RESTORED;
}
static void c3_clear_trial_marker(){c3_trial_marker=false;}
static bool c3_split_storage_pending(){
    using namespace smartusb::c3;
    return smartusb::InterlockNvs::read()==smartusb::BootInterlock::RELEASED&&
        StorageGuardNvs::read()==StorageGuard::CONSULTING&&
        smartusb::ota_boot_snapshot().disposition==smartusb::BootDisposition::READY;
}
#endif
#ifdef SMARTUSB_STORAGE_COORDINATOR
static bool runtime_storage_allowed=false;
static bool runtime_host_exposed=false;
static bool runtime_pc_ejected=false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// A completed ordinary handoff is not an assertion of Windows safe eject.
static bool runtime_consult_released=false;
// Fresh boot has not initialized the SD controller. Invalidate this
// evidence BEFORE every offline SD operation, restore only after teardown.
static bool c3_offline_controller_quiescent=true;
static bool c3_offline_ota_unavailable=false;
static bool c3_offline_work_pending=false;
#endif
#endif
static const char *owner_name() {
    switch (ownership.owner()) {
        case Owner::USB_HOST: return "USB_HOST";
        case Owner::FIRMWARE: return "FIRMWARE";
        default: return "NONE";
    }
}
static bool field_sta_connected(){
    wifi_ap_record_t ap{};
    esp_netif_ip_info_t info{};
    return field_sta&&esp_wifi_sta_get_ap_info(&ap)==ESP_OK&&esp_netif_get_ip_info(field_sta,&info)==ESP_OK&&info.ip.addr;
}
#include "field_network.inc"
static const char *field_ip(char (&out)[16]){
    esp_netif_ip_info_t info{};
    if(field_network_connected()&&esp_netif_get_ip_info(field_sta,&info)==ESP_OK&&info.ip.addr){
        snprintf(out,sizeof(out),IPSTR,IP2STR(&info.ip));return "STA";
    }
    if(field_ap&&esp_netif_is_netif_up(field_ap)&&esp_netif_get_ip_info(field_ap,&info)==ESP_OK&&info.ip.addr){
        snprintf(out,sizeof(out),IPSTR,IP2STR(&info.ip));return "AP";
    }
    strcpy(out,"OFFLINE");return "OFF";
}
static void refresh_field_led() {
    char ip[16];const char *network=field_ip(ip);
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time()/1000);
    const bool setup=setup_until_ms>now&&!ownership.failed()&&!ownership.busy()&&field_ap&&esp_netif_is_netif_up(field_ap);
    if(setup){
        esp_netif_ip_info_t ap_info{};
        if(esp_netif_get_ip_info(field_ap,&ap_info)==ESP_OK&&ap_info.ip.addr){
            snprintf(ip,sizeof(ip),IPSTR,IP2STR(&ap_info.ip));network="AP";
        }
    }
    auto mode=smartusb::panel_mode({ownership.owner(),ownership.failed(),ownership.busy(),device_starting,setup,panel_work});
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(!runtime_storage_allowed&&!device_starting&&!ownership.failed())
        mode=smartusb::PanelMode::RECOVERY;
#endif
    const auto style=smartusb::panel_style(mode);
    static auto last_mode=smartusb::PanelMode::ERROR;
    static char last_ip[16]{};
    if(last_mode!=mode||strcmp(last_ip,ip)){
        last_mode=mode;snprintf(last_ip,sizeof(last_ip),"%s",ip);
        display_power.activity(now);
    }
    // Owner is verified by the coordinator, not inferred from a browser.
    const char *sd=ownership.failed()?"SD ERR":ownership.owner()==Owner::USB_HOST?"SD HOST":ownership.owner()==Owner::FIRMWARE?"SD FAT":"SD ?";
    field_lcd.rotate(device_settings.rotated);
    field_lcd.show(mode,ip,sd,network);
    consume_usb_write_activity(now);
    const bool force=setup||ownership.failed();
    if(field_lcd.pwm_ready())field_lcd.brightness(force?device_settings.lcd_normal:display_power.brightness(device_settings,now));
    field_led.configure(display_power.led_active(device_settings,now,force),device_settings.led_brightness);
    field_led.color(style.r,style.g,style.b);
}
static bool ok(esp_err_t result, const char *step) {
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "%s: %s", step, esp_err_to_name(result));
        return false;
    }
    ESP_LOGI(TAG, "%s: OK", step);
    return true;
}
static sdmmc_slot_config_t slot_config() {
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = GPIO_NUM_12; slot.cmd = GPIO_NUM_16;
    slot.d0 = GPIO_NUM_14; slot.d1 = GPIO_NUM_17;
    slot.d2 = GPIO_NUM_21; slot.d3 = GPIO_NUM_18;
    slot.width = 4;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    return slot;
}
static void usb_event(tinyusb_event_t *event, void *) {
    // Diagnostic only: a late attach/detach must never grant local FAT ownership.
    ESP_LOGI(TAG, "USB event=%d", static_cast<int>(event->id));
}
static void msc_event(tinyusb_msc_storage_handle_t, tinyusb_msc_event_t *event, void *) {
    ESP_LOGI(TAG, "MSC event=%d mount=%d", static_cast<int>(event->id), static_cast<int>(event->mount_point));
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// Boot-only raw SD reader. No MSC, FAT mount, write or HTTP token can
// satisfy this audit. Bounded by read count, RAM and elapsed time.
struct C3AuditReader {
    sdmmc_card_t *card;
    int64_t deadline;
    unsigned reads=0;
};
static bool c3_audit_read(void *context,uint32_t sector,uint8_t *out){
    auto &r=*static_cast<C3AuditReader *>(context);
    if(esp_timer_get_time()>=r.deadline)return false;
    if((++r.reads&127u)==0)vTaskDelay(1);
    return sdmmc_read_sectors(r.card,out,sector,1)==ESP_OK;
}

static const char *c3_audit_reason(smartusb::c3::fat32::Result result){
    using R=smartusb::c3::fat32::Result;
    switch(result){
        case R::VERIFIED:return "FAT32_VERIFIED";
        case R::UNSUPPORTED:return "FAT32_AUDIT_UNSUPPORTED";
        case R::INCONSISTENT:return "FAT32_AUDIT_INCONSISTENT";
        case R::RESOURCE_LIMIT:return "FAT32_AUDIT_RESOURCE_LIMIT";
        default:return "FAT32_AUDIT_IO_OR_TIMEOUT";
    }
}
static smartusb::c3::fat32::ProbeResult c3_probe_card(sdmmc_card_t &card){
    using namespace smartusb::c3::fat32;
    if(card.csd.sector_size!=512)return {Result::UNSUPPORTED,false,false};
    const auto started=esp_timer_get_time();
    C3AuditReader reader{&card,started+20000000,0};
    const auto result=inspect_clean({uint64_t(card.csd.capacity),c3_audit_read,&reader},c3_trial_pc_only());
    c3_fat_audit_reads=reader.reads;c3_fat_audit_ms=unsigned((esp_timer_get_time()-started)/1000);
    return result;
}
// No MSC or mount while this reader owns the controller. No hot swap supported.
static bool c3_inspect_offline(bool full,smartusb::c3::fat32::ProbeResult &probe){
    using namespace smartusb::c3::fat32;
    c3_offline_controller_quiescent=false;
    c3_offline_ota_unavailable=false;
    c3_offline_work_pending=false;
    probe={}; // never reuse a previous inspection's evidence
    if(storage||fat_card||ownership.owner()!=Owner::NONE||ownership.busy()||ownership.failed())return false;
    sdmmc_host_t host=SDMMC_HOST_DEFAULT();auto slot=slot_config();sdmmc_card_t card{};
    if(sdmmc_host_init()!=ESP_OK){c3_storage_recovery_result="FAT32_AUDIT_HOST_INIT_FAILED";return false;}
    const bool ready=sdmmc_host_init_slot(host.slot,&slot)==ESP_OK&&sdmmc_card_init(&host,&card)==ESP_OK;
    if(ready){
        // No recovery mount or writes on an unmarked card in PC-only trial.
        if(c3_trial_pc_only()){
            probe=c3_probe_card(card);
            if(probe.result!=Result::VERIFIED||!probe.pc_marker){
                const bool deinit=sdmmc_host_deinit()==ESP_OK;
                if(!deinit)ownership.fault();
                c3_offline_controller_quiescent=deinit;
                c3_offline_work_pending=probe.work_pending;
                c3_storage_recovery_result=!deinit?"FAT32_AUDIT_DEINIT_FAILED":
                    probe.result!=Result::VERIFIED?c3_audit_reason(probe.result):"OTA_PC_TRIAL_MARKER_REQUIRED";
                return false;
            }
        }
        if(full&&card.csd.sector_size==512){
            const auto started=esp_timer_get_time();
            // Exact windowed recovery may read both FATs on large cards.
            // Bounded time, not a capacity limit. No partial proof authorizes writes.
            C3AuditReader reader{&card,started+120000000,0};
            const auto result=verify({uint64_t(card.csd.capacity),c3_audit_read,&reader});
            probe={result,false,false};
            c3_fat_audit_reads=reader.reads;c3_fat_audit_ms=unsigned((esp_timer_get_time()-started)/1000);
        }else probe=c3_probe_card(card);
    }
    if(sdmmc_host_deinit()!=ESP_OK){c3_storage_recovery_result="FAT32_AUDIT_DEINIT_FAILED";ownership.fault();return false;}
    c3_offline_controller_quiescent=true;
    c3_offline_work_pending=probe.work_pending;
    if(!ready){c3_storage_recovery_result="FAT32_AUDIT_CARD_INIT_FAILED";return false;}
    c3_storage_recovery_result=c3_audit_reason(probe.result);
    return probe.result==Result::VERIFIED;
}
// A verified pending transaction discovered under CLEAN must be persisted
// before allowing firmware-only operations or any future storage recovery.
static bool c3_retain_offline_work_guard(){
    using namespace smartusb::c3;
    c3_offline_work_pending=true;
    const auto guard=StorageGuardNvs::read();
    if(guard==StorageGuard::CONSULTING||
       (guard==StorageGuard::CLEAN&&StorageGuardNvs::begin()))return true;
    ownership.fault();c3_storage_recovery_result="RECOVERY_GUARD_UNCERTAIN";
    refresh_field_led();return false;
}
#endif
static bool start_usb() {
#if defined(CONFIG_SMART_USB_OTA_FOUNDATION) && !defined(SMARTUSB_STORAGE_COORDINATOR)
    // Isolated profile has no release path. Never expose MSC.
    return false;
#endif
#ifdef SMARTUSB_STORAGE_COORDINATOR
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    using namespace smartusb::c3;
    const auto guard=StorageGuardNvs::read();
    if(guard!=StorageGuard::CLEAN&&guard!=StorageGuard::CONSULTING)return false;
#endif
    if(!runtime_storage_allowed||smartusb::InterlockNvs::read()!=smartusb::BootInterlock::RELEASED)return false;
#ifndef CONFIG_SMART_USB_C3_INTEGRATED
    runtime_host_exposed=true;
#endif
    runtime_pc_ejected=false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    runtime_consult_released=false;
#endif
#endif
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    auto slot = slot_config();
    if (!ok(sdmmc_host_init(), "SD host init")) return false;
    if (!ok(sdmmc_host_init_slot(host.slot, &slot), "SD slot init")) return false;
    if (!ok(sdmmc_card_init(&host, &usb_card), "SD card init")) return false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Inspect the actual initialized card before exposure. Never clear a
    // consultation guard or expose a volume with pending/ambiguous work.
    const auto probe=c3_probe_card(usb_card);
    if(probe.result!=fat32::Result::VERIFIED||probe.work_pending||
       (c3_trial_pc_only()&&!probe.pc_marker)||
       smartusb::InterlockNvs::read()!=smartusb::BootInterlock::RELEASED||
       smartusb::ota_boot_snapshot().disposition!=smartusb::BootDisposition::READY||
       (guard==StorageGuard::CONSULTING&&!StorageGuardNvs::finish())){
        c3_storage_recovery_result=probe.work_pending?"LOCAL_WORK_PENDING":
            probe.result==fat32::Result::VERIFIED&&c3_trial_pc_only()&&!probe.pc_marker?
            "OTA_PC_TRIAL_MARKER_REQUIRED":c3_audit_reason(probe.result);
        if(sdmmc_host_deinit()!=ESP_OK)ownership.fault();
        return false;
    }
    c3_trial_marker=probe.pc_marker;
    runtime_host_exposed=true;
#endif
    tinyusb_msc_driver_config_t msc{};
    msc.user_flags.auto_mount_off = 1;
    msc.callback = msc_event;
    if (!ok(tinyusb_msc_install_driver(&msc), "MSC install (auto mount off)")) return false;
    tinyusb_msc_storage_config_t cfg{};
    cfg.medium.card = &usb_card;
    cfg.fat_fs.do_not_format = true;
    cfg.fat_fs.config.format_if_mount_failed = false;
    cfg.mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB;
    if (!ok(tinyusb_msc_new_storage_sdmmc(&cfg, &storage), "MSC SD storage")) return false;
    tinyusb_msc_mount_point_t observed{};
    if (!ok(tinyusb_msc_get_storage_mount_point(storage, &observed), "MSC initial owner") ||
        observed != TINYUSB_MSC_STORAGE_MOUNT_USB) return false;
    const tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG(usb_event);
    return ok(tinyusb_driver_install(&usb), "USB device install");
}
#ifdef SMARTUSB_STORAGE_COORDINATOR
static bool runtime_start_released_storage(){
    if(smartusb::InterlockNvs::read()!=smartusb::BootInterlock::RELEASED||
       smartusb::ota_boot_snapshot().disposition!=smartusb::BootDisposition::READY||
       ownership.owner()!=Owner::NONE||ownership.busy()||ownership.failed())return false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Defense in depth: no MSC startup with an unconsumed handback.
    if(!smartusb::c3::TrialNvs::consume_handback())return false;
    c3_clear_trial_marker();
    c3_offline_ota_unavailable=false;
    c3_offline_controller_quiescent=false;
    c3_offline_work_pending=false;
#endif
    runtime_storage_allowed=true;device_starting=true;panel_work=smartusb::PanelWork::NONE;
    const auto token=ownership.begin(Owner::USB_HOST);
    const bool success=token&&start_usb();
    const bool complete=token&&ownership.complete(token,success?Owner::USB_HOST:Owner::NONE,success);
    device_starting=false;
    if(!complete){
        runtime_storage_allowed=false;ownership.fault();
#ifndef CONFIG_SMART_USB_C3_INTEGRATED
        if(!smartusb::InterlockNvs::enter_hold_from_released())
            ESP_LOGE(TAG,"Storage release failed; durable state uncertain, physical recovery required");
#endif
    }
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(complete)c3_record_usb_restored();
#endif
    refresh_field_led();return complete;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// Single recovery coordinator: explicit admin offline inspection, or
// internal boot-only read-only FAT32 audit. Mount alone is never evidence.
static const char *c3_reconcile_inspected_storage(bool resume_acquisition,bool automatic=false){
    using namespace smartusb::c3;
    using namespace smartusb::archive_test;
    using D=smartusb::BootDisposition;
    const auto interlock=smartusb::InterlockNvs::read();
    if(runtime_storage_allowed||runtime_host_exposed||storage||fat_card||
       ownership.owner()!=Owner::NONE||ownership.busy()||ownership.failed()||
       StorageGuardNvs::read()!=StorageGuard::CONSULTING||
       smartusb::ota_boot_snapshot().disposition!=D::READY||
       (resume_acquisition?!c3_split_storage_pending():interlock!=smartusb::BootInterlock::HOLD))
        return c3_storage_recovery_result="RECOVERY_PRECONDITION_FAILED";
    panel_work=smartusb::PanelWork::RECOVERY;refresh_field_led();
    fat32::ProbeResult audit;
    if(!c3_inspect_offline(true,audit))return c3_storage_recovery_result;
    sdmmc_host_t host=SDMMC_HOST_DEFAULT();
    auto slot=slot_config();
    esp_vfs_fat_sdmmc_mount_config_t mount{};
    mount.format_if_mount_failed=false;mount.max_files=4;
    sdmmc_card_t *card=nullptr;
    // The full audit has deinitialized the host, but mounting reopens it.
    // Do not carry that earlier quiescence proof across an uncertain mount.
    c3_offline_controller_quiescent=false;
    if(esp_vfs_fat_sdmmc_mount(MOUNT,&host,&slot,&mount,&card)!=ESP_OK||!card){
        if(card)fat_card=card;
        ownership.fault();refresh_field_led();
        return c3_storage_recovery_result="RECOVERY_MOUNT_FAILED";
    }
    const auto plan=inspect_pc_recovery(MOUNT);
    // Local plan/receipt evidence, not a test marker, authorizes ordinary recovery.
    bool allowed=c3_local_recovery_allowed(plan)&&
        (!c3_trial_pc_only()||test_marker(MOUNT,Mode::PC_WORKFLOW));
    // A legacy cleanup marker without a local receipt is not sufficient.
    // Leave staging and outputs untouched rather than trusting a stale NVS job.
    if(allowed&&plan.work==RecoveryWork::CLEANUP){
        local_receipt::Receipt receipt;
        allowed=local_receipt::load(MOUNT,plan.job,receipt)==local_receipt::Load::VALID;
        if(allowed)c3_note_close(receipt.job,receipt.month,ClosePhase::ARCHIVED);
    }
    const char *recovered=allowed?(plan.work==RecoveryWork::NO_PENDING?"NO_PENDING_WORK":
        recover_pc_work(MOUNT,c3_recovery_archive_checkpoint,nullptr)):"LOCAL_WORK_OR_RECEIPT_UNVERIFIED";
    const bool safe=(!strcmp(recovered,"RECOVERED")||!strcmp(recovered,"NO_PENDING_WORK"))&&pc_work_reconciled(MOUNT);
    if(!safe)c3_close_outcome_warning=true;
    if(esp_vfs_fat_sdcard_unmount(MOUNT,card)!=ESP_OK){
        fat_card=card;ownership.fault();refresh_field_led();
        return c3_storage_recovery_result="RECOVERY_UNMOUNT_FAILED";
    }
    c3_offline_controller_quiescent=true;
    c3_offline_work_pending=!safe;
    if(!safe)return c3_storage_recovery_result=recovered;
    // Recheck the independent OTA interlock before committing CLEAN.
    if(smartusb::InterlockNvs::read()!=interlock||
       smartusb::ota_boot_snapshot().disposition!=D::READY||
       (!resume_acquisition&&!StorageGuardNvs::finish())){
        ownership.fault();refresh_field_led();
        return c3_storage_recovery_result="RECOVERY_GUARD_UNCERTAIN";
    }
    field_revision=esp_random();
    if(!resume_acquisition)return c3_storage_recovery_result="RECOVERED_HOLD_RETAINED";
    const bool started=runtime_start_released_storage();
    return c3_storage_recovery_result=started?(automatic?"AUTO_RECOVERED_USB_RESTORED":"RECOVERED_USB_RESTORED"):"RECOVERED_USB_BLOCKED";
}
static void c3_auto_recover_interrupted(){
    if(!c3_split_storage_pending()||runtime_storage_allowed||runtime_host_exposed||
       storage||fat_card||ownership.owner()!=Owner::NONE||ownership.busy()||ownership.failed())return;
    c3_storage_recovery_result="FAT32_AUDIT_IN_PROGRESS";
    device_starting=false;panel_work=smartusb::PanelWork::RECOVERY;refresh_field_led();
    c3_reconcile_inspected_storage(true,true);
}
#endif
static bool runtime_unmount_for_hold(){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_clear_trial_marker();
    runtime_consult_released=false;
#endif
    runtime_storage_allowed=false;
    if(!runtime_pc_ejected||storage||!fat_card||smartusb::InterlockNvs::read()!=smartusb::BootInterlock::HOLD){
        ownership.fault();return false;
    }
    ++button_context;
    const auto token=ownership.begin_quiesce();
    const bool unmounted=token&&ok(esp_vfs_fat_sdcard_unmount(MOUNT,fat_card),"Maintenance FAT unmount");
    if(unmounted)fat_card=nullptr;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const bool clean=unmounted&&smartusb::c3::StorageGuardNvs::finish();
#else
    const bool clean=unmounted;
#endif
    const bool complete=token&&ownership.complete_quiesce(token,clean);
    if(!complete)ownership.fault();
    field_revision=esp_random();refresh_field_led();return complete;
}
#endif
[[maybe_unused]] static bool stop_usb_and_mount_fat() {
    // Require explicit host-idle/release acknowledgement before calling this.
    // It is not proof of host cache persistence. Stop USB before deleting its storage.
    // The pinned delete API refuses outstanding deferred writes.
    if (!ok(tinyusb_driver_uninstall(), "USB task/PHY stop")) return false;
    if (!ok(tinyusb_msc_delete_storage(storage), "MSC storage delete / deferred write check")) return false;
    storage = nullptr;
    if (!ok(tinyusb_msc_uninstall_driver(), "MSC uninstall")) return false;
    if (!ok(sdmmc_host_deinit(), "SD host deinit")) return false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_close_snapshot={};c3_close_outcome_warning=false;
#endif
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    auto slot = slot_config();
    esp_vfs_fat_sdmmc_mount_config_t mount{};
    mount.format_if_mount_failed = false;
    mount.max_files = 4; // serialized operations; archive staging and nested scans need bounded handles
    return ok(esp_vfs_fat_sdmmc_mount(MOUNT, &host, &slot, &mount, &fat_card), "exclusive FAT mount") && fat_card;
}
[[maybe_unused]] static bool return_to_usb() {
    if (!fat_card || !ok(esp_vfs_fat_sdcard_unmount(MOUNT, fat_card), "FAT unmount")) return false;
    fat_card = nullptr;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Keep CONSULTING until the raw inspection of the newly initialized
    // card confirms no work remains. No CID or legacy NVS registration.
    c3_clear_trial_marker();
#endif
    return start_usb();
}
static esp_err_t reply(httpd_req_t *req, const char *status, const char *body) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, body);
}
[[maybe_unused]] static bool header_is(httpd_req_t *req, const char *name, const char *value) {
    char actual[32]{};
    return httpd_req_get_hdr_value_str(req, name, actual, sizeof(actual)) == ESP_OK &&
        strcmp(actual, value) == 0;
}
static esp_err_t status_handler(httpd_req_t *req) {
#ifdef CONFIG_SMART_USB_POC_ARCHIVE_TEST
    constexpr const char *archive_test="true";
#else
    constexpr const char *archive_test="false";
#endif
#ifdef SMARTUSB_SMB_TEST
    constexpr const char *smb_test="true";
#else
    constexpr const char *smb_test="false";
#endif
#ifdef CONFIG_SMART_USB_POC_LCD
    constexpr const char *lcd_test="true";
#else
    constexpr const char *lcd_test="false";
#endif
    refresh_field_led();
    char ip[16];field_ip(ip);
    char json[768];
    snprintf(json, sizeof(json),
        "{\"owner\":\"%s\",\"busy\":%s,\"error\":%s,\"heap_free\":%u,\"heap_min\":%u,"
        "\"largest_internal\":%u,\"http_stack_hwm\":%u,\"reset_reason\":%d,\"ip\":\"%s\",\"sta_connected\":%s,\"ap_active\":%s,\"network_trial\":%s,\"network_result\":\"%s\",\"archive_test\":%s,\"smb_test\":%s,\"lcd_test\":%s,\"button_ready\":%s,\"button_result\":\"%s\",\"setup_active\":%s,\"experimental_handoff\":%s,\"secure_admin\":%s,\"maintenance_hold\":%s}",
        owner_name(), ownership.busy() ? "true" : "false", ownership.failed() ? "true" : "false",
        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)), static_cast<int>(esp_reset_reason()), ip, field_network_connected()?"true":"false",field_ap&&esp_netif_is_netif_up(field_ap)?"true":"false",network_trial?"true":"false",network_result,archive_test,smb_test,lcd_test,
        button_ready.load()?"true":"false",button_result,setup_until_ms>static_cast<uint64_t>(esp_timer_get_time()/1000)&&!ownership.failed()&&!ownership.busy()&&field_ap&&esp_netif_is_netif_up(field_ap)?"true":"false",
#ifdef CONFIG_SMART_USB_POC_HANDOFF
        "true",
#else
        "false",
#endif
#ifdef SMARTUSB_STORAGE_COORDINATOR
        "true",runtime_storage_allowed?"false":"true"
#else
        "false","false"
#endif
    );
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}
static bool field_admin(httpd_req_t *req);
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static bool c3_field_allowed(httpd_req_t *req);
static bool c3_field_admin(httpd_req_t *req);
static bool c3_storage_command_allowed(httpd_req_t *req);
static bool c3_operator_command(httpd_req_t *req);
static bool field_revision_matches(httpd_req_t *req);
#endif
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
static bool secure_field_local(httpd_req_t *req);
static bool secure_field_admin(httpd_req_t *req);
static bool secure_button_protected_ap();
#endif
static esp_err_t consult_handler(httpd_req_t *req) {
#ifndef CONFIG_SMART_USB_POC_HANDOFF
    return reply(req, "403 Forbidden", "Experimental handoff disabled in this build");
#else
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!c3_storage_command_allowed(req))return reply(req,"403 Forbidden","Authorized operator required");
#else
    if (!field_admin(req)) return reply(req,"403 Forbidden","Authorized PC test administration required");
#endif
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(!runtime_storage_allowed)return reply(req,"409 Conflict","Maintenance HOLD");
#endif
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const bool pc_ejected=header_is(req,"X-PoC-Host-Ejected","yes");
    const bool restricted_trial=c3_trial_pc_only();
    if(req->content_len||(!pc_ejected&&!header_is(req,"X-C3-Host-Ready","yes")))
        return reply(req,"400 Bad Request","Confirm host idle and writes completed before consultation");
    if(!field_revision_matches(req)||ownership.owner()!=Owner::USB_HOST||ownership.busy()||ownership.failed())
        return reply(req,"409 Conflict","Reload current storage state");
    if(restricted_trial&&(!pc_ejected||!c3_trial_marker))
        return reply(req,"403 Forbidden","Restricted OTA trial requires disposable PC media and safe eject; USB unchanged");
#else
    if(req->content_len||!header_is(req,"X-PoC-Host-Ejected","yes"))
        return reply(req,"400 Bad Request","First safely eject disposable PC media; explicit confirmation required");
#endif
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!smartusb::c3::StorageGuardNvs::begin())
        return reply(req,"503 Service Unavailable","Consultation guard not confirmed; USB unchanged");
#endif
    ++button_context;
    auto token = ownership.begin(Owner::FIRMWARE, true);
    if (!token) return reply(req, "409 Conflict", "Storage state does not permit consult");
    refresh_field_led();
    const bool success = stop_usb_and_mount_fat();
    const bool completed=ownership.complete(token, success ? Owner::FIRMWARE : Owner::NONE, success);
    refresh_field_led();
    if (!completed) return reply(req, "500 Internal Server Error", "Handoff failed; no automatic recovery; inspect UART");
    field_revision=esp_random();
#ifdef SMARTUSB_STORAGE_COORDINATOR
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    runtime_consult_released=true;
    runtime_pc_ejected=pc_ejected;
    c3_trial_marker=restricted_trial&&fat_card&&smartusb::archive_test::test_marker("/sd",smartusb::archive_test::Mode::PC_WORKFLOW);
    if(restricted_trial&&!c3_trial_marker)
        return reply(req,"409 Conflict","Restricted trial marker changed; return without writing");
#else
    runtime_pc_ejected=true;
#endif
#endif
    return reply(req,"200 OK","FAT mounted; host release acknowledged, cache not independently certified");
#endif
}
enum class FieldReturn { OK, ALREADY_USB, BLOCKED, FAILED };
[[maybe_unused]] static FieldReturn field_return_command(){
#ifndef CONFIG_SMART_USB_POC_HANDOFF
    return FieldReturn::BLOCKED;
#else
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(!runtime_storage_allowed)return FieldReturn::BLOCKED;
#endif
    if(ownership.failed()||ownership.busy())return FieldReturn::BLOCKED;
    if(ownership.owner()==Owner::USB_HOST)return FieldReturn::ALREADY_USB;
    if(ownership.owner()!=Owner::FIRMWARE||!fat_card)return FieldReturn::BLOCKED;
    // Do not hand back a volume with an unresolved isolated archive transaction.
    // Read only under exclusive FIRMWARE ownership; no cleanup or recovery here.
    if(!ownership.begin_io())return FieldReturn::BLOCKED;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const bool pending=!smartusb::archive_test::pc_work_reconciled("/sd");
#else
    const bool pending=!smartusb::archive_test::all_work_safe("/sd");
#endif
    ownership.end_io();
    if(pending)return FieldReturn::BLOCKED;
    ++button_context;
    auto token=ownership.begin(Owner::USB_HOST);
    if(!token)return FieldReturn::BLOCKED;
    setup_until_ms=0;
    refresh_field_led();
    const bool success=return_to_usb();
    const bool completed=ownership.complete(token,success?Owner::USB_HOST:Owner::NONE,success);
    refresh_field_led();
    if(!completed){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        runtime_storage_allowed=false;
        c3_storage_recovery_result="RETURN_USB_BLOCKED";
#endif
        return FieldReturn::FAILED;
    }
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_record_usb_restored();
#endif
    field_revision=esp_random();
    return FieldReturn::OK;
#endif
}
static esp_err_t return_handler(httpd_req_t *req) {
#ifndef CONFIG_SMART_USB_POC_HANDOFF
    return reply(req, "403 Forbidden", "Experimental handoff disabled in this build");
#else
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!c3_storage_command_allowed(req))return reply(req,"403 Forbidden","Authorized operator required");
#else
    if (!field_admin(req)) return reply(req,"403 Forbidden","Direct test AP and its password required");
#endif
    if (req->content_len || !header_is(req, "X-PoC-Command", "return"))
        return reply(req, "400 Bad Request", "Explicit return command required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!field_revision_matches(req))return reply(req,"409 Conflict","Reload current PC-test state");
#endif
    const auto result=field_return_command();
    if(result==FieldReturn::FAILED)return reply(req,"500 Internal Server Error","Return failed; inspect UART");
    if(result!=FieldReturn::OK)return reply(req,"409 Conflict","Not in consultation, busy or pending archive work");
    return reply(req,"200 OK","MSC available; verify enumeration on host");
#endif
}
static esp_err_t download_handler(httpd_req_t *req) {
    if (!ownership.begin_io()) return reply(req, "409 Conflict", "FAT unavailable");
    FILE *f = fopen(FIXTURE, "rb");
    if (!f) { ownership.end_io(); return reply(req, "404 Not Found", "logger/POC.CSV not readable"); }
    constexpr long MAX_FIXTURE = 1024 * 1024;
    if (fseek(f, 0, SEEK_END) != 0 || ftell(f) < 0 || ftell(f) > MAX_FIXTURE || fseek(f, 0, SEEK_SET) != 0) {
        if (fclose(f) != 0) ownership.fault();
        ownership.end_io();
        return reply(req, "413 Content Too Large", "Fixture unavailable or exceeds 1 MiB");
    }
    httpd_resp_set_type(req, "text/csv");
    httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=POC.CSV");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    char buffer[4096];
    const int64_t deadline = esp_timer_get_time() + 15000000;
    esp_err_t result = ESP_OK;
    while (true) {
        if (esp_timer_get_time() >= deadline) { result = ESP_FAIL; break; }
        const size_t count = fread(buffer, 1, sizeof(buffer), f);
        if (count && httpd_resp_send_chunk(req, buffer, count) != ESP_OK) { result = ESP_FAIL; break; }
        if (ferror(f)) { result = ESP_FAIL; break; }
        if (feof(f)) break;
    }
    if (fclose(f) != 0) { ownership.fault(); result = ESP_FAIL; }
    ownership.end_io();
    if (result == ESP_OK) result = httpd_resp_send_chunk(req, nullptr, 0);
    return result;
}
#include "field_api.inc"
#include "field_admin.inc"
#include "field_settings.inc"
#include "field_device_settings.inc"
#include "field_archive_api.inc"
#include "field_smb.inc"
#include "field_button.inc"

static esp_err_t page_handler(httpd_req_t *req) {
    static const char page[] = R"HTML(<!doctype html><html lang="it"><meta charset="utf-8">
<title>Smart USB Manager - PoC</title><h1>PoC di laboratorio</h1>
<p>Solo SD di prova e PC. Non usare sul TL2310 in produzione. Nessuna prova di cache host.</p>
<p><a href="/report">Apri Report Manager — collaudo integrato</a></p><pre id="status">...</pre><button id="consult">Consulta dopo espulsione sicura PC</button>
<button id="return">Torna in acquisizione</button> <a href="/api/files/download">Scarica POC.CSV</a>
<pre id="result"></pre><script>
const status=document.getElementById('status'), result=document.getElementById('result');
async function refresh(){try{const r=await fetch('/api/status',{cache:'no-store'});status.textContent=await r.text()}catch(e){status.textContent='Offline'}}
async function command(path,headers){try{const key=prompt("Password AP di prova");if(!key)return;const r=await fetch(path,{method:'POST',headers:{...headers,"X-Test-Admin":key}});result.textContent=r.status+' '+await r.text()}catch(e){result.textContent='Esito ignoto: controllare status'}await refresh()}
document.getElementById('consult').onclick=()=>{if(confirm('Espulsione sicura PC completata su SD di prova?'))command('/api/consult',{'X-PoC-Host-Ejected':'yes'})};
document.getElementById('return').onclick=()=>command('/api/return',{'X-PoC-Command':'return'});
refresh();setInterval(refresh,2000);
</script></html>)HTML";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_sendstr(req, page);
}
[[maybe_unused]] static bool start_web() {
    const char *password = CONFIG_SMART_USB_POC_AP_PASSWORD;
    const size_t len = strlen(password);
    if (len < 8 || len > 63) {
        ESP_LOGW(TAG, "PoC AP disabled; configure a disposable local password (8-63 chars)");
        return false;
    }
    if (!ok(nvs_flash_init(), "NVS init (no erase)")) return false;
    field_device_load();
    if (!ok(esp_netif_init(), "netif init") || !ok(esp_event_loop_create_default(), "event loop")) return false;
    field_ap=esp_netif_create_default_wifi_ap();
    if(!field_ap)return false;
    const char *sta_ssid=CONFIG_SMART_USB_POC_STA_SSID;
    const char *sta_password=CONFIG_SMART_USB_POC_STA_PASSWORD;
    const bool sta_enabled=strlen(sta_ssid)>0&&strlen(sta_ssid)<=32&&strlen(sta_password)>=8&&strlen(sta_password)<=63;
    field_sta=esp_netif_create_default_wifi_sta();
    if(!field_sta||esp_netif_set_hostname(field_sta,CONFIG_SMART_USB_POC_HOSTNAME)!=ESP_OK)return false;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;
    if (!ok(esp_wifi_init(&init), "Wi-Fi init") ||
        !ok(esp_wifi_set_storage(WIFI_STORAGE_RAM), "Wi-Fi RAM config") ||
        !ok(esp_wifi_set_mode(sta_enabled?WIFI_MODE_APSTA:WIFI_MODE_AP), "Wi-Fi AP mode")) return false;
    wifi_config_t wifi{};
    const char *ssid = "SmartUSB-PoC";
    memcpy(wifi.ap.ssid, ssid, strlen(ssid));
    wifi.ap.ssid_len = strlen(ssid);
    memcpy(wifi.ap.password, password, len);
    wifi.ap.channel = 1;
    wifi.ap.max_connection = 2;
    wifi.ap.authmode = WIFI_AUTH_WPA2_PSK;
    if(!ok(esp_wifi_set_config(WIFI_IF_AP,&wifi),"Wi-Fi AP config"))return false;
    if(sta_enabled){
        wifi_config_t sta{};
        memcpy(sta.sta.ssid,sta_ssid,strlen(sta_ssid));
        memcpy(sta.sta.password,sta_password,strlen(sta_password));
        sta.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
        if(!ok(esp_wifi_set_config(WIFI_IF_STA,&sta),"Wi-Fi STA test config"))return false;
    }
    if(!ok(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,field_network_event,nullptr),"Wi-Fi event")||
       !ok(esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,field_network_event,nullptr),"IP event"))return false;
    network_event_ready=true;network_configured=sta_enabled;
    if(!ok(esp_wifi_start(),"Wi-Fi start"))return false;
    network_policy.reset(static_cast<uint64_t>(esp_timer_get_time()/1000));
    if(sta_enabled){
        network_attempted=true;network_last_attempt=static_cast<uint64_t>(esp_timer_get_time()/1000);
        if(!ok(esp_wifi_connect(),"Wi-Fi STA test connect"))ESP_LOGW(TAG,"STA test connection failed; AP retained");
    }
    refresh_field_led();
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 12288;
    config.max_uri_handlers = 20;
    config.recv_wait_timeout = 5;
    config.send_wait_timeout = 5;
    httpd_handle_t server = nullptr;
    if (!ok(httpd_start(&server, &config), "HTTP start")) return false;
    const struct { const char *path; httpd_method_t method; esp_err_t (*handler)(httpd_req_t *); } routes[] = {
        {"/", HTTP_GET, field_page_handler}, {"/diagnostics", HTTP_GET, page_handler}, {"/api/status", HTTP_GET, status_handler},
        {"/api/consult", HTTP_POST, consult_handler}, {"/api/return", HTTP_POST, return_handler},
        {"/api/files/download", HTTP_GET, download_handler},
        {"/report", HTTP_GET, field_page_handler}, {"/api/field/list", HTTP_GET, field_list_handler}, {"/api/field/file", HTTP_GET, field_file_handler},
        {"/api/field/settings", HTTP_GET, field_settings_get}, {"/api/field/settings", HTTP_POST, field_settings_post},
        {"/api/field/archive-test", HTTP_POST, field_archive_test_handler}, {"/api/field/smb-test", HTTP_POST, field_smb_test_handler},
        {"/api/field/device-settings", HTTP_GET, field_device_get}, {"/api/field/device-settings", HTTP_POST, field_device_post},
        {"/api/field/network-test", HTTP_POST, field_network_setup}, {"/api/field/smb-config-test", HTTP_POST, field_smb_config_handler}
    };
    for (const auto &route : routes) {
        httpd_uri_t uri{};
        uri.uri = route.path; uri.method = route.method; uri.handler = route.handler;
        if (!ok(httpd_register_uri_handler(server, &uri), "HTTP route")) { httpd_stop(server); return false; }
    }
    // Queue at most one periodic UI update into the same serialized HTTP
    // context. No storage operation or GPIO drawing from the timer task.
    esp_timer_create_args_t tick{};
    tick.callback=field_device_tick;tick.arg=server;tick.name="device_tick";
    esp_timer_handle_t handle=nullptr;
    if(esp_timer_create(&tick,&handle)==ESP_OK){
        if(esp_timer_start_periodic(handle,500000)==ESP_OK)device_tick_ready=true;
        else esp_timer_delete(handle);
    }
    field_button_start(server);
    ESP_LOGI(TAG, "Isolated PoC AP: SmartUSB-PoC, http://192.168.4.1/");
    return true;
}
#ifdef CONFIG_SMART_USB_C3_HTTP_SETUP
#include "c3_http_setup.inc"
#endif
#ifdef CONFIG_SMART_USB_HTTPS_PROBE
#include "secure_https_probe.inc"
#endif
extern "C" void app_main() {
    ESP_LOGW(TAG, "PRE-HARDWARE: no production data; reset reason=%d", static_cast<int>(esp_reset_reason()));
    field_revision=esp_random();
    field_lcd.init();field_led.init();
#if !defined(CONFIG_SMART_USB_OTA_FOUNDATION) || defined(SMARTUSB_STORAGE_COORDINATOR)
    field_lcd.init_pwm();
#endif
    refresh_field_led();
#ifdef CONFIG_SMART_USB_OTA_FOUNDATION
    // Deliberately isolated: no USB, no FAT, no Wi-Fi/admin API, no OTA
    // or rollback confirmation. Verify persistence via UART only.
    if(!ok(nvs_flash_init(),"Maintenance NVS init (no erase)")){ownership.fault();refresh_field_led();return;}
#ifdef CONFIG_SMART_USB_C3_HTTP_SETUP
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Separate namespace: c2 RELEASED/expected records cannot grant c3 access.
    auto c3_hold=smartusb::InterlockNvs::read();
    if(c3_hold==smartusb::BootInterlock::ABSENT){
        if(!smartusb::c3_first_migration_ready()){
            ownership.fault();refresh_field_led();
            ESP_LOGE(TAG,"C3 first migration rejected: require slot A and erased or bootloader-seeded initial otadata; no automatic erase");
            return;
        }
        // Initialize a missing guard only during the verified first migration,
        // before writing HOLD. A reset between the two commits is harmless.
        using G=smartusb::c3::StorageGuard;
        using Guard=smartusb::c3::StorageGuardNvs;
        const auto initial=Guard::read();
        if(initial==G::ABSENT&&!Guard::initialize()){
            ownership.fault();refresh_field_led();return;
        }
        if(Guard::read()!=G::CLEAN){ownership.fault();refresh_field_led();return;}
        if(smartusb::InterlockNvs::initialize_hold())c3_hold=smartusb::InterlockNvs::read();
    }
    // Power cut after auto-release but before intent consumption: RELEASED
    // is durable. Consume the one-shot marker before either exposing storage
    // or converting RELEASED to a new HOLD. Do not mask an unreadable record.
    const bool handback_consumed=c3_hold!=smartusb::BootInterlock::RELEASED||
        smartusb::c3::TrialNvs::consume_handback();
    if(!handback_consumed){
        // Keep RELEASED durable, but do not expose storage or create another
        // HOLD. Keep setup/diagnostics available for recovery.
        ownership.fault();refresh_field_led();
        c3_storage_recovery_result="OTA_HANDBACK_NVS_UNCERTAIN";
        ESP_LOGE(TAG,"OTA handback consumption unconfirmed; storage disabled");
    }
    const auto guard=smartusb::c3::StorageGuardNvs::read();
    const bool clean=smartusb::c3::storage_boot_allowed(guard);
    if(handback_consumed&&c3_hold==smartusb::BootInterlock::RELEASED&&
       (smartusb::ota_boot_snapshot().disposition!=smartusb::BootDisposition::READY||
        !c3_trial_release_verified())){
        if(smartusb::InterlockNvs::enter_hold_from_released())c3_hold=smartusb::InterlockNvs::read();
        else c3_hold=smartusb::BootInterlock::INVALID;
    }
    if(c3_hold!=smartusb::BootInterlock::HOLD&&c3_hold!=smartusb::BootInterlock::RELEASED){
        ownership.fault();refresh_field_led();return;
    }
    field_device_load();
    if(!clean){
        if(guard!=smartusb::c3::StorageGuard::CONSULTING)ownership.fault();
        c3_storage_recovery_result=c3_split_storage_pending()?
            "OFFLINE_FILESYSTEM_INSPECTION_REQUIRED":"LEGACY_HOLD_OR_INVALID_GUARD";
        ESP_LOGE(TAG,"Interrupted or invalid consultation guard: no automatic USB release; inspect disposable SD offline");
    }
    device_starting=false;
    if(handback_consumed&&c3_hold==smartusb::BootInterlock::RELEASED&&clean){
        smartusb::c3::fat32::ProbeResult probe;
        if(c3_inspect_offline(false,probe)){
            if(probe.work_pending){
                if(c3_retain_offline_work_guard())c3_auto_recover_interrupted();
            }else if(!runtime_start_released_storage())ownership.fault();
        }else{
            // No SD access is granted. The clean durable guard and a
            // successful host deinit are independent of card readability.
            c3_offline_ota_unavailable=smartusb::c3::offline_media_unavailable(
                false,c3_offline_controller_quiescent,c3_offline_work_pending,
                !runtime_host_exposed,ownership.failed());
        }
    }else{
        panel_work=smartusb::PanelWork::RECOVERY;
        if(c3_split_storage_pending())c3_auto_recover_interrupted();
    }
    c3_hold=smartusb::InterlockNvs::read();
    const auto c3_snapshot=smartusb::ota_boot_snapshot();
    ESP_LOGI(TAG,"C3 integrated durable HOLD; native boot disposition=%d",
        static_cast<int>(c3_snapshot.disposition));
    if(!probe_ota_boot_init(c3_snapshot,c3_hold)){
        ownership.fault();refresh_field_led();return;
    }
#endif
    if(!c3_start_setup()){
        c3_clear_network_display();
        ESP_LOGE(TAG,"C3 commissioning unavailable; no storage or network recovery bypass");
    }
    return;
#endif
#ifdef CONFIG_SMART_USB_C3_FOUNDATION
    // Compile-only foundation: read c3 records, never create credentials or
    // touch legacy maintenance state, secure_cfg, MSC/FAT or Wi-Fi.
    smartusb::c3::ConfigStore c3_store;
    smartusb::c3::FactoryRecord factory;
    smartusb::StaProfile sta;
    const auto factory_state=c3_store.factory(factory);
    const auto sta_state=c3_store.network(sta);
    smartusb::c3::SmbProfile smb;
    const auto smb_state=c3_store.smb(smb);
    smartusb::wipe_secret(&smb,sizeof(smb));
    smartusb::wipe_secret(&factory,sizeof(factory));
    smartusb::wipe_secret(&sta,sizeof(sta));
    ESP_LOGI(TAG,"C3 foundation: record state factory=%d STA=%d SMB=%d; no runtime enabled",
             static_cast<int>(factory_state),static_cast<int>(sta_state),static_cast<int>(smb_state));
    field_lcd.show(smartusb::PanelMode::RECOVERY,"OFFLINE","SD ?","OFF");
    field_led.color(255,110,0);
    return;
#endif
    auto record=smartusb::InterlockNvs::read();
    if(record==smartusb::BootInterlock::ABSENT&&smartusb::InterlockNvs::initialize_hold())
        record=smartusb::InterlockNvs::read();
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(record==smartusb::BootInterlock::RELEASED){
        if(smartusb::ota_boot_snapshot().disposition!=smartusb::BootDisposition::READY){
            if(!smartusb::InterlockNvs::enter_hold_from_released()){ownership.fault();return;}
            record=smartusb::InterlockNvs::read();
        }
    }
    if(record!=smartusb::BootInterlock::HOLD&&record!=smartusb::BootInterlock::RELEASED){
#else
    if(record!=smartusb::BootInterlock::HOLD){
#endif
        ownership.fault();refresh_field_led();
        ESP_LOGE(TAG,"OTA foundation: invalid or unexpected interlock, MSC disabled");
        return;
    }
#ifdef SMARTUSB_STORAGE_COORDINATOR
    field_device_load();
    if(record==smartusb::BootInterlock::RELEASED){
        if(!runtime_start_released_storage())ESP_LOGE(TAG,"Storage startup failed; no automatic recovery");
        record=smartusb::InterlockNvs::read();
    }else{
        device_starting=false;panel_work=smartusb::PanelWork::RECOVERY;
        refresh_field_led();
    }
#else
    field_lcd.show(smartusb::PanelMode::RECOVERY,"OFFLINE","SD ?","OFF");field_led.color(255,110,0);
    ESP_LOGI(TAG,"OTA foundation: durable HOLD, MSC/network disabled; no release path");
#endif
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
    const auto ota_snapshot=smartusb::ota_boot_snapshot();
    ESP_LOGI(TAG,"Signed HOLD boot disposition=%d",static_cast<int>(ota_snapshot.disposition));
#ifdef CONFIG_SMART_USB_HTTPS_PROBE
    if(!probe_ota_boot_init(ota_snapshot,record)){ESP_LOGE(TAG,"OTA coordinator unavailable; HOLD retained");return;}
#endif
#endif
#ifdef CONFIG_SMART_USB_SECURE_STORE_PROBE
    static smartusb::SecureStaStore secure_store;
    const auto secure_result=secure_store.open(CONFIG_SMART_USB_HMAC_KEY_ID);
    ESP_LOGI(TAG,"Secure partition probe: %s (no credentials written)",esp_err_to_name(secure_result));
#ifdef CONFIG_SMART_USB_HTTPS_PROBE
    if(secure_result==ESP_OK){
        if(!start_https_probe(secure_store))ESP_LOGW(TAG,"HTTPS probe unavailable; no HTTP fallback");
    }
#endif
#endif
#else
    const auto token = ownership.begin(Owner::USB_HOST);
    const bool success = start_usb();
    ownership.complete(token, success ? Owner::USB_HOST : Owner::NONE, success);
    device_starting=false;
    refresh_field_led();
    ESP_LOGI(TAG, "Initial storage owner: %s", owner_name());
    // Wi-Fi failure never forces FAT access or interrupts healthy acquisition.
    start_web();
#endif
}
