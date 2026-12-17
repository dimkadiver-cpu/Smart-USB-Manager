// P4 signed OTA HTTPS probe, compiled only in isolated HOLD.
// No MSC/FAT, no production release route, no automatic provisioning.
#include "freertos/semphr.h"
#include "ota_boot.hpp"
#include "esp_app_desc.h"
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_ota_trial_nvs.hpp"
#include "c3_ota_trial_compat.hpp"
#include "c3_next_trial_policy.hpp"
#endif
static smartusb::Maintenance probe_ota_maintenance{true,smartusb::BootInterlock::HOLD,false};
static smartusb::OtaStage probe_ota_stage{probe_ota_maintenance};
static smartusb::OtaBootSnapshot probe_ota_boot;
static SemaphoreHandle_t probe_ota_mutex=nullptr;
static char probe_ota_token[65]{},probe_ota_session[65]{};
static uint64_t probe_ota_expiry=0,probe_ota_deadline=0;
static bool probe_ota_timed_out=false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static const char *c3_technical_result="NOT_REQUIRED";
static bool c3_technical_attempted=false;
static esp_err_t c3_monitor_status_response(httpd_req_t *,const char *);
static void c3_monitor_note_ack(smartusb::BootDisposition);
static void c3_monitor_note_release();
static void c3_monitor_note_discard(bool,bool);
#endif
class ProbeOtaLock {
public:
    explicit ProbeOtaLock(TickType_t ticks=pdMS_TO_TICKS(1000)){
        locked_=probe_ota_mutex&&xSemaphoreTake(probe_ota_mutex,ticks)==pdTRUE;
    }
    ~ProbeOtaLock(){if(locked_)xSemaphoreGive(probe_ota_mutex);}
    explicit operator bool()const{return locked_;}
    ProbeOtaLock(const ProbeOtaLock&)=delete;
private:bool locked_=false;
};
static smartusb::MaintenanceFacts probe_ota_facts(){
    smartusb::MaintenanceFacts f;
    f.owner=ownership.owner();f.busy=ownership.busy();f.fault=ownership.failed();
    // In this profile start_usb is compiled to refuse startup and FAT is never
    // mounted. This is proof of no exposed host here, NOT a Hach release proof.
    f.msc_stopped=storage==nullptr;f.fat_unmounted=fat_card==nullptr;
#ifdef SMARTUSB_STORAGE_COORDINATOR
    f.host_release_verified=f.msc_stopped&&
        ((!runtime_host_exposed&&f.owner==Owner::NONE&&f.fat_unmounted
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
          &&c3_offline_controller_quiescent
#endif
         )||
         (runtime_pc_ejected&&(f.owner==Owner::FIRMWARE||f.owner==Owner::NONE)));
#else
    f.host_release_verified=f.owner==Owner::NONE&&f.msc_stopped&&f.fat_unmounted;
#endif
    return f;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// The running partition cannot be changed by this runtime's OTA writer.
// Cache verified identity once per boot, not once per one-second poll.
// A recovery mutation always repeats the actual image inspection.
static bool c3_read_running_identity(smartusb::ExpectedImage &out){
    smartusb::VerifiedOtaImage v;
    if(!smartusb::ota_inspect_image(esp_ota_get_running_partition(),0,v))return false;
    out={};out.slot=v.slot;out.length=static_cast<uint32_t>(v.length);
    memcpy(out.sha256.data(),v.sha256,32);return out.valid();
}
static bool c3_cached_running_identity(smartusb::ExpectedImage &out){
    static smartusb::ExpectedImage cached;
    static const bool verified=c3_read_running_identity(cached);
    if(verified)out=cached;
    return verified;
}
static bool c3_trial_terminal_slot(){
    smartusb::c3::TrialRecord r;const auto load=smartusb::c3::TrialNvs::read(r);
    if(load==smartusb::c3::TrialLoad::ABSENT)return smartusb::ota_slot_index(esp_ota_get_running_partition())<=1;
    smartusb::ExpectedImage actual;
    return load==smartusb::c3::TrialLoad::VALID&&c3_cached_running_identity(actual)&&smartusb::c3::trial_terminal_image(load,r,actual);
}
static smartusb::c3::OfflineOtaFacts c3_offline_ota_facts(){
    using namespace smartusb;
    using namespace smartusb::c3;
    OfflineOtaFacts f;
    f.interlock=InterlockNvs::read();f.guard=StorageGuardNvs::read();
    f.ota=smartusb::ota_boot_snapshot().disposition;
    ExpectedImage expected;
    f.expected_absent=probe_ota_boot.record_state==ExpectedState::ABSENT&&
        ExpectedImageNvs::read(expected)==ExpectedState::ABSENT;
    f.terminal_trial=c3_trial_terminal_slot();
    f.stage_idle=probe_ota_maintenance.state()==MaintenanceState::IDLE&&
        !probe_ota_token[0]&&!probe_ota_stage.verified();
    f.storage_unavailable=c3_offline_ota_unavailable;
    f.controller_quiescent=c3_offline_controller_quiescent;
    f.host_never_exposed=!runtime_host_exposed;
    f.owner_none=ownership.owner()==Owner::NONE;
    f.msc_absent=storage==nullptr;f.fat_unmounted=fat_card==nullptr;
    // This is offline storage evidence, not the live I/O fact in Maintenance.
    // CONSULTING may intentionally carry pending work through an OTA.
    f.no_known_work=!c3_offline_work_pending;
    f.busy=ownership.busy();f.fault=ownership.failed();
    f.storage_allowed=runtime_storage_allowed;
    return f;
}
static bool c3_can_enter_offline_ota(){
    return smartusb::c3::offline_ota_entry(c3_offline_ota_facts());
}
static bool c3_can_resume_ota_hold(){
    using namespace smartusb;
    ExpectedImage expected;
    return probe_ota_maintenance.state()==MaintenanceState::HOLD&&
        probe_ota_maintenance.generation()==0&&
        c3::offline_hold_resume(probe_ota_facts(),InterlockNvs::read(),
            ota_boot_snapshot().disposition,ExpectedImageNvs::read(expected)==ExpectedState::ABSENT,
            !probe_ota_token[0]&&!probe_ota_stage.verified(),runtime_storage_allowed);
}
// Only an exact, durable OTA handback may use the existing offline storage
// recovery route on STA while HOLD is retained. Historical HOLD stays AP-only.
static bool c3_can_recover_pending_handback(){
    using namespace smartusb;
    using namespace smartusb::c3;
    if(runtime_host_exposed||StorageGuardNvs::read()!=StorageGuard::CONSULTING||
       !c3_can_resume_ota_hold())return false;
    const auto s=ota_boot_snapshot();
    TrialRecord trial;ExpectedImage current,actual;
    return s.disposition==BootDisposition::READY&&
        s.observed.running_state==NativeOtaState::VALID&&s.observed.running==s.observed.selected&&
        CurrentImageNvs::read(current)==ExpectedState::VALID&&c3_cached_running_identity(actual)&&
        TrialNvs::read(trial)==TrialLoad::VALID&&auto_handback_matches(TrialLoad::VALID,trial,current,actual);
}
static bool c3_trial_exact_running(const smartusb::ExpectedImage &expected){
    smartusb::VerifiedOtaImage image;
    return smartusb::ota_inspect_image(esp_ota_get_running_partition(),expected.length,image)&&
        image.slot==expected.slot&&image.length==expected.length&&
        memcmp(image.sha256,expected.sha256.data(),32)==0;
}
static bool c3_trial_release_slot(){
    using namespace smartusb::c3;
    TrialRecord r;const auto load=TrialNvs::read(r);
    if(!trial_storage_slot(load,r,smartusb::ota_slot_index(esp_ota_get_running_partition()),pc_test_trial(r)))return false;
    if(load==TrialLoad::ABSENT)return true;
    smartusb::ExpectedImage actual;
    if(!c3_cached_running_identity(actual))return false;
    if(r.terminal())return actual==r.terminal_image();
    return actual==r.candidate&&(!r.compatible()||approved_trial_previous(r.previous));
}
static bool c3_trial_release_verified(){
    using namespace smartusb::c3;
    TrialRecord r;const auto load=TrialNvs::read(r);
    if(!trial_storage_slot(load,r,smartusb::ota_slot_index(esp_ota_get_running_partition()),pc_test_trial(r)))return false;
    if(load==TrialLoad::ABSENT)return true;
    if(r.compatible())return approved_trial_previous(r.previous)&&
        c3_trial_exact_running(r.candidate)&&smartusb::ota_trial_image_verified(r.previous);
    if(pc_test_trial(r))return c3_trial_exact_running(r.candidate)&&
        smartusb::ota_trial_image_verified(r.previous);
    return c3_trial_exact_running(r.terminal_image());
}
static const char *c3_serial_reconcile_blocker(const smartusb::c3::TrialRecord &r,const smartusb::ExpectedImage &actual){
    using namespace smartusb;
    using namespace smartusb::c3;
    TrialRecord next;ExpectedImage expected,known;const auto f=probe_ota_facts();
    if(r.auto_handback())return "HANDBACK_PENDING";
    if(!serial_reconciled_record(r,actual,next))return "LEGACY_RECORD_UNRESOLVED";
    const auto evidence=CurrentImageNvs::read(known);
    if(evidence==ExpectedState::ABSENT)return "SERIAL_TRUST_ANCHOR_ABSENT";
    if(evidence!=ExpectedState::VALID)return "SERIAL_TRUST_RECORD_INVALID";
    if(!serial_identity_previously_verified(evidence,known,actual))return "SERIAL_IMAGE_NOT_PREVIOUSLY_VERIFIED";
    if(probe_ota_boot.disposition!=BootDisposition::READY)return "BOOT_NOT_READY";
    if(probe_ota_boot.observed.running_state!=NativeOtaState::VALID)return "NATIVE_NOT_VALID";
    if(probe_ota_boot.observed.running!=actual.slot||probe_ota_boot.observed.selected!=actual.slot)return "SLOT_MISMATCH";
    if(probe_ota_maintenance.state()!=MaintenanceState::HOLD)return "RAM_NOT_HOLD";
    if(InterlockNvs::read()!=BootInterlock::HOLD)return "NVS_NOT_HOLD";
    if(ExpectedImageNvs::read(expected)!=ExpectedState::ABSENT)return "EXPECTED_RECORD_PRESENT";
    if(probe_ota_token[0])return "ACTIVE_LEASE";
    if(probe_ota_stage.verified())return "STAGED_IMAGE";
    if(runtime_storage_allowed)return "STORAGE_ENABLED";
    if(f.owner!=Owner::NONE)return "STORAGE_OWNER";
    if(f.busy)return "STORAGE_BUSY";
    if(f.fault)return "STORAGE_FAULT";
    if(f.unfinished_work)return "STORAGE_UNFINISHED";
    if(!f.host_release_verified)return "HOST_RELEASE_UNVERIFIED";
    if(!f.msc_stopped)return "MSC_ACTIVE";
    if(!f.fat_unmounted)return "FAT_MOUNTED";
    if(!c3_offline_controller_quiescent&&!runtime_pc_ejected)return "STORAGE_CONTROLLER_UNCERTAIN";
    const auto guard=StorageGuardNvs::read();
    if(guard!=StorageGuard::CLEAN&&guard!=StorageGuard::CONSULTING)return "STORAGE_GUARD_INVALID";
    return nullptr;
}
static bool c3_serial_reconcile_allowed(const smartusb::c3::TrialRecord &r,const smartusb::ExpectedImage &actual){
    return c3_serial_reconcile_blocker(r,actual)==nullptr;
}
static bool c3_trial_ready(const smartusb::c3::TrialRecord &r){
    const auto f=probe_ota_facts();
    return r.open()&&probe_ota_boot.disposition==smartusb::BootDisposition::READY&&
        probe_ota_boot.record_state==smartusb::ExpectedState::ABSENT&&
        probe_ota_boot.observed.running==r.candidate.slot&&
        probe_ota_boot.observed.selected==r.candidate.slot&&
        probe_ota_boot.observed.running_state==smartusb::NativeOtaState::VALID&&
        !probe_ota_token[0]&&!f.busy&&!f.fault&&!f.unfinished_work;
}
static bool c3_trial_can_accept(const smartusb::c3::TrialRecord &r){
    using M=smartusb::MaintenanceState;
    if(!c3_trial_ready(r))return false;
    const auto f=probe_ota_facts();const auto m=probe_ota_maintenance.state();
    if(((r.compatible()&&smartusb::c3::approved_trial_previous(r.previous))||
        smartusb::c3::pc_test_trial(r))&&m==M::IDLE&&runtime_storage_allowed)return true;
    return m==M::HOLD&&smartusb::InterlockNvs::read()==smartusb::BootInterlock::HOLD&&
        f.owner==Owner::NONE&&f.host_release_verified&&f.msc_stopped&&f.fat_unmounted&&
        smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read());
}
static bool c3_trial_can_restore(const smartusb::c3::TrialRecord &r){
    using M=smartusb::MaintenanceState;
    if(!c3_trial_ready(r)||!r.compatible()||!smartusb::c3::approved_trial_previous(r.previous))return false;
    const auto f=probe_ota_facts();const auto m=probe_ota_maintenance.state();
    if(m==M::IDLE&&runtime_storage_allowed&&runtime_pc_ejected&&f.owner==Owner::FIRMWARE&&
       f.host_release_verified&&f.msc_stopped)return true;
    return m==M::HOLD&&smartusb::InterlockNvs::read()==smartusb::BootInterlock::HOLD&&
        f.owner==Owner::NONE&&f.host_release_verified&&f.msc_stopped&&f.fat_unmounted&&
        smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read());
}
#endif
static bool probe_ota_sta_ready(){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!c3_has_active||c3_trial.active()||c3_persistence_uncertain||!c3_sta_ready())return false;
    // SPEC09: authenticated STA readiness is independent of offline storage.
    // Entry, staging and handback retain their own ownership/interlock gates.
    smartusb::StaProfile saved;
    wifi_config_t cfg{};const char *host=nullptr;
    const bool ok=c3_setup_store.network(saved)==smartusb::c3::LoadState::VALID&&
        esp_wifi_get_config(WIFI_IF_STA,&cfg)==ESP_OK&&
        esp_netif_get_hostname(field_sta,&host)==ESP_OK&&host&&strcmp(host,saved.hostname)==0&&
        memcmp(cfg.sta.ssid,saved.ssid,32)==0&&memcmp(cfg.sta.password,saved.password,64)==0&&
        strcmp(saved.ssid,c3_active_network.ssid)==0&&strcmp(saved.password,c3_active_network.password)==0&&
        strcmp(saved.hostname,c3_active_network.hostname)==0&&c3_matches(saved);
    smartusb::wipe_secret(&saved,sizeof(saved));smartusb::wipe_secret(&cfg,sizeof(cfg));
    return ok;
#else
    if(!probe_store||!probe_store->ready()||network_trial||!field_network_connected())return false;
    smartusb::StaProfile saved;
    wifi_config_t cfg{};wifi_ap_record_t ap{};const char *host=nullptr;
    const bool ok=probe_store->load(saved)==ESP_OK&&
        esp_wifi_get_config(WIFI_IF_STA,&cfg)==ESP_OK&&esp_wifi_sta_get_ap_info(&ap)==ESP_OK&&
        esp_netif_get_hostname(field_sta,&host)==ESP_OK&&host&&strcmp(host,saved.hostname)==0&&
        memcmp(cfg.sta.ssid,saved.ssid,32)==0&&memcmp(ap.ssid,saved.ssid,32)==0&&
        memcmp(cfg.sta.password,saved.password,64)==0;
    smartusb::wipe_secret(&saved,sizeof(saved));smartusb::wipe_secret(&cfg,sizeof(cfg));
    return ok;
#endif
}
static void probe_ota_clear_lease(){
    smartusb::wipe_secret(probe_ota_token,sizeof(probe_ota_token));
    smartusb::wipe_secret(probe_ota_session,sizeof(probe_ota_session));probe_ota_expiry=0;
}
static bool probe_ota_lease_alive(){
    return probe_ota_token[0]&&probe_now()<probe_ota_expiry&&
        probe_session.authorized(probe_ota_session,64,probe_now())
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        &&probe_ota_sta_ready()
#endif
        ;
}
static void probe_ota_cancel_active(){
    using M=smartusb::MaintenanceState;
    const auto state=probe_ota_maintenance.state();const auto gen=probe_ota_maintenance.generation();
    if(gen&&(state==M::RECEIVING||state==M::VERIFIED)){
        if(!probe_ota_stage.cancel(gen))probe_ota_maintenance.fault();
    }else if(gen&&state==M::HOLD){
        if(!probe_ota_maintenance.cancel(gen,true))probe_ota_maintenance.fault();
    }
    probe_ota_clear_lease();
}
static void probe_ota_expire(){
    if(probe_ota_token[0]&&!probe_ota_lease_alive()){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        const bool timed_out=probe_now()>=probe_ota_expiry;
#endif
        probe_ota_cancel_active();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        if(probe_ota_maintenance.state()==smartusb::MaintenanceState::HOLD)c3_monitor_note_discard(false,timed_out);
#endif
    }
}
static void probe_ota_tick(){
    ProbeOtaLock lock;if(lock)probe_ota_expire();
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// Runs only on the serialized local controller after the HTTP/tick setup.
// No external connectivity or login is part of technical VALID. The native
// deadline task remains the rollback authority if positive evidence is absent.
static void c3_ota_technical_tick(bool (*local_check)()){
    ProbeOtaLock lock;if(!lock)return;
    using D=smartusb::BootDisposition;using M=smartusb::MaintenanceState;
    const bool pending=probe_ota_boot.disposition==D::PENDING_UPDATE;
    const bool confirmed=probe_ota_boot.disposition==D::CONFIRMED&&
        probe_ota_boot.record_state==smartusb::ExpectedState::VALID&&
        probe_ota_boot.expected.kind==smartusb::ExpectedKind::UPDATE;
    // Recover the exact predecessor after a cut before selection or native
    // rollback. Do not mark a candidate VALID, infer a rollback, or arm
    // automatic storage release from an old ABORTED record.
    if(!pending&&!confirmed&&probe_ota_maintenance.state()==M::HOLD&&
       !probe_ota_token[0]&&!probe_ota_stage.verified()&&!runtime_storage_allowed&&
       (probe_ota_boot.disposition==D::READY||probe_ota_boot.disposition==D::ROLLED_BACK||
        probe_ota_boot.disposition==D::INTERRUPTED)){
        using namespace smartusb;
        using namespace smartusb::c3;
        TrialRecord trial;ExpectedImage actual;
        const auto load=TrialNvs::read(trial);
        const auto f=probe_ota_facts();
        if(load==TrialLoad::VALID&&(trial.state==TrialState::PREPARED||trial.state==TrialState::ABORTED||trial.state==TrialState::ABORTED_HAND_BACK)&&
           c3_cached_running_identity(actual)&&
           recover_prepared_update(load,trial,probe_ota_boot.record_state,probe_ota_boot.expected,
               probe_ota_boot.disposition,probe_ota_boot.observed,actual)&&
           InterlockNvs::read()==BootInterlock::HOLD&&f.owner==Owner::NONE&&
           !f.busy&&!f.fault&&!f.unfinished_work&&f.host_release_verified&&
           f.msc_stopped&&f.fat_unmounted&&local_check&&local_check()){
            const auto prior=probe_ota_boot.disposition;
            if(ota_acknowledge(probe_ota_maintenance,f)){
                probe_ota_boot=ota_boot_snapshot();
                c3_technical_result=prior==D::ROLLED_BACK?"ROLLBACK_RECONCILED":"INTERRUPTED_RECONCILED";
                c3_monitor_note_ack(prior==D::READY?D::INTERRUPTED:prior);
            }else{
                probe_ota_boot=ota_boot_snapshot();
                c3_technical_result="RECOVERY_ACK_FAILED";
                probe_ota_maintenance.fault();
            }
            return;
        }
    }
    // SPEC09: finish a technically confirmed update even after reboot between
    // ACK and acceptance. Require the independently persisted OTA identity;
    // a legacy or serial mismatch cannot enter this path.
    if(!pending&&!confirmed&&probe_ota_boot.disposition==D::READY&&
       probe_ota_boot.record_state==smartusb::ExpectedState::ABSENT&&
       probe_ota_boot.observed.running_state==smartusb::NativeOtaState::VALID&&
       probe_ota_boot.observed.running==probe_ota_boot.observed.selected&&
       probe_ota_maintenance.state()==M::HOLD){
        using namespace smartusb;
        using namespace smartusb::c3;
        TrialRecord trial;ExpectedImage current,actual;
        // Storage admission is separate from firmware acceptance. Retry on
        // subsequent ticks, but throttle the offline FAT audit.
        static uint64_t next_release_check=0;
        const auto trial_load=TrialNvs::read(trial);
        if(trial_load==TrialLoad::INVALID){
            c3_technical_result="AUTO_TRIAL_RECORD_INVALID";return;
        }
        if(trial_load==TrialLoad::VALID&&trial.auto_handback()){
            if(CurrentImageNvs::read(current)!=ExpectedState::VALID||
               !c3_cached_running_identity(actual)||!auto_handback_matches(trial_load,trial,current,actual)){
                c3_technical_result="AUTO_HANDBACK_IDENTITY_MISMATCH";return;
            }
            if(!local_check||!local_check()){
                c3_technical_result="WAITING_LOCAL_SELF_TEST";return;
            }
            if(probe_now()<next_release_check)return;
            next_release_check=probe_now()+30000;
            const auto f=probe_ota_facts();
            ExpectedImage expected;
            c3_technical_result="WAITING_STORAGE";
            if(InterlockNvs::read()==BootInterlock::HOLD&&
               ExpectedImageNvs::read(expected)==ExpectedState::ABSENT&&
               ota_boot_snapshot().disposition==D::READY&&!runtime_storage_allowed&&
               !probe_ota_token[0]&&!probe_ota_stage.verified()&&
               f.owner==Owner::NONE&&!f.busy&&!f.fault&&!f.unfinished_work&&
               f.host_release_verified&&f.msc_stopped&&f.fat_unmounted&&
               storage_boot_allowed(StorageGuardNvs::read())&&c3_trial_release_verified()){
                smartusb::c3::fat32::ProbeResult probe{};
                const bool audited=c3_inspect_offline(false,probe);
                if(audited&&probe.work_pending){
                    if(!c3_retain_offline_work_guard())c3_technical_result="AUTO_STORAGE_GUARD_FAILED";
                    return;
                }
                if(audited&&!probe.work_pending){
                    // Keep the intent until the interlock release is durable.
                    // A reset before that point resumes HOLD; a reset after it
                    // consumes the intent at boot before any new HOLD or MSC.
                    const bool durable=InterlockNvs::release_from_hold();
                    if(!durable||!TrialNvs::consume_handback()||
                       !probe_ota_maintenance.release(f,true,durable)){
                        probe_ota_maintenance.fault();ownership.fault();
                        c3_technical_result="AUTO_RELEASE_FAILED";
                    }else if(!runtime_start_released_storage()){
                        probe_ota_maintenance.fault();
                        c3_technical_result="AUTO_STORAGE_START_FAILED";
                    }else{
                        c3_technical_result="AUTO_RELEASED";
                        c3_monitor_note_release();
                    }
                    probe_ota_boot=smartusb::ota_boot_snapshot();
                }else c3_technical_result="WAITING_STORAGE";
            }
            return;
        }
        if(trial_load==TrialLoad::VALID&&
           (trial.state==TrialState::OPEN||trial.compatible())&&
           CurrentImageNvs::read(current)==ExpectedState::VALID&&
           current==trial.candidate&&c3_cached_running_identity(actual)&&actual==current&&
           local_check&&local_check()){
            const auto f=probe_ota_facts();
            ExpectedImage expected;
            if(InterlockNvs::read()==BootInterlock::HOLD&&
               ExpectedImageNvs::read(expected)==ExpectedState::ABSENT&&
               !runtime_storage_allowed&&!probe_ota_stage.verified()&&f.owner==Owner::NONE&&
               !f.busy&&!f.fault&&!f.unfinished_work&&f.host_release_verified&&
               f.msc_stopped&&f.fat_unmounted&&!probe_ota_token[0]){
                trial.state=TrialState::ACCEPTED_HAND_BACK;
                c3_technical_result=TrialNvs::save(trial)?"AUTO_ACCEPTED":"AUTO_ACCEPT_FAILED";
            }
        }
        return;
    }
    if((!pending&&!confirmed)||c3_technical_attempted)return;
    const auto facts=probe_ota_facts();
    smartusb::c3::next::TechnicalFacts t;
    t.controller=local_check!=nullptr;
    t.guard_clean=smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read());
    t.hold=smartusb::InterlockNvs::read()==smartusb::BootInterlock::HOLD;
    t.quiescent=facts.owner==Owner::NONE&&!facts.busy&&!facts.fault&&!facts.unfinished_work&&
        facts.host_release_verified&&facts.msc_stopped&&facts.fat_unmounted&&!probe_ota_token[0];
    t.resources=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>=smartusb::ota_chunk_bytes;
    t.pending=probe_ota_maintenance.state()==M::PENDING_VERIFY;
    t.within_deadline=!probe_ota_timed_out&&probe_ota_deadline&&probe_now()<probe_ota_deadline;
    t.config=t.controller&&local_check();
    t.native_valid=probe_ota_boot.observed.running_state==smartusb::NativeOtaState::VALID;
    t.confirmed_update=confirmed&&(probe_ota_maintenance.state()==M::HOLD||
        probe_ota_maintenance.state()==M::VALID);
    if(pending?!smartusb::c3::next::technical_ready(t):
        !smartusb::c3::next::technical_reconcile_ready(t)){
        c3_technical_result=confirmed?"WAITING_LOCAL_ACK":"WAITING_LOCAL_SELF_TEST";return;
    }
    c3_technical_attempted=true;
    if(pending&&!smartusb::ota_confirm_running(probe_ota_maintenance,facts,true,true,probe_ota_deadline)){
        probe_ota_boot=smartusb::ota_boot_snapshot();c3_technical_result="TECHNICAL_CONFIRM_FAILED";return;
    }
    probe_ota_boot=smartusb::ota_boot_snapshot();
    // Same exact-image checks and durable trial transition as explicit ACK.
    // Technical reconciliation never releases storage or accepts the trial.
    if(!smartusb::ota_acknowledge(probe_ota_maintenance,probe_ota_facts())){
        probe_ota_boot=smartusb::ota_boot_snapshot();c3_technical_result="ACK_REQUIRED";return;
    }
    probe_ota_boot=smartusb::ota_boot_snapshot();c3_technical_result="VALID_RECONCILED";
    c3_monitor_note_ack(D::CONFIRMED);
}
#endif
static bool probe_ota_network_allowed(){
    ProbeOtaLock lock;if(!lock)return false;
    probe_ota_expire();
    using D=smartusb::BootDisposition;using M=smartusb::MaintenanceState;
    if(probe_ota_token[0]||ownership.busy()||ownership.failed())return false;
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(probe_ota_maintenance.state()==M::IDLE&&runtime_storage_allowed)
        return probe_ota_boot.disposition==D::READY;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Network/admin access may recover a separate blocked storage domain.
    // OTA entry/release remain independently gated by runtime/owner/HOLD.
    // Clean boot without a usable SD must still permit protected STA setup,
    // confirmation/cancellation and AP recovery. Otherwise OTA can be
    // advertised yet unreachable when no saved STA connection exists.
    if(smartusb::c3::offline_network_recovery(c3_offline_ota_facts()))return true;
    // Pending offline work is admitted by the same quiescence policy above;
    // no permissive fallback after a failed controller/mount transition.
#endif
#endif
    return probe_ota_maintenance.state()==M::HOLD&&
        (probe_ota_boot.disposition==D::READY||probe_ota_boot.disposition==D::BOOTSTRAP_REQUIRED);
}
static bool probe_ota_auth(httpd_req_t *req,bool token_required){
    if(!probe_mutation(req,true)||!probe_ota_sta_ready())return false;
    if(!token_required)return true;
    if(!probe_ota_lease_alive())return false;
    char cookie[65]{},token[65]{};
    const bool ok=probe_cookie(req,cookie)&&smartusb::equal_secret(cookie,probe_ota_session,64)&&
        httpd_req_get_hdr_value_str(req,"X-OTA-Token",token,sizeof(token))==ESP_OK&&
        smartusb::hex_token(token,strlen(token))&&smartusb::equal_secret(token,probe_ota_token,64);
    smartusb::wipe_secret(cookie,sizeof(cookie));smartusb::wipe_secret(token,sizeof(token));
    return ok;
}
static const char *probe_ota_disposition(){
    using D=smartusb::BootDisposition;
    switch(probe_ota_boot.disposition){
        case D::BOOTSTRAP_REQUIRED:return "BOOTSTRAP_REQUIRED";case D::READY:return "READY";
        case D::REBOOT_SELECTED:return "REBOOT_SELECTED";case D::PENDING_BOOTSTRAP:return "PENDING_BOOTSTRAP";
        case D::PENDING_UPDATE:return "PENDING_UPDATE";case D::CONFIRMED:return "CONFIRMED";
        case D::ROLLED_BACK:return "ROLLED_BACK";case D::INTERRUPTED:return "INTERRUPTED";
        default:return "ERROR";
    }
}
static const char *probe_ota_phase(){
    using M=smartusb::MaintenanceState;
    switch(probe_ota_maintenance.state()){
        case M::IDLE:return "IDLE";case M::HOLD:return "HOLD";case M::RECEIVING:return "RECEIVING";case M::VERIFIED:return "VERIFIED";
        case M::COMMITTED:return "COMMITTED";case M::PENDING_VERIFY:return "PENDING_VERIFY";
        case M::VALID:return "VALID";case M::ROLLED_BACK:return "ROLLED_BACK";
        default:return "ERROR";
    }
}
static esp_err_t probe_ota_status(httpd_req_t *req){
    char cookie[65]{};
    const bool auth=probe_socket(req,false,false)&&probe_cookie(req,cookie)&&probe_session.authorized(cookie,64,probe_now());
    smartusb::wipe_secret(cookie,sizeof(cookie));
    if(!auth)return probe_reply(req,"403 Forbidden","Authentication required");
    ProbeOtaLock lock;if(!lock)return probe_reply(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    using D=smartusb::BootDisposition;using M=smartusb::MaintenanceState;
    const auto d=probe_ota_boot.disposition;const auto state=probe_ota_maintenance.state();
    const bool sta=probe_socket(req,true,false)&&probe_ota_sta_ready();
    const bool lease=probe_ota_lease_alive();
    bool begin=sta&&!lease&&((state==M::HOLD&&(d==D::READY||d==D::BOOTSTRAP_REQUIRED))||
        ((state==M::HOLD||state==M::COMMITTED)&&d==D::REBOOT_SELECTED));
    bool release=false;
#ifdef SMARTUSB_STORAGE_COORDINATOR
    begin=begin||(sta&&!lease&&state==M::IDLE&&d==D::READY&&runtime_storage_allowed&&
        runtime_pc_ejected&&ownership.owner()==Owner::FIRMWARE&&!ownership.busy()&&!ownership.failed());
    const auto f=probe_ota_facts();
    release=sta&&!lease&&state==M::HOLD&&d==D::READY&&f.owner==Owner::NONE&&
        !f.busy&&!f.fault&&f.host_release_verified&&f.msc_stopped&&f.fat_unmounted;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    release=release&&smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read())&&c3_trial_release_slot();
    // A prepared, already selected update can still be rebooted after a lost
    // response; it cannot start another stage.
    const bool offline_begin=sta&&!lease&&c3_can_enter_offline_ota();
    begin=begin||offline_begin;
    const bool terminal=d!=D::REBOOT_SELECTED&&c3_trial_terminal_slot();
    if(d!=D::REBOOT_SELECTED){
        begin=begin&&terminal;
        if(state==M::HOLD)begin=begin&&c3_can_resume_ota_hold();
    }
    // Preparation is NOT staging permission. Explicit PC safe eject and the
    // consultation route still verify revision and ownership, without SD qualification.
    const bool prepare=sta&&!lease&&d==D::READY&&state==M::IDLE&&terminal&&
        runtime_storage_allowed&&ownership.owner()==Owner::USB_HOST&&
        !ownership.busy()&&!ownership.failed()&&
        smartusb::InterlockNvs::read()==smartusb::BootInterlock::RELEASED&&
        smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read());
#endif
#endif
    const bool pending=d==D::PENDING_BOOTSTRAP||d==D::PENDING_UPDATE;
    bool manual_confirm=pending;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    manual_confirm=d==D::PENDING_BOOTSTRAP;
#endif
    const auto now=probe_now();
    const auto remaining=pending&&!probe_ota_timed_out&&now<probe_ota_deadline?(probe_ota_deadline-now+999)/1000:0;
    const auto *v=probe_ota_stage.verified();
    const uint8_t *digest=v?v->sha256:(probe_ota_boot.record_state==smartusb::ExpectedState::VALID?probe_ota_boot.expected.sha256.data():nullptr);
    char hex[65]{};constexpr char digits[]="0123456789abcdef";
    if(digest)for(unsigned i=0;i<32;++i){hex[2*i]=digits[digest[i]>>4];hex[2*i+1]=digits[digest[i]&15];}
    const auto *desc=esp_app_get_description();
    const char *version=desc&&smartusb::ota_version_contract(desc->version,sizeof(desc->version))?desc->version:"unknown";
    bool ack=sta&&!lease&&(d==D::CONFIRMED||d==D::ROLLED_BACK||d==D::INTERRUPTED)&&state!=M::ERROR;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    smartusb::c3::TrialRecord trial;const auto trial_load=smartusb::c3::TrialNvs::read(trial);
    ack=ack||(sta&&!lease&&d==D::READY&&state==M::HOLD&&
        trial_load==smartusb::c3::TrialLoad::VALID&&
        probe_ota_boot.record_state==smartusb::ExpectedState::ABSENT&&
        ((trial.state==smartusb::c3::TrialState::PREPARED&&
          probe_ota_boot.observed.running==trial.previous.slot&&probe_ota_boot.observed.selected==trial.previous.slot)||
         (trial.state==smartusb::c3::TrialState::RESTORE_REQUESTED&&
          probe_ota_boot.observed.running==trial.candidate.slot&&probe_ota_boot.observed.selected==trial.candidate.slot)));
#endif
    char body[1280]{};
    snprintf(body,sizeof(body),"{\"version\":\"%s\",\"running\":%u,\"selected\":%u,\"state\":\"%s\",\"phase\":\"%s\",\"lease\":%s,\"can_begin\":%s,\"can_upload\":%s,\"can_reboot\":%s,\"can_confirm\":%s,\"can_cancel\":%s,\"can_ack\":%s,\"remaining_s\":%llu,\"timed_out\":%s,\"bytes\":%u,\"sha256\":\"%s\",\"can_release\":%s}",
        version,static_cast<unsigned>(probe_ota_boot.observed.running),static_cast<unsigned>(probe_ota_boot.observed.selected),
        probe_ota_disposition(),probe_ota_phase(),lease?"true":"false",begin?"true":"false",
        sta&&lease&&d==D::READY&&state==M::HOLD?"true":"false",
        sta&&lease&&(d==D::REBOOT_SELECTED||(d==D::BOOTSTRAP_REQUIRED&&state==M::HOLD)||(d==D::READY&&state==M::VERIFIED))?"true":"false",
        sta&&manual_confirm&&remaining&&state==M::PENDING_VERIFY?"true":"false",
        sta&&lease&&(state==M::HOLD||state==M::VERIFIED)&&d!=D::REBOOT_SELECTED?"true":"false",
        ack?"true":"false",
        static_cast<unsigned long long>(remaining),probe_ota_timed_out?"true":"false",
        static_cast<unsigned>(v?v->length:(digest?probe_ota_boot.expected.length:0)),hex,release?"true":"false");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const auto used=strlen(body);
    if(!used||body[used-1]!='}')return probe_reject(req,"503 Service Unavailable","Firmware status overflow");
    // Record evidence only; never hash an image again on a polling path.
    // The mutating routes independently verify the actual slots and digests.
    char previous_hash[65]{},candidate_hash[65]{};
    const bool pair=trial_load==smartusb::c3::TrialLoad::VALID;
    if(pair)for(unsigned i=0;i<32;++i){
        const auto a=trial.previous.sha256[i],b=trial.candidate.sha256[i];
        previous_hash[2*i]=digits[a>>4];previous_hash[2*i+1]=digits[a&15];
        candidate_hash[2*i]=digits[b>>4];candidate_hash[2*i+1]=digits[b&15];
    }
    smartusb::ExpectedImage actual;
    const bool actual_ok=pair&&c3_cached_running_identity(actual);
    const bool mismatch=actual_ok&&trial.terminal()&&!(actual==trial.terminal_image());
    const bool serial=sta&&mismatch&&c3_serial_reconcile_allowed(trial,actual);
    const char *serial_blocker=trial_load==smartusb::c3::TrialLoad::INVALID?"TRIAL_RECORD_INVALID":
        trial_load==smartusb::c3::TrialLoad::ABSENT?"TRIAL_RECORD_ABSENT":
        !actual_ok?"IDENTITY_UNAVAILABLE":!trial.terminal()?"LEGACY_RECORD_UNRESOLVED":
        !mismatch?"NO_TERMINAL_MISMATCH":!sta?"STA_REQUIRED":c3_serial_reconcile_blocker(trial,actual);
    char actual_hash[65]{};
    if(actual_ok)for(unsigned i=0;i<32;++i){actual_hash[2*i]=digits[actual.sha256[i]>>4];actual_hash[2*i+1]=digits[actual.sha256[i]&15];}
    const auto n=snprintf(body+used-1,sizeof(body)-used+1,
        ",\"offline_ota_entry\":%s,\"can_prepare\":%s,\"trial_phase\":\"%s\",\"technical_check\":\"%s\",\"can_accept\":%s,\"can_restore\":%s,\"trial_compatible\":%s,\"trial_previous_slot\":%u,\"trial_previous_bytes\":%u,\"trial_previous_sha256\":\"%s\",\"trial_candidate_bytes\":%u,\"trial_candidate_sha256\":\"%s\",\"trial_identity\":\"%s\",\"can_reconcile_serial\":%s,\"serial_reconcile_blocker\":\"%s\",\"running_bytes\":%u,\"running_sha256\":\"%s\"}",
        offline_begin?"true":"false",prepare?"true":"false",
        pair&&smartusb::c3::pc_test_trial(trial)?"TRIAL_PC_ONLY":smartusb::c3::trial_label(trial_load,trial),c3_technical_result,
        sta&&trial_load==smartusb::c3::TrialLoad::VALID&&c3_trial_can_accept(trial)?"true":"false",
        sta&&trial_load==smartusb::c3::TrialLoad::VALID&&c3_trial_can_restore(trial)?"true":"false",
        pair&&trial.compatible()&&smartusb::c3::approved_trial_previous(trial.previous)?"true":"false",
        pair?unsigned(trial.previous.slot):255u,pair?unsigned(trial.previous.length):0u,previous_hash,
        pair?unsigned(trial.candidate.length):0u,candidate_hash,
        trial_load==smartusb::c3::TrialLoad::INVALID?"UNVERIFIED":!pair?"NOT_AVAILABLE":!actual_ok?"UNVERIFIED":mismatch?"MISMATCH":trial.terminal()?"MATCH":"TRIAL",
        serial?"true":"false",serial_blocker?serial_blocker:"NONE",actual_ok?unsigned(actual.length):0u,actual_hash);
    if(n<0||size_t(n)>=sizeof(body)-used+1)return probe_reject(req,"503 Service Unavailable","Firmware status overflow");
    return c3_monitor_status_response(req,body);
#else
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
#endif
}
static esp_err_t probe_ota_enter(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||!probe_ota_auth(req,false))return probe_reject(req,"403 Forbidden","STA administration required");
    using D=smartusb::BootDisposition;using M=smartusb::MaintenanceState;
    if(probe_ota_token[0])return probe_reject(req,"409 Conflict","Maintenance session active");
    const auto d=probe_ota_boot.disposition;const auto state=probe_ota_maintenance.state();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(d!=D::REBOOT_SELECTED&&!c3_trial_terminal_slot())
        return probe_reject(req,"409 Conflict","OTA_TRIAL_OPEN_OR_INVALID");
    // Validate the no-media/retained HOLD route before consuming a prior
    // handback intent. The ordinary PC route retains its original checks.
    if((d==D::READY||d==D::BOOTSTRAP_REQUIRED)&&state==M::HOLD&&!c3_can_resume_ota_hold())
        return probe_reject(req,"409 Conflict","HOLD unavailable; storage or OTA not quiescent");
    if(state==M::IDLE&&!runtime_storage_allowed&&!c3_can_enter_offline_ota())
        return probe_reject(req,"409 Conflict","Offline firmware admission unavailable");
    // Authenticated new session supersedes any previous one-shot handback.
    // Fail closed on an uncertain NVS write; never enter a new HOLD with it.
    if(d!=D::REBOOT_SELECTED&&!smartusb::c3::TrialNvs::consume_handback())
        return probe_reject(req,"503 Service Unavailable","Handback cancellation not confirmed");
#endif
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(state==M::IDLE){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        if(c3_can_enter_offline_ota()){
            const auto facts=probe_ota_facts();
            const bool held=smartusb::InterlockNvs::enter_hold_from_released();
            if(!held||!probe_ota_maintenance.enter(facts,held)){
                ownership.fault();probe_ota_maintenance.fault();
                return probe_reject(req,"503 Service Unavailable","Offline HOLD transition failed");
            }
            // No mount, fake ejection or unmount call: SD was never exposed.
            // Keep CONSULTING and all on-card work unchanged across OTA.
            c3_offline_ota_unavailable=false;
            panel_work=smartusb::PanelWork::RECOVERY;refresh_field_led();
            probe_ota_boot=smartusb::ota_boot_snapshot();
        }else
#endif
        {
        if(d!=D::READY||!runtime_storage_allowed||!runtime_pc_ejected||
           ownership.owner()!=Owner::FIRMWARE||!probe_header(req,"X-OTA-PC-Ejected","yes")||
           !ownership.begin_io())return probe_reject(req,"409 Conflict","Only verified PC consultation can enter HOLD");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        const bool safe=smartusb::archive_test::pc_work_reconciled("/sd");
#else
        const bool safe=smartusb::archive_test::all_work_safe("/sd");
#endif
        ownership.end_io();
        auto facts=probe_ota_facts();facts.unfinished_work=!safe;
        if(!safe||!facts.host_release_verified||!facts.msc_stopped)return probe_reject(req,"409 Conflict","Unresolved PC test work");
        const bool held=smartusb::InterlockNvs::enter_hold_from_released();
        runtime_storage_allowed=false;
        if(!held||!probe_ota_maintenance.enter(facts,held)||!runtime_unmount_for_hold()){
            ownership.fault();probe_ota_maintenance.fault();
            return probe_reject(req,"503 Service Unavailable","HOLD transition failed; physical recovery required");
        }
        panel_work=smartusb::PanelWork::RECOVERY;refresh_field_led();
        probe_ota_boot=smartusb::ota_boot_snapshot();
        }
    }else
#endif
    if(d==D::READY||d==D::BOOTSTRAP_REQUIRED){
        if(!probe_ota_maintenance.resume_hold(probe_ota_facts(),smartusb::InterlockNvs::read()==smartusb::BootInterlock::HOLD))
            return probe_reject(req,"409 Conflict","HOLD unavailable");
    }else if(d!=D::REBOOT_SELECTED||(state!=M::HOLD&&state!=M::COMMITTED))
        return probe_reject(req,"409 Conflict","Boot reconciliation required");
    if(!probe_cookie(req,probe_ota_session)){probe_ota_cancel_active();return probe_reject(req,"403 Forbidden","Session rejected");}
    probe_random_hex(probe_ota_token);
    if(!smartusb::hex_token(probe_ota_token,strlen(probe_ota_token))){
        probe_ota_cancel_active();return probe_reject(req,"503 Service Unavailable","Maintenance entropy unavailable");
    }
    probe_ota_expiry=probe_now()+300000;
    char body[96]{};
    snprintf(body,sizeof(body),"{\"token\":\"%s\"}",probe_ota_token);
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    const auto err=httpd_resp_sendstr(req,body);smartusb::wipe_secret(body,sizeof(body));
    if(err!=ESP_OK)probe_ota_cancel_active();
    return err;
}
static bool probe_ota_length(httpd_req_t *req){
    if(!smartusb::valid_ota_size(req->content_len)||httpd_req_get_hdr_value_len(req,"Transfer-Encoding"))return false;
    char value[16]{};
    if(httpd_req_get_hdr_value_str(req,"Content-Length",value,sizeof(value))!=ESP_OK||!value[0])return false;
    size_t n=0;
    for(const char *p=value;*p;++p){
        if(*p<'0'||*p>'9'||n>smartusb::ota_slot_bytes/10)return false;
        n=n*10+static_cast<unsigned>(*p-'0');
    }
    return n==req->content_len;
}
[[maybe_unused]] static esp_err_t probe_ota_upload(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(!probe_ota_auth(req,true))return probe_reject(req,"403 Forbidden","Maintenance authentication required");
    if(!probe_header(req,"Content-Type","application/octet-stream"))
        return probe_reject(req,"415 Unsupported Media Type","Select a signed BIN");
    if(!probe_ota_length(req))return probe_reject(req,"413 Payload Too Large","Invalid signed image length");
    if(probe_ota_boot.disposition!=smartusb::BootDisposition::READY)
        return probe_reject(req,"409 Conflict","Initial slot not VALID");
    auto *buf=new(std::nothrow) uint8_t[smartusb::ota_chunk_bytes];
    if(!buf)return probe_reject(req,"503 Service Unavailable","Upload buffer unavailable");
    const auto gen=probe_ota_maintenance.generation();const auto start=probe_now();
    bool ok=probe_ota_stage.begin(gen,probe_ota_facts(),req->content_len,start);
    size_t offset=0;uint64_t last=start;
    while(ok&&offset<req->content_len){
        const auto now=probe_now();
        if(!probe_ota_lease_alive()||now-last>=smartusb::ota_idle_ms||now-start>=smartusb::ota_total_ms){ok=false;break;}
        const size_t remaining=req->content_len-offset;
        const size_t wanted=remaining<smartusb::ota_chunk_bytes?remaining:smartusb::ota_chunk_bytes;
        const int n=httpd_req_recv(req,reinterpret_cast<char*>(buf),wanted);
        if(n==HTTPD_SOCK_ERR_TIMEOUT)continue;
        if(n<=0||static_cast<size_t>(n)>wanted){ok=false;break;}
        last=probe_now();
        ok=probe_ota_lease_alive()&&probe_ota_stage.write(gen,probe_ota_facts(),buf,static_cast<size_t>(n),last);
        if(ok)offset+=static_cast<size_t>(n);
    }
    delete[] buf;
    ok=ok&&offset==req->content_len&&probe_ota_lease_alive()&&
        probe_ota_stage.finish(gen,probe_ota_facts(),probe_now());
    if(!ok){probe_ota_cancel_active();return probe_reject(req,"409 Conflict","Upload not verified; HOLD retained");}
    return probe_reply(req,"200 OK","Signed image verified in inactive slot; boot unchanged");
}
static esp_err_t probe_ota_cancel(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||!probe_ota_auth(req,true))return probe_reject(req,"403 Forbidden","Maintenance authentication required");
    using M=smartusb::MaintenanceState;
    const auto state=probe_ota_maintenance.state();
    if(probe_ota_boot.disposition==smartusb::BootDisposition::REBOOT_SELECTED||
        (state!=M::HOLD&&state!=M::VERIFIED))return probe_reject(req,"409 Conflict","Already committed or unavailable");
    probe_ota_cancel_active();
    if(probe_ota_maintenance.state()!=M::HOLD)return probe_reject(req,"503 Service Unavailable","Cancel not confirmed; HOLD retained");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_monitor_note_discard(true,false);
#endif
    return probe_reply(req,"200 OK","Canceled; HOLD retained");
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static bool c3_ota_prepare_backup_boundary(){
        // Previous/rollback images may publish SMB without backup_max_v1.
        // Require reconciliation on return before accepting new closures or
        // publication, but do not alter acquisition or an unconfigured unit.
        smartusb::c3::SmbProfile previous;
        const auto profile_state=c3_setup_store.smb(previous);
        smartusb::wipe_secret(&previous,sizeof(previous));
        smartusb::c3::BackupReceipt receipt;
        const bool legacy_possible=profile_state!=smartusb::c3::LoadState::ABSENT||
            smartusb::c3::ReceiptNvs::read(receipt)!=smartusb::c3::ReceiptState::ABSENT;
        if(legacy_possible&&!smartusb::c3::BoundaryNvs::require_review())
            return false;
    return true;
}
#endif
static esp_err_t probe_ota_reboot(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||!probe_ota_auth(req,true)||!probe_header(req,"X-OTA-Confirm","reboot"))
        return probe_reject(req,"403 Forbidden","Explicit reboot confirmation required");
    using D=smartusb::BootDisposition;
    const auto d=probe_ota_boot.disposition;const auto gen=probe_ota_maintenance.generation();
    bool selected=false;
    if(d==D::BOOTSTRAP_REQUIRED)selected=smartusb::ota_select_bootstrap(probe_ota_maintenance,gen,probe_ota_facts());
    else if(d==D::READY){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        if(!c3_ota_prepare_backup_boundary())
            return probe_reject(req,"503 Service Unavailable","Backup history review record not confirmed; boot unchanged");
#endif
        selected=smartusb::ota_select_update(probe_ota_maintenance,probe_ota_stage,gen,probe_ota_facts());
    }
    else if(d==D::REBOOT_SELECTED)selected=true;
    probe_ota_boot=smartusb::ota_boot_snapshot();
    if(!selected||!smartusb::ota_reboot_allowed(probe_ota_facts()))
        return probe_reject(req,"409 Conflict","Boot selection not confirmed; HOLD retained");
    // A lost response leaves durable expected record and selected slot; no
    // automatic restart or repeated selection. New authenticated lease can retry.
    const auto err=probe_reply(req,"200 OK","Boot selected. Reconnect and authenticate to confirm.");
    if(err==ESP_OK){probe_ota_clear_lease();vTaskDelay(pdMS_TO_TICKS(250));esp_restart();}
    return err;
}
static esp_err_t probe_ota_confirm(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    if(req->content_len||!probe_ota_auth(req,false)||!probe_header(req,"X-OTA-Confirm","confirm"))
        return probe_reject(req,"403 Forbidden","Authenticated STA confirmation required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(probe_ota_boot.disposition==smartusb::BootDisposition::PENDING_UPDATE)
        return probe_reject(req,"409 Conflict","Technical confirmation is owned by local self-test");
#endif
    if(probe_ota_timed_out||!probe_ota_deadline||probe_now()>=probe_ota_deadline)
        return probe_reject(req,"409 Conflict","Confirmation deadline elapsed");
    // Actual TLS/STA reachability, secure store readback, native signed image
    // and HOLD are required. Resource margins remain a physical test gate.
    const bool self_tests=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>=smartusb::ota_chunk_bytes;
    const bool confirmed=smartusb::ota_confirm_running(probe_ota_maintenance,probe_ota_facts(),self_tests,true,probe_ota_deadline);
    probe_ota_boot=smartusb::ota_boot_snapshot();
    if(!confirmed)return probe_reject(req,"409 Conflict","Confirmation not verified; HOLD retained");
    return probe_reply(req,"200 OK","App VALID; HOLD retained");
}
static esp_err_t probe_ota_ack(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||!probe_ota_auth(req,false))
        return probe_reject(req,"403 Forbidden","Explicit reconciliation required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(probe_header(req,"X-OTA-Confirm","reconcile-serial"))
        return probe_reject(req,"409 Conflict","Legacy SHA-only recovery disabled; refresh Firmware page");
    if(probe_header(req,"X-OTA-Confirm","reconcile-known-serial")){
        using namespace smartusb;
        using namespace smartusb::c3;
        TrialRecord old;ExpectedImage actual;
        probe_ota_boot=ota_boot_snapshot();
        if(TrialNvs::read(old)!=TrialLoad::VALID||!c3_read_running_identity(actual))
            return probe_reject(req,"409 Conflict","Serial identity or trial record unavailable; HOLD retained");
        if(const char *blocker=c3_serial_reconcile_blocker(old,actual))
            return probe_reject(req,"409 Conflict",blocker);
        char hash[65]{};constexpr char digits[]="0123456789abcdef";
        for(unsigned i=0;i<32;++i){hash[2*i]=digits[actual.sha256[i]>>4];hash[2*i+1]=digits[actual.sha256[i]&15];}
        if(!probe_header(req,"X-OTA-Image-SHA256",hash))
            return probe_reject(req,"409 Conflict","Running image changed; reload firmware status");
        if(!TrialNvs::reconcile_serial(old,actual))
            return probe_reject(req,"503 Service Unavailable","Serial record commit/readback not confirmed; HOLD retained");
        return probe_reply(req,"200 OK","Serial image reconciled; HOLD retained; no rollback compatibility");
    }
#endif
    if(!probe_header(req,"X-OTA-Confirm","ack"))
        return probe_reject(req,"403 Forbidden","Explicit reconciliation required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const auto prior=probe_ota_boot.disposition;
#endif
    if(probe_ota_token[0]||!smartusb::ota_acknowledge(probe_ota_maintenance,probe_ota_facts()))
        return probe_reject(req,"409 Conflict","Reconciliation unavailable");
    probe_ota_boot=smartusb::ota_boot_snapshot();probe_ota_timed_out=false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_monitor_note_ack(prior);
#endif
    return probe_reply(req,"200 OK","Expected record reconciled; USB remains disabled");
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static esp_err_t c3_ota_accept(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||httpd_req_get_hdr_value_len(req,"Transfer-Encoding")||!probe_ota_auth(req,false))
        return probe_reject(req,"403 Forbidden","STA administration required");
    using namespace smartusb::c3;
    TrialRecord r;
    if(TrialNvs::read(r)!=TrialLoad::VALID||!c3_trial_can_accept(r)||
       !c3_trial_exact_running(r.candidate))
        return probe_reject(req,"409 Conflict","Trial or candidate not verified");
    const bool compatible=r.compatible()&&approved_trial_previous(r.previous);
    // A bridge with no tested predecessor must not masquerade as a full
    // functional trial. This exceptional decision expressly relinquishes rollback.
    if(!probe_header(req,"X-OTA-Confirm",compatible?"accept":"accept-no-rollback"))
        return probe_reject(req,"403 Forbidden","Explicit trial decision required");
    r.state=TrialState::ACCEPTED;
    if(!TrialNvs::save(r))return probe_reject(req,"503 Service Unavailable","Trial decision not confirmed");
    return probe_reply(req,"200 OK","Firmware accepted; no storage or reboot action performed");
}
static esp_err_t c3_ota_restore(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||httpd_req_get_hdr_value_len(req,"Transfer-Encoding")||
       !probe_ota_auth(req,false)||!probe_header(req,"X-OTA-Confirm","restore"))
        return probe_reject(req,"403 Forbidden","Explicit STA administration required");
    using namespace smartusb::c3;using M=smartusb::MaintenanceState;
    TrialRecord r;
    if(TrialNvs::read(r)!=TrialLoad::VALID||!c3_trial_can_restore(r)||
       !c3_trial_exact_running(r.candidate)||!smartusb::ota_trial_image_verified(r.previous))
        return probe_reject(req,"409 Conflict","Previous firmware or compatibility not verified");
    if(probe_ota_maintenance.state()==M::IDLE){
        if(!probe_header(req,"X-OTA-PC-Ejected","yes")||!ownership.begin_io())
            return probe_reject(req,"409 Conflict","Verified disposable PC consultation required");
        const bool safe=smartusb::archive_test::pc_work_reconciled("/sd");
        ownership.end_io();
        auto facts=probe_ota_facts();facts.unfinished_work=!safe;
        if(!safe||!facts.host_release_verified||!facts.msc_stopped)
            return probe_reject(req,"409 Conflict","Unresolved PC test work");
        const bool held=smartusb::InterlockNvs::enter_hold_from_released();
        runtime_storage_allowed=false;
        if(!held||!probe_ota_maintenance.enter(facts,held)||!runtime_unmount_for_hold()){
            ownership.fault();probe_ota_maintenance.fault();
            return probe_reject(req,"503 Service Unavailable","HOLD transition failed");
        }
        panel_work=smartusb::PanelWork::RECOVERY;refresh_field_led();
    }
    if(!smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read())||
       !smartusb::ota_select_trial_restore(probe_ota_maintenance,probe_ota_facts())){
        probe_ota_boot=smartusb::ota_boot_snapshot();
        return probe_reject(req,"409 Conflict","Restore selection not verified; HOLD retained");
    }
    probe_ota_boot=smartusb::ota_boot_snapshot();
    if(!smartusb::ota_reboot_allowed(probe_ota_facts()))
        return probe_reject(req,"409 Conflict","Restore reboot not verified; HOLD retained");
    const auto err=probe_reply(req,"200 OK","Previous slot selected; reconnect after reboot to verify");
    if(err==ESP_OK){vTaskDelay(pdMS_TO_TICKS(250));esp_restart();}
    return err;
}
#endif
#ifdef SMARTUSB_STORAGE_COORDINATOR
static esp_err_t probe_ota_release(httpd_req_t *req){
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||!probe_ota_auth(req,false))
        return probe_reject(req,"403 Forbidden","Explicit release confirmation required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const bool pc_trial=c3_trial_pc_only();
    if(!probe_header(req,"X-OTA-Confirm",pc_trial?"release-test":"release"))
#else
    if(!probe_header(req,"X-OTA-Confirm","release"))
#endif
        return probe_reject(req,"403 Forbidden","Explicit release confirmation required");
    using M=smartusb::MaintenanceState;using D=smartusb::BootDisposition;
    const auto facts=probe_ota_facts();
    smartusb::ExpectedImage expected;
    if(probe_ota_token[0]||probe_ota_stage.verified()||probe_ota_maintenance.state()!=M::HOLD||
       smartusb::ota_boot_snapshot().disposition!=D::READY||
       smartusb::ExpectedImageNvs::read(expected)!=smartusb::ExpectedState::ABSENT||
       facts.owner!=Owner::NONE||facts.busy||facts.fault||!facts.host_release_verified||
       !facts.msc_stopped||!facts.fat_unmounted)
        return probe_reject(req,"409 Conflict","Unreconciled maintenance or storage state");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!c3_trial_release_verified())
        return probe_reject(req,"409 Conflict","OTA_TRIAL_OPEN_OR_INVALID; HOLD retained");
    if((pc_trial&&!probe_header(req,"X-OTA-PC-Ejected","yes"))||
       !smartusb::c3::storage_boot_allowed(smartusb::c3::StorageGuardNvs::read()))
        return probe_reject(req,"409 Conflict","Clean guard and restricted trial authorization required");
    {
        smartusb::c3::fat32::ProbeResult probe{};
        const bool audited=c3_inspect_offline(false,probe);
        if(audited&&probe.work_pending&&!c3_retain_offline_work_guard())
            return probe_reject(req,"503 Service Unavailable","Offline work guard not confirmed; HOLD retained");
        if(!audited||probe.work_pending||(pc_trial&&!probe.pc_marker))
            return probe_reject(req,"409 Conflict","SD unavailable or work unresolved; HOLD retained");
    }
    // Explicit release replaces the automatic decision before changing HOLD.
    if(!smartusb::c3::TrialNvs::consume_handback())
        return probe_reject(req,"503 Service Unavailable","Handback cancellation not confirmed");
#endif
    const bool durable=smartusb::InterlockNvs::release_from_hold();
    if(!durable||!probe_ota_maintenance.release(facts,true,durable)){
        probe_ota_maintenance.fault();ownership.fault();
        return probe_reject(req,"503 Service Unavailable","Durable release not confirmed");
    }
    if(!runtime_start_released_storage()){
        probe_ota_maintenance.fault();probe_ota_boot=smartusb::ota_boot_snapshot();
        return probe_reject(req,"503 Service Unavailable","USB startup failed; no automatic recovery");
    }
    probe_ota_boot=smartusb::ota_boot_snapshot();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_monitor_note_release();
#endif
    return probe_reply(req,"200 OK","MSC available; verify acquisition on the connected host");
}
#endif
static void probe_ota_deadline_task(void *){
    vTaskDelay(pdMS_TO_TICKS(120000));
    {
        ProbeOtaLock lock(portMAX_DELAY);
        if(lock&&probe_ota_boot.observed.running_state==smartusb::NativeOtaState::PENDING_VERIFY){
            probe_ota_timed_out=true;
            smartusb::ota_rollback_pending(probe_ota_maintenance,probe_ota_facts());
            probe_ota_boot=smartusb::ota_boot_snapshot();
            ESP_LOGE(TAG,"OTA confirmation timed out; rollback unavailable or failed; HOLD retained");
        }
    }
    vTaskDelete(nullptr);
}
static bool probe_ota_boot_init(const smartusb::OtaBootSnapshot &snapshot,smartusb::BootInterlock record){
    probe_ota_boot=snapshot;
    const bool pending=snapshot.observed.running_state==smartusb::NativeOtaState::PENDING_VERIFY;
    probe_ota_maintenance=smartusb::Maintenance(true,record,pending);
    if(snapshot.disposition==smartusb::BootDisposition::ERROR||ownership.failed())probe_ota_maintenance.fault();
    probe_ota_mutex=xSemaphoreCreateMutex();
    if(!probe_ota_mutex){
        if(pending)smartusb::ota_rollback_pending(probe_ota_maintenance,probe_ota_facts());
        return false;
    }
    if(pending){
        probe_ota_deadline=probe_now()+120000;
        if(xTaskCreate(probe_ota_deadline_task,"ota_confirm",8192,nullptr,5,nullptr)!=pdPASS){
            smartusb::ota_rollback_pending(probe_ota_maintenance,probe_ota_facts());return false;
        }
    }
    return true;
}
