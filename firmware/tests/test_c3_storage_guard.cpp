#include "c3_storage_boot_policy.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
using namespace smartusb::c3;
using A=StorageBootAction;
using R=RecoveryAction;

static void test_boot_matrix(){
    const BootInterlock interlocks[]={BootInterlock::ABSENT,BootInterlock::RELEASED,BootInterlock::HOLD,BootInterlock::INVALID};
    const StorageGuard guards[]={StorageGuard::ABSENT,StorageGuard::CLEAN,StorageGuard::CONSULTING,StorageGuard::INVALID};
    const BootDisposition otas[]={BootDisposition::ERROR,BootDisposition::BOOTSTRAP_REQUIRED,
        BootDisposition::READY,BootDisposition::REBOOT_SELECTED,BootDisposition::PENDING_BOOTSTRAP,
        BootDisposition::PENDING_UPDATE,BootDisposition::CONFIRMED,BootDisposition::ROLLED_BACK,BootDisposition::INTERRUPTED};
    unsigned cases=0;
    for(auto interlock:interlocks)for(auto guard:guards)for(auto ota:otas)
        for(unsigned bits=0;bits<8;++bits){
            const StorageBootFacts f{interlock,guard,ota,bool(bits&1),bool(bits&2),bool(bits&4)};
            const bool common=interlock==BootInterlock::RELEASED&&ota==BootDisposition::READY&&f.commissioned;
            const auto result=storage_boot_action(f);
            assert(!may_finish_unmounted_checkpoint(f,false));
            assert(may_finish_unmounted_checkpoint(f,true)==(result==A::INSPECT_INTERRUPTED));
            assert(retain_released_interlock(f)==(common&&
                ((guard==StorageGuard::CLEAN&&f.acquisition_card_admitted)||
                 (guard==StorageGuard::CONSULTING&&f.recovery_identity_available))));
            assert((result==A::START_ACQUISITION)==(common&&guard==StorageGuard::CLEAN&&f.acquisition_card_admitted));
            assert((result==A::INSPECT_INTERRUPTED)==(common&&guard==StorageGuard::CONSULTING&&f.recovery_identity_available));
            ++cases;
        }
    assert(cases==1152);
    assert(storage_boot_action({})==A::BLOCK_RECORD);
    assert(storage_boot_action({BootInterlock::HOLD,StorageGuard::CONSULTING,BootDisposition::READY,true,true,true})==A::BLOCK_HOLD);
    assert(storage_boot_action({BootInterlock::RELEASED,StorageGuard::CLEAN,BootDisposition::PENDING_UPDATE,true,true,true})==A::BLOCK_OTA);
    assert(storage_boot_action({BootInterlock::RELEASED,StorageGuard::CLEAN,BootDisposition::READY,false,true,true})==A::BLOCK_COMMISSIONING);
    assert(storage_boot_action({BootInterlock::RELEASED,StorageGuard::CONSULTING,BootDisposition::READY,true,true,false})==A::BLOCK_IDENTITY);
}

static void test_recovery_matrix(){
    const StorageBootFacts before{BootInterlock::RELEASED,StorageGuard::CONSULTING,BootDisposition::READY,true,false,true};
    const StorageBootFacts after{BootInterlock::RELEASED,StorageGuard::CLEAN,BootDisposition::READY,true,true,true};
    const RecoveryWork works[]={RecoveryWork::UNKNOWN,RecoveryWork::NO_PENDING,RecoveryWork::READY,
        RecoveryWork::DONE,RecoveryWork::CLEANUP,RecoveryWork::AMBIGUOUS};
    for(auto work:works)for(unsigned bits=0;bits<16;++bits){
        const RecoveryInspection i{bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8),work};
        const auto expected=bits!=15?R::BLOCK:work==RecoveryWork::NO_PENDING?R::VERIFY_NO_WORK:
            (work==RecoveryWork::READY||work==RecoveryWork::DONE||work==RecoveryWork::CLEANUP)?R::RECONCILE:R::BLOCK;
        assert(storage_recovery_action(before,i)==expected);
        for(unsigned done=0;done<64;++done){
            const RecoveryCompletion c{bool(done&1),bool(done&2),bool(done&4),bool(done&8),bool(done&16),bool(done&32)};
            assert(recovery_may_start_acquisition(before,i,c,after)==(expected!=R::BLOCK&&done==63));
        }
    }
    const RecoveryInspection i{true,true,true,true,RecoveryWork::READY};
    const RecoveryCompletion c{true,true,true,true,true,true};
    auto changed=before;changed.interlock=BootInterlock::HOLD;
    assert(storage_recovery_action(changed,i)==R::BLOCK);
    changed=after;changed.interlock=BootInterlock::HOLD;
    assert(!recovery_may_start_acquisition(before,i,c,changed));
    changed=after;changed.guard=StorageGuard::CONSULTING;
    assert(!recovery_may_start_acquisition(before,i,c,changed));
    changed=after;changed.ota=BootDisposition::ROLLED_BACK;
    assert(!recovery_may_start_acquisition(before,i,c,changed));
    changed=after;changed.acquisition_card_admitted=false;
    assert(!recovery_may_start_acquisition(before,i,c,changed));
    changed=after;changed.commissioned=false;
    assert(!recovery_may_start_acquisition(before,i,c,changed));
    // Legacy rollback sees the unchanged guard encoding and still blocks MSC
    // during consultation. It cannot inherit a new recovery permission.
    assert(!storage_boot_allowed(StorageGuard::CONSULTING));
}

static void offline_ota_matrix(){
    OfflineOtaFacts f;
    assert(!offline_ota_entry(f));
    f.interlock=BootInterlock::RELEASED;f.guard=StorageGuard::CLEAN;f.ota=BootDisposition::READY;
    f.expected_absent=f.terminal_trial=f.stage_idle=true;
    f.storage_unavailable=f.controller_quiescent=f.host_never_exposed=true;
    f.owner_none=f.msc_absent=f.fat_unmounted=f.no_known_work=true;
    assert(offline_ota_entry(f)&&offline_network_recovery(f));
    // Network commissioning without SD must not depend on trial identity,
    // but that identity remains mandatory for actual OTA admission.
    auto identity_unknown=f;identity_unknown.terminal_trial=false;
    assert(offline_network_recovery(identity_unknown)&&!offline_ota_entry(identity_unknown));
    for(auto member:{&OfflineOtaFacts::expected_absent,&OfflineOtaFacts::terminal_trial,
                     &OfflineOtaFacts::stage_idle,&OfflineOtaFacts::storage_unavailable,
                     &OfflineOtaFacts::controller_quiescent,&OfflineOtaFacts::host_never_exposed,
                     &OfflineOtaFacts::owner_none,&OfflineOtaFacts::msc_absent,
                     &OfflineOtaFacts::fat_unmounted,&OfflineOtaFacts::no_known_work}){
        auto bad=f;bad.*member=false;assert(!offline_ota_entry(bad));
        if(member!=&OfflineOtaFacts::terminal_trial)assert(!offline_network_recovery(bad));
    }
    for(auto member:{&OfflineOtaFacts::busy,&OfflineOtaFacts::fault,&OfflineOtaFacts::storage_allowed}){
        auto bad=f;bad.*member=true;assert(!offline_ota_entry(bad)&&!offline_network_recovery(bad));
    }
    for(auto guard:{StorageGuard::ABSENT,StorageGuard::INVALID}){
        auto bad=f;bad.guard=guard;assert(!offline_ota_entry(bad)&&!offline_network_recovery(bad));
    }
    // Offline transactions with a durable CONSULTING guard can survive OTA,
    // but no combination of the firmware facts authorizes acquisition.
    auto pending=f;pending.guard=StorageGuard::CONSULTING;
    pending.no_known_work=false;pending.storage_unavailable=false;
    assert(offline_pending_work(pending)&&offline_ota_entry(pending));
    assert(!storage_boot_allowed(pending.guard));
    for(auto member:{&OfflineOtaFacts::expected_absent,&OfflineOtaFacts::stage_idle,
                     &OfflineOtaFacts::controller_quiescent,&OfflineOtaFacts::host_never_exposed,
                     &OfflineOtaFacts::owner_none,&OfflineOtaFacts::msc_absent,&OfflineOtaFacts::fat_unmounted}){
        auto x=pending;x.*member=false;
        assert(!offline_pending_work(x)&&!offline_ota_entry(x)&&!offline_network_recovery(x));
    }
    for(auto member:{&OfflineOtaFacts::busy,&OfflineOtaFacts::fault,&OfflineOtaFacts::storage_allowed}){
        auto x=pending;x.*member=true;assert(!offline_ota_entry(x)&&!offline_network_recovery(x));
    }
    auto x=pending;x.terminal_trial=false;
    assert(offline_network_recovery(x)&&!offline_ota_entry(x));
    x=pending;x.guard=StorageGuard::CLEAN;assert(!offline_ota_entry(x));
    x=pending;x.interlock=BootInterlock::HOLD;assert(!offline_ota_entry(x));
    x=pending;x.ota=BootDisposition::PENDING_UPDATE;assert(!offline_ota_entry(x));
    auto bad=f;bad.interlock=BootInterlock::HOLD;assert(!offline_ota_entry(bad));
    bad=f;bad.ota=BootDisposition::PENDING_UPDATE;assert(!offline_ota_entry(bad));
    // No card: failed audit with positive host deinit and no observed work
    // admits only firmware/network, never storage. No deinit = fail closed.
    for(unsigned bits=0;bits<32;++bits)
        assert(offline_media_unavailable(bits&1,bits&2,bits&4,bits&8,bits&16)==(bits==10));
    // After OTA or a power cut, HOLD needs no SD audit or mount to resume.
    MaintenanceFacts held;held.host_release_verified=held.msc_stopped=held.fat_unmounted=true;
    assert(offline_hold_resume(held,BootInterlock::HOLD,BootDisposition::READY,true,true,false));
    assert(offline_hold_resume(held,BootInterlock::HOLD,BootDisposition::BOOTSTRAP_REQUIRED,true,true,false));
    for(auto member:{&MaintenanceFacts::host_release_verified,&MaintenanceFacts::msc_stopped,&MaintenanceFacts::fat_unmounted}){
        auto x=held;x.*member=false;
        assert(!offline_hold_resume(x,BootInterlock::HOLD,BootDisposition::READY,true,true,false));
    }
    for(auto member:{&MaintenanceFacts::busy,&MaintenanceFacts::fault,&MaintenanceFacts::unfinished_work}){
        auto x=held;x.*member=true;
        assert(!offline_hold_resume(x,BootInterlock::HOLD,BootDisposition::READY,true,true,false));
    }
    for(auto owner:{Owner::USB_HOST,Owner::FIRMWARE}){
        auto x=held;x.owner=owner;
        assert(!offline_hold_resume(x,BootInterlock::HOLD,BootDisposition::READY,true,true,false));
    }
    assert(!offline_hold_resume(held,BootInterlock::RELEASED,BootDisposition::READY,true,true,false));
    assert(!offline_hold_resume(held,BootInterlock::HOLD,BootDisposition::PENDING_UPDATE,true,true,false));
    assert(!offline_hold_resume(held,BootInterlock::HOLD,BootDisposition::READY,false,true,false));
    assert(!offline_hold_resume(held,BootInterlock::HOLD,BootDisposition::READY,true,false,false));
    assert(!offline_hold_resume(held,BootInterlock::HOLD,BootDisposition::READY,true,true,true));
}
int main(){
    offline_ota_matrix();
    assert(!storage_boot_allowed(StorageGuard::ABSENT));
    assert(storage_boot_allowed(decode_storage_guard(storage_clean)));
    assert(!storage_boot_allowed(decode_storage_guard(storage_consulting)));
    assert(!storage_boot_allowed(decode_storage_guard(0)));
    assert(!storage_boot_allowed(decode_storage_guard(0xffffffffu)));
    test_boot_matrix();
    test_recovery_matrix();
    std::puts("PASS C3 durable consultation guard and SPEC 05 pure boot/recovery matrix (not hardware)");
}
