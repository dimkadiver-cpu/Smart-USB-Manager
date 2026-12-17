#include "ota_boot.hpp"
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#include <algorithm>
#include <cstring>
#include "esp_timer.h"
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_initial_ota.hpp"
#include "c3_ota_trial_nvs.hpp"
#include "c3_ota_trial_compat.hpp"
#include "esp_rom_crc.h"
#endif
namespace smartusb {
namespace {
bool held(const MaintenanceFacts &f){
    return InterlockNvs::read()==BootInterlock::HOLD&&f.owner==Owner::NONE&&
        !f.busy&&!f.fault&&!f.unfinished_work&&f.host_release_verified&&f.msc_stopped&&f.fat_unmounted;
}
NativeOtaState native_state(const esp_partition_t *p){
    if(ota_slot_index(p)>1)return NativeOtaState::UNKNOWN;
    esp_ota_img_states_t state{};
    const auto err=esp_ota_get_state_partition(p,&state);
    if(err==ESP_ERR_NOT_FOUND)return NativeOtaState::ABSENT;
    if(err!=ESP_OK)return NativeOtaState::UNKNOWN;
    switch(state){
        case ESP_OTA_IMG_NEW:return NativeOtaState::NEW;
        case ESP_OTA_IMG_PENDING_VERIFY:return NativeOtaState::PENDING_VERIFY;
        case ESP_OTA_IMG_VALID:return NativeOtaState::VALID;
        case ESP_OTA_IMG_INVALID:return NativeOtaState::INVALID;
        case ESP_OTA_IMG_ABORTED:return NativeOtaState::ABORTED;
        default:return NativeOtaState::UNKNOWN;
    }
}
ExpectedImage expected_from(const VerifiedOtaImage &v,ExpectedKind kind){
    ExpectedImage e;e.kind=kind;e.slot=v.slot;e.length=static_cast<uint32_t>(v.length);
    std::copy_n(v.sha256,32,e.sha256.begin());return e;
}
bool matches(const ExpectedImage &e,const VerifiedOtaImage &v){
    return e.slot==v.slot&&e.length==v.length&&std::memcmp(e.sha256.data(),v.sha256,32)==0;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
bool trial_matches_partition(const ExpectedImage &e){
    VerifiedOtaImage image;
    const auto *partition=ota_partition(e.slot);
    return native_state(partition)==NativeOtaState::VALID&&
        ota_inspect_image(partition,e.length,image)&&matches(e,image);
}
bool prepare_trial(const ExpectedImage &candidate,bool incoming_pending_verified=false){
    using namespace c3;
    if(candidate.kind!=ExpectedKind::UPDATE||candidate.slot>1)return false;
    VerifiedOtaImage prior;
    const auto *previous=ota_partition(1-candidate.slot);
    if(native_state(previous)!=NativeOtaState::VALID||!ota_inspect_image(previous,0,prior))return false;
    TrialRecord next;next.previous=expected_from(prior,ExpectedKind::UPDATE);next.candidate=candidate;
    TrialRecord old;const auto load=TrialNvs::read(old);
    if(load==TrialLoad::VALID&&superseded_legacy_prepare(old,next,incoming_pending_verified)){
        // The fresh native PENDING snapshot verifies the new candidate
        // occupying the old target. First close the obsolete intent. A cut
        // here leaves ABORTED bound to the exact predecessor, not a bypass.
        old.state=TrialState::ABORTED;
        if(!TrialNvs::save(old))return false;
    }
    return TrialNvs::save(next);
}
bool reconcile_trial_terminal(const OtaBootSnapshot &s){
    using namespace c3;
    if(s.expected.kind!=ExpectedKind::UPDATE)return true;
    TrialRecord r;const auto load=TrialNvs::read(r);
    // Native rollback before the incoming legacy update created a record.
    if(load==TrialLoad::ABSENT)return s.disposition!=BootDisposition::CONFIRMED;
    if(load!=TrialLoad::VALID)return false;
    // Manual restore uses the existing expected-image record, but targets
    // the exact previous slot. Reconcile before clearing expected_v1.
    if(r.previous==s.expected&&(r.state==TrialState::RESTORE_REQUESTED||
       r.state==TrialState::RESTORED||r.state==TrialState::RESTORE_FAILED)){
        if(s.disposition==BootDisposition::CONFIRMED){
            if(s.observed.running!=r.previous.slot||!trial_matches_partition(r.previous))return false;
            if(r.state==TrialState::RESTORED)return true;
            if(r.state!=TrialState::RESTORE_REQUESTED)return false;
            r.state=TrialState::RESTORED;
        }else{
            if(s.observed.running!=r.candidate.slot||s.observed.selected!=r.candidate.slot||
               !trial_matches_partition(r.candidate))return false;
            if(r.state==TrialState::RESTORE_FAILED)return true;
            if(r.state!=TrialState::RESTORE_REQUESTED)return false;
            r.state=TrialState::RESTORE_FAILED;
        }
        return TrialNvs::save(r);
    }
    if(!(r.candidate==s.expected)){
        return s.disposition!=BootDisposition::CONFIRMED&&r.terminal()&&
            s.observed.running==r.terminal_image().slot&&s.observed.selected==s.observed.running&&
            trial_matches_partition(r.terminal_image());
    }
    if(s.disposition==BootDisposition::CONFIRMED){
        if(!trial_matches_partition(r.candidate)||!trial_matches_partition(r.previous))return false;
        if(r.state==TrialState::OPEN||r.compatible())return true;
        if(r.state!=TrialState::PREPARED)return false;
        r.state=approved_trial_previous(r.previous)?TrialState::OPEN_COMPATIBLE:TrialState::OPEN;
    }else{
        if(s.observed.running!=r.previous.slot||s.observed.selected!=r.previous.slot||
           !trial_matches_partition(r.previous))return false;
        if(r.state==TrialState::ABORTED||r.state==TrialState::ABORTED_HAND_BACK)return true;
        if(r.state!=TrialState::PREPARED)return false;
        // Only previously admitted predecessor identity can arm handback.
        ExpectedImage known;
        r.state=CurrentImageNvs::read(known)==ExpectedState::VALID&&known==r.previous?
            TrialState::ABORTED_HAND_BACK:TrialState::ABORTED;
    }
    return TrialNvs::save(r);
}
#endif
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
bool c3_first_migration_ready(){
    const auto *running=esp_ota_get_running_partition();
    const auto *selected=esp_ota_get_boot_partition();
    const auto *data=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,nullptr);
    ExpectedImage expected;
    if(ota_slot_index(running)!=0||ota_slot_index(selected)!=0||
       !ota_signed_contract(running)||!data||data->address!=0x610000||data->size!=0x2000||
       ExpectedImageNvs::read(expected)!=ExpectedState::ABSENT)return false;
    uint8_t first[32]{},second[32]{};
    if(esp_partition_read(data,0,first,sizeof(first))!=ESP_OK||
       esp_partition_read(data,0x1000,second,sizeof(second))!=ESP_OK)return false;
    esp_ota_img_states_t state{};
    const auto err=esp_ota_get_state_partition(running,&state);
    return c3::initial_ota_layout(first,second,err==ESP_ERR_NOT_FOUND,
        err==ESP_OK&&state==ESP_OTA_IMG_VALID,esp_rom_crc32_le(UINT32_MAX,first,4));
}
#endif
OtaBootSnapshot ota_boot_snapshot(){
    OtaBootSnapshot s;
    const auto interlock=InterlockNvs::read();
#ifdef SMARTUSB_STORAGE_COORDINATOR
    if(interlock!=BootInterlock::HOLD&&interlock!=BootInterlock::RELEASED)return s;
#else
    if(interlock!=BootInterlock::HOLD)return s;
#endif
    const auto *running=esp_ota_get_running_partition();
    const auto *boot=esp_ota_get_boot_partition();
    s.observed.running=ota_slot_index(running);s.observed.selected=ota_slot_index(boot);
    s.observed.running_state=native_state(running);
    s.observed.running_contract=ota_signed_contract(running);
    s.record_state=ExpectedImageNvs::read(s.expected);
    if(s.record_state==ExpectedState::VALID){
        const auto *target=ota_partition(s.expected.slot);
        s.observed.expected_state=native_state(target);
        if(s.expected.slot==s.observed.running||s.expected.slot==s.observed.selected){
            VerifiedOtaImage image;
            s.observed.expected_matches=ota_inspect_image(target,s.expected.length,image)&&matches(s.expected,image);
        }
        if(s.observed.running_state==NativeOtaState::PENDING_VERIFY&&s.expected.kind==ExpectedKind::UPDATE)
            s.observed.rollback_possible=esp_ota_check_rollback_is_possible();
    }
    s.disposition=reconcile_boot(s.record_state,s.expected,s.observed);
    if(interlock==BootInterlock::RELEASED&&s.disposition!=BootDisposition::READY)
        s.disposition=BootDisposition::ERROR;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(interlock==BootInterlock::RELEASED){
        c3::TrialRecord trial;const auto load=c3::TrialNvs::read(trial);
        if(!c3::trial_storage_slot(load,trial,s.observed.running,c3::pc_test_trial(trial))||
           (load==c3::TrialLoad::VALID&&trial.compatible()&&!c3::approved_trial_previous(trial.previous)))
            s.disposition=BootDisposition::ERROR;
    }
#endif
    return s;
}
bool ota_select_bootstrap(Maintenance &maintenance,uint32_t token,const MaintenanceFacts &facts){
    if(!held(facts)||!token||maintenance.generation()!=token||maintenance.state()!=MaintenanceState::HOLD||
       ota_boot_snapshot().disposition!=BootDisposition::BOOTSTRAP_REQUIRED)return false;
    const auto *running=esp_ota_get_running_partition();
    VerifiedOtaImage image;
    if(!ota_inspect_image(running,0,image)||image.slot!=0)return false;
    const auto expected=expected_from(image,ExpectedKind::BOOTSTRAP);
    const bool persisted=ExpectedImageNvs::write_new(expected);
    const bool selected=persisted&&esp_ota_set_boot_partition(running)==ESP_OK;
    return maintenance.bootstrap_commit(token,facts,persisted,selected);
}
bool ota_select_update(Maintenance &maintenance,const OtaStage &stage,uint32_t token,const MaintenanceFacts &facts){
    if(!held(facts)||!token||maintenance.generation()!=token||maintenance.state()!=MaintenanceState::VERIFIED||
       ota_boot_snapshot().disposition!=BootDisposition::READY)return false;
    const auto *v=stage.verified();
    if(!v||v->slot==ota_slot_index(esp_ota_get_running_partition()))return false;
    const auto expected=expected_from(*v,ExpectedKind::UPDATE);
    const auto *target=ota_partition(v->slot);
    VerifiedOtaImage current;
    if(!ota_inspect_image(target,v->length,current)||!matches(expected,current)){maintenance.fault();return false;}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Record the exact pair before selecting. A cut leaves HOLD and bars
    // further staging, including a cut before expected_v1 is committed.
    if(!prepare_trial(expected)){maintenance.fault();return false;}
#endif
    const bool persisted=ExpectedImageNvs::write_new(expected);
    const bool selected=persisted&&esp_ota_set_boot_partition(target)==ESP_OK;
    return maintenance.commit(token,facts,persisted,selected);
}
bool ota_confirm_running(Maintenance &maintenance,const MaintenanceFacts &facts,bool self_tests_ok,bool technical_authorized,uint64_t deadline_ms){
    if(!held(facts)||!self_tests_ok||!technical_authorized||maintenance.state()!=MaintenanceState::PENDING_VERIFY)return false;
    const auto snapshot=ota_boot_snapshot();const auto d=snapshot.disposition;
    if(d!=BootDisposition::PENDING_BOOTSTRAP&&d!=BootDisposition::PENDING_UPDATE)return false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Capture an incoming update selected by a legacy firmware as well.
    if(d==BootDisposition::PENDING_UPDATE){
        c3::TrialRecord trial;const auto load=c3::TrialNvs::read(trial);
        if(load==c3::TrialLoad::VALID&&trial.state==c3::TrialState::RESTORE_REQUESTED){
            if(!(trial.previous==snapshot.expected)||!trial_matches_partition(trial.candidate))return false;
        }else if(!prepare_trial(snapshot.expected,true))return false;
    }
#endif
    if(static_cast<uint64_t>(esp_timer_get_time()/1000)>=deadline_ms)return false;
    const bool native_ok=esp_ota_mark_app_valid_cancel_rollback()==ESP_OK&&
        ota_boot_snapshot().disposition==BootDisposition::CONFIRMED;
    return maintenance.confirm(true,true,native_ok);
}
bool ota_acknowledge(Maintenance &maintenance,const MaintenanceFacts &facts){
    if(!held(facts)||(maintenance.state()!=MaintenanceState::HOLD&&maintenance.state()!=MaintenanceState::VALID&&
       maintenance.state()!=MaintenanceState::ROLLED_BACK))return false;
    const auto s=ota_boot_snapshot();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Explicit recovery of the cut between trial PREPARED and expected_v1.
    // No target was selected: previous must still be running, selected,
    // native VALID, and match the stored signed image digest.
    if(s.record_state==ExpectedState::ABSENT&&s.disposition==BootDisposition::READY){
        c3::TrialRecord r;
        if(c3::TrialNvs::read(r)!=c3::TrialLoad::VALID)return false;
        if(r.state==c3::TrialState::PREPARED){
            if(s.observed.running!=r.previous.slot||s.observed.selected!=r.previous.slot||
               !trial_matches_partition(r.previous))return false;
            r.state=c3::TrialState::ABORTED;
        }else if(r.state==c3::TrialState::RESTORE_REQUESTED){
            if(s.observed.running!=r.candidate.slot||s.observed.selected!=r.candidate.slot||
               !trial_matches_partition(r.candidate))return false;
            r.state=c3::approved_trial_previous(r.previous)&&trial_matches_partition(r.previous)?
                c3::TrialState::OPEN_COMPATIBLE:c3::TrialState::RESTORE_FAILED;
        }else return false;
        if(!c3::TrialNvs::save(r)){maintenance.fault();return false;}
        return maintenance.retain_hold_after_terminal(facts,true,true);
    }
#endif
    if(s.record_state!=ExpectedState::VALID||
       (s.disposition!=BootDisposition::CONFIRMED&&s.disposition!=BootDisposition::ROLLED_BACK&&
        s.disposition!=BootDisposition::INTERRUPTED))return false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!reconcile_trial_terminal(s)){maintenance.fault();return false;}
    // SPEC09: persist the exact confirmed OTA identity before erasing intent.
    // Repeated ACK after a power cut is safe: the trial transition and
    // CurrentImageNvs write are idempotent. No serial trust is inferred.
    if(s.disposition==BootDisposition::CONFIRMED&&s.expected.kind==ExpectedKind::UPDATE){
        if(!s.observed.expected_matches||s.observed.running_state!=NativeOtaState::VALID||
           s.observed.running!=s.expected.slot||s.observed.selected!=s.expected.slot||
           !c3::CurrentImageNvs::save_verified(s.expected)){
            maintenance.fault();return false;
        }
    }
#endif
    if(!ExpectedImageNvs::erase_matching(s.expected)){maintenance.fault();return false;}
    if(!maintenance.retain_hold_after_terminal(facts,InterlockNvs::read()==BootInterlock::HOLD,true)){
        maintenance.fault();return false;
    }
    return true;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
bool ota_trial_image_verified(const ExpectedImage &image){return trial_matches_partition(image);}
bool ota_select_trial_restore(Maintenance &maintenance,const MaintenanceFacts &facts){
    using namespace c3;
    if(!held(facts)||maintenance.state()!=MaintenanceState::HOLD)return false;
    const auto s=ota_boot_snapshot();
    TrialRecord r;
    if(s.disposition!=BootDisposition::READY||s.record_state!=ExpectedState::ABSENT||
       TrialNvs::read(r)!=TrialLoad::VALID||!r.compatible()||
       !approved_trial_previous(r.previous)||s.observed.running!=r.candidate.slot||
       s.observed.selected!=r.candidate.slot||!trial_matches_partition(r.candidate)||
       !trial_matches_partition(r.previous))return false;
    r.state=TrialState::RESTORE_REQUESTED;
    if(!TrialNvs::save(r)||!ExpectedImageNvs::write_new(r.previous)||
       esp_ota_set_boot_partition(ota_partition(r.previous.slot))!=ESP_OK||
       ota_boot_snapshot().disposition!=BootDisposition::REBOOT_SELECTED){
        maintenance.fault();return false;
    }
    return true;
}
#endif
bool ota_reboot_allowed(const MaintenanceFacts &facts){
    return held(facts)&&ota_boot_snapshot().disposition==BootDisposition::REBOOT_SELECTED;
}
bool ota_rollback_pending(Maintenance &maintenance,const MaintenanceFacts &facts){
    if(!held(facts)||native_state(esp_ota_get_running_partition())!=NativeOtaState::PENDING_VERIFY||
       !esp_ota_check_rollback_is_possible()){maintenance.fault();return false;}
    // A successful call does not return. Do not retry a failing rollback.
    esp_ota_mark_app_invalid_rollback_and_reboot();
    maintenance.fault();return false;
}
}
#endif
