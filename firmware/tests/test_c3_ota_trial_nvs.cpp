#ifndef CONFIG_SMART_USB_C3_INTEGRATED
#define CONFIG_SMART_USB_C3_INTEGRATED 1
#endif
#include "interlock_nvs.hpp"
#include "ota_expected_nvs.hpp"
#include "c3_storage_boot_policy.hpp"
#include "c3_ota_trial_nvs.hpp"
#include "c3_ota_trial_compat.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
using namespace smartusb::c3;
static ExpectedImage image(uint8_t slot,uint8_t digest){
    ExpectedImage e;e.slot=slot;e.length=0x171000;e.sha256[0]=digest;return e;
}
int main(){
    fake_nvs::reset();TrialRecord r,read;
    r.previous=image(0,1);r.candidate=image(1,2);
    assert(r.valid()&&TrialNvs::read(read)==TrialLoad::ABSENT);
    assert(trial_terminal_slot(TrialLoad::ABSENT,read,0));
    auto opened=r;opened.state=TrialState::OPEN;
    assert(!TrialNvs::save(opened));
    fake_nvs::fail_commit=true;assert(!TrialNvs::save(r));fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::ABSENT);
    assert(TrialNvs::save(r)&&TrialNvs::read(read)==TrialLoad::VALID&&read==r);
    assert(!trial_terminal_slot(TrialLoad::VALID,read,0)&&!trial_terminal_slot(TrialLoad::VALID,read,1));
    auto other=r;other.candidate.sha256[0]=3;assert(!TrialNvs::save(other));
    assert(superseded_legacy_prepare(r,other,true));
    assert(!superseded_legacy_prepare(r,other,false));
    assert(!superseded_legacy_prepare(opened,other,true));
    auto wrong_previous=other;wrong_previous.previous.sha256[0]=7;
    assert(!superseded_legacy_prepare(r,wrong_previous,true));
    // Simulate legacy ACK clearing its own expected_v1 but leaving PREPARED.
    // Close only the superseded intent, then allow the new exact pair.
    auto obsolete=r;obsolete.state=TrialState::ABORTED;
    fake_nvs::fail_commit=true;assert(!TrialNvs::save(obsolete));fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==r);
    assert(TrialNvs::save(obsolete));
    fake_nvs::fail_commit=true;assert(!TrialNvs::save(other));fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==obsolete);
    assert(TrialNvs::save(other));
    // Reset fixture for the remaining original transitions.
    fake_nvs::reset();assert(TrialNvs::save(r));
    fake_nvs::fail_write=true;assert(!TrialNvs::save(opened));fake_nvs::fail_write=false;
    fake_nvs::fail_read=true;assert(!TrialNvs::save(opened));fake_nvs::fail_read=false;
    assert(TrialNvs::save(opened)&&TrialNvs::read(read)==TrialLoad::VALID&&read==opened);
    assert(!trial_terminal_image(TrialLoad::VALID,read,r.candidate));
    auto abort=r;abort.state=TrialState::ABORTED;assert(!TrialNvs::save(abort));
    auto accepted=opened;accepted.state=TrialState::ACCEPTED;
    fake_nvs::fail_commit=true;assert(!TrialNvs::save(accepted));fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==opened);
    assert(TrialNvs::save(accepted));assert(TrialNvs::read(read)==TrialLoad::VALID&&read==accepted);
    assert(trial_terminal_image(TrialLoad::VALID,read,r.candidate));
    assert(!trial_terminal_image(TrialLoad::VALID,read,r.previous));
    assert(!trial_terminal_image(TrialLoad::VALID,read,image(1,9)));
    assert(!TrialNvs::save(r));
    TrialRecord next;next.previous=r.candidate;next.candidate=image(0,3);
    assert(TrialNvs::save(next));
    auto rolled=next;rolled.state=TrialState::ABORTED;assert(TrialNvs::save(rolled));
    assert(TrialNvs::read(read)==TrialLoad::VALID);
    assert(trial_terminal_image(TrialLoad::VALID,read,next.previous));
    TrialRecord third;third.previous=next.previous;third.candidate=image(0,4);
    assert(TrialNvs::save(third));
    auto trial=third;trial.state=TrialState::OPEN_COMPATIBLE;
    assert(TrialNvs::save(trial));
    assert(!trial_terminal_slot(TrialLoad::VALID,trial,trial.candidate.slot));
    assert(trial_storage_slot(TrialLoad::VALID,trial,trial.candidate.slot));
    assert(!trial_storage_slot(TrialLoad::VALID,trial,trial.previous.slot));
    assert(!approved_trial_previous(trial.previous)); // no physical proof yet
    assert(!pc_test_trial(trial));
    auto pc=trial;pc.state=TrialState::OPEN;
    pc.previous.length=pc_test_predecessors[0].length;
    pc.previous.sha256=pc_test_predecessors[0].sha256;
    assert(pc_test_trial(pc)&&!approved_trial_previous(pc.previous));
    assert(!trial_storage_slot(TrialLoad::VALID,pc,pc.candidate.slot));
    assert(trial_storage_slot(TrialLoad::VALID,pc,pc.candidate.slot,pc_test_trial(pc)));
    assert(!trial_storage_slot(TrialLoad::VALID,pc,pc.previous.slot,pc_test_trial(pc)));
    assert(!trial_terminal_slot(TrialLoad::VALID,pc,pc.candidate.slot));
    auto no_restore=pc;no_restore.state=TrialState::RESTORE_REQUESTED;
    assert(!trial_transition(TrialLoad::VALID,pc,no_restore));
    pc.previous.sha256[0]^=1;assert(!pc_test_trial(pc));
    const std::array<CompatiblePredecessor,1> fixture{{{trial.previous.length,trial.previous.sha256}}};
    assert(compatible_predecessor(trial.previous,fixture));
    assert(!compatible_predecessor(trial.candidate,fixture));
    auto restore=trial;restore.state=TrialState::RESTORE_REQUESTED;assert(TrialNvs::save(restore));
    assert(!trial_storage_slot(TrialLoad::VALID,restore,trial.candidate.slot));
    assert(TrialNvs::save(trial)); // cut before selection, previous still verified
    assert(TrialNvs::save(restore));
    auto restored=restore;restored.state=TrialState::RESTORED;assert(TrialNvs::save(restored));
    assert(trial_terminal_image(TrialLoad::VALID,restored,third.previous));
    assert(!trial_terminal_image(TrialLoad::VALID,restored,third.candidate));
    auto bytes=encode_trial(rolled);bytes[5]=1;assert(!decode_trial(bytes,read));
    fake_nvs::values["ota_trial_v1"][4]=99;
    assert(TrialNvs::read(read)==TrialLoad::INVALID&&!TrialNvs::save(next));
    assert(!trial_terminal_slot(TrialLoad::INVALID,read,0));
    // Serial rebind is separate from ordinary transition. Only an exact
    // image previously recorded by signed OTA is eligible, never a new digest
    // supplied by the serial image or administrator. Native checks are external.
    fake_nvs::reset();assert(TrialNvs::save(r)&&TrialNvs::save(opened)&&TrialNvs::save(accepted));
    const auto serial=image(1,9);TrialRecord rebound;
    assert(serial_reconciled_record(accepted,serial,rebound)&&rebound.terminal()&&!rebound.compatible());
    assert(!serial_reconciled_record(opened,serial,read));
    const auto relocated=image(0,9);
    TrialRecord moved;
    assert(serial_reconciled_record(accepted,relocated,moved)&&moved.terminal()&&!moved.compatible());
    assert(moved.previous.slot==1&&moved.candidate==relocated);
    auto pending_serial=accepted;pending_serial.state=TrialState::ACCEPTED_HAND_BACK;
    assert(!serial_reconciled_record(pending_serial,serial,read));
    assert(!serial_reconciled_record(accepted,accepted.candidate,read));
    // SPEC09 legacy identity classification does not authorize admission.
    assert(classify_legacy_identity(TrialLoad::ABSENT,accepted,serial)==LegacyIdentity::ABSENT);
    assert(classify_legacy_identity(TrialLoad::INVALID,accepted,serial)==LegacyIdentity::INVALID);
    assert(classify_legacy_identity(TrialLoad::VALID,accepted,ExpectedImage{})==LegacyIdentity::INVALID);
    assert(classify_legacy_identity(TrialLoad::VALID,TrialRecord{},serial)==LegacyIdentity::INVALID);
    assert(classify_legacy_identity(TrialLoad::VALID,accepted,accepted.candidate)==LegacyIdentity::TERMINAL_MATCH);
    assert(classify_legacy_identity(TrialLoad::VALID,accepted,serial)==LegacyIdentity::TERMINAL_SAME_SLOT);
    assert(classify_legacy_identity(TrialLoad::VALID,accepted,image(0,9))==LegacyIdentity::TERMINAL_OTHER_SLOT);
    assert(classify_legacy_identity(TrialLoad::VALID,opened,serial)==LegacyIdentity::UNRESOLVED);
    assert(classify_legacy_identity(TrialLoad::VALID,r,serial)==LegacyIdentity::UNRESOLVED);
    assert(classify_legacy_identity(TrialLoad::VALID,rolled,rolled.previous)==LegacyIdentity::TERMINAL_MATCH);
    assert(classify_legacy_identity(TrialLoad::VALID,restored,restored.previous)==LegacyIdentity::TERMINAL_MATCH);
    assert(!TrialNvs::save(rebound));
    assert(!TrialNvs::reconcile_serial(accepted,serial)); // no prior evidence
    assert(!serial_identity_previously_verified(ExpectedState::ABSENT,serial,serial));
    assert(!serial_identity_previously_verified(ExpectedState::INVALID,serial,serial));
    assert(!serial_identity_previously_verified(ExpectedState::VALID,accepted.candidate,serial));
    assert(serial_identity_previously_verified(ExpectedState::VALID,serial,relocated));
    assert(CurrentImageNvs::save_verified(accepted.candidate));
    assert(!TrialNvs::reconcile_serial(accepted,serial)); // prior different bytes
    assert(CurrentImageNvs::save_verified(serial)); // fixture: earlier signed OTA proof
    assert(!TrialNvs::reconcile_serial(opened,serial));
    fake_nvs::fail_commit=true;assert(!TrialNvs::reconcile_serial(accepted,serial));fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==accepted);
    assert(TrialNvs::reconcile_serial(accepted,serial));
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==rebound);
    assert(trial_terminal_image(TrialLoad::VALID,read,serial)&&!trial_terminal_image(TrialLoad::VALID,read,accepted.candidate));
    assert(!TrialNvs::reconcile_serial(accepted,image(1,8)));
    // Other-slot service recovery with prior exact image bytes. No new proof
    // is written; a failed readback is recoverable by observing terminal MATCH.
    fake_nvs::fail_read_after_commit=true;
    assert(!TrialNvs::reconcile_serial(rebound,relocated));fake_nvs::fail_read=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read.candidate==relocated&&read.state==TrialState::SERIAL_RECONCILED);
    ExpectedImage proof;
    assert(CurrentImageNvs::read(proof)==ExpectedState::VALID&&proof==serial);
    assert(!TrialNvs::reconcile_serial(rebound,relocated));
    assert(TrialNvs::reconcile_serial(read,serial));
    TrialRecord afterSerial;afterSerial.previous=serial;afterSerial.candidate=image(0,5);
    assert(TrialNvs::save(afterSerial));
    // SPEC09 independent current identity: persistence, failure and isolation.
    // Separate fixture restores the historical trial without a current record.
    fake_nvs::reset();assert(TrialNvs::save(afterSerial));
    ExpectedImage current;
    assert(CurrentImageNvs::read(current)==ExpectedState::ABSENT);
    assert(!CurrentImageNvs::save_verified(ExpectedImage{}));
    fake_nvs::fail_commit=true;
    assert(!CurrentImageNvs::save_verified(serial));
    fake_nvs::fail_commit=false;
    assert(CurrentImageNvs::read(current)==ExpectedState::ABSENT);
    assert(CurrentImageNvs::save_verified(serial));
    assert(CurrentImageNvs::read(current)==ExpectedState::VALID&&current==serial);
    fake_nvs::fail_write=true;
    assert(CurrentImageNvs::save_verified(serial)); // idempotent
    assert(!CurrentImageNvs::save_verified(afterSerial.candidate));
    fake_nvs::fail_write=false;
    assert(CurrentImageNvs::read(current)==ExpectedState::VALID&&current==serial);
    fake_nvs::fail_read=true;
    assert(!CurrentImageNvs::save_verified(afterSerial.candidate));
    fake_nvs::fail_read=false;
    assert(CurrentImageNvs::save_verified(afterSerial.candidate));
    assert(CurrentImageNvs::read(current)==ExpectedState::VALID&&current==afterSerial.candidate);
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==afterSerial);
    fake_nvs::values["ota_current_v1"][0]=0;
    assert(CurrentImageNvs::read(current)==ExpectedState::INVALID);
    assert(!CurrentImageNvs::save_verified(serial));
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==afterSerial);
    // Atomic automatic acceptance and handback intent. Re-read from NVS
    // at each simulated reboot; no dependence on volatile controller state.
    fake_nvs::reset();assert(TrialNvs::consume_handback());
    assert(InterlockNvs::initialize_hold());
    assert(TrialNvs::save(r)&&TrialNvs::save(opened));
    assert(CurrentImageNvs::save_verified(r.candidate));
    auto pending=opened;pending.state=TrialState::ACCEPTED_HAND_BACK;
    fake_nvs::fail_commit=true;assert(!TrialNvs::save(pending));fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==opened);
    fake_nvs::fail_write=true;assert(!TrialNvs::save(pending));fake_nvs::fail_write=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==opened);
    // Commit succeeds, readback fails: boot can recover the durable intent.
    fake_nvs::fail_read_after_commit=true;assert(!TrialNvs::save(pending));fake_nvs::fail_read=false;
    assert(InterlockNvs::read()==BootInterlock::HOLD);
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==pending&&read.accepted());
    assert(CurrentImageNvs::read(current)==ExpectedState::VALID);
    assert(auto_handback_matches(TrialLoad::VALID,read,current,r.candidate));
    assert(!auto_handback_matches(TrialLoad::INVALID,read,current,r.candidate));
    assert(!auto_handback_matches(TrialLoad::VALID,read,current,r.previous));
    assert(!auto_handback_matches(TrialLoad::VALID,read,image(1,9),r.candidate));
    assert(!auto_handback_matches(TrialLoad::VALID,accepted,current,r.candidate));
    assert(trial_storage_slot(TrialLoad::VALID,read,r.candidate.slot));
    assert(!TrialNvs::save(next)); // cannot supersede an unconsumed intent
    // Interlock commit failure leaves HOLD and the exact durable intent.
    fake_nvs::fail_commit=true;assert(!InterlockNvs::release_from_hold());fake_nvs::fail_commit=false;
    assert(InterlockNvs::read()==BootInterlock::HOLD);
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==pending);
    // Cut after durable release, before marker consumption, including
    // uncertain readback: boot observes RELEASED and consumes before MSC.
    fake_nvs::fail_read_after_commit=true;assert(!InterlockNvs::release_from_hold());fake_nvs::fail_read=false;
    assert(InterlockNvs::read()==BootInterlock::RELEASED);
    fake_nvs::fail_commit=true;assert(!TrialNvs::consume_handback());fake_nvs::fail_commit=false;
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==pending);
    fake_nvs::fail_read=true;assert(!TrialNvs::consume_handback());fake_nvs::fail_read=false;
    fake_nvs::fail_read_after_commit=true;assert(!TrialNvs::consume_handback());fake_nvs::fail_read=false;
    assert(TrialNvs::consume_handback()&&TrialNvs::consume_handback());
    assert(InterlockNvs::enter_hold_from_released()); // later maintenance
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==accepted);
    assert(!auto_handback_matches(TrialLoad::VALID,read,current,r.candidate));
    assert(!TrialNvs::save(pending)); // historical ACCEPTED cannot re-arm
    assert(TrialNvs::save(next));
    assert(!TrialNvs::save(pending)); // stale pair cannot re-arm a later OTA
    fake_nvs::values["ota_trial_v1"][4]=99;
    assert(!TrialNvs::consume_handback()); // never erase invalid evidence
    assert(TrialNvs::read(read)==TrialLoad::INVALID);
    // Explicit supersession in HOLD consumes without releasing the interlock.
    fake_nvs::reset();assert(InterlockNvs::initialize_hold());
    assert(TrialNvs::save(r)&&TrialNvs::save(opened)&&TrialNvs::save(pending));
    assert(TrialNvs::consume_handback()&&InterlockNvs::read()==BootInterlock::HOLD);
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==accepted);
    assert(!auto_handback_matches(TrialLoad::VALID,read,r.candidate,r.candidate));
    assert(TrialNvs::save(next));
    // Cut before expected intent, cut before boot selection, native rollback,
    // and cut after ABORTED but before clearing expected. No false acceptance.
    BootObservation boot{0,0,NativeOtaState::VALID,NativeOtaState::UNKNOWN,true,false,false};
    assert(recover_prepared_update(TrialLoad::VALID,r,ExpectedState::ABSENT,{},BootDisposition::READY,boot,r.previous));
    assert(recover_prepared_update(TrialLoad::VALID,r,ExpectedState::VALID,r.candidate,BootDisposition::INTERRUPTED,boot,r.previous));
    boot.expected_state=NativeOtaState::ABORTED;
    assert(recover_prepared_update(TrialLoad::VALID,r,ExpectedState::VALID,r.candidate,BootDisposition::ROLLED_BACK,boot,r.previous));
    auto aborted=r;aborted.state=TrialState::ABORTED;
    assert(recover_prepared_update(TrialLoad::VALID,aborted,ExpectedState::VALID,r.candidate,BootDisposition::ROLLED_BACK,boot,r.previous));
    assert(!recover_prepared_update(TrialLoad::VALID,aborted,ExpectedState::ABSENT,{},BootDisposition::READY,boot,r.previous));
    assert(!recover_prepared_update(TrialLoad::VALID,opened,ExpectedState::VALID,r.candidate,BootDisposition::ROLLED_BACK,boot,r.previous));
    assert(!recover_prepared_update(TrialLoad::INVALID,r,ExpectedState::VALID,r.candidate,BootDisposition::ROLLED_BACK,boot,r.previous));
    assert(!recover_prepared_update(TrialLoad::VALID,r,ExpectedState::INVALID,r.candidate,BootDisposition::ROLLED_BACK,boot,r.previous));
    assert(!recover_prepared_update(TrialLoad::VALID,r,ExpectedState::VALID,image(1,9),BootDisposition::ROLLED_BACK,boot,r.previous));
    assert(!recover_prepared_update(TrialLoad::VALID,r,ExpectedState::VALID,r.candidate,BootDisposition::ROLLED_BACK,boot,image(0,9)));
    boot.selected=1;
    assert(!recover_prepared_update(TrialLoad::VALID,r,ExpectedState::VALID,r.candidate,BootDisposition::REBOOT_SELECTED,boot,r.previous));
    boot.selected=0;boot.running_state=NativeOtaState::PENDING_VERIFY;
    assert(!recover_prepared_update(TrialLoad::VALID,r,ExpectedState::VALID,r.candidate,BootDisposition::ROLLED_BACK,boot,r.previous));
    // Native rollback with preserved predecessor identity: durable one-shot
    // handback is distinct from historical ABORTED and cannot be rearmed.
    fake_nvs::reset();assert(InterlockNvs::initialize_hold());
    assert(TrialNvs::save(r)&&CurrentImageNvs::save_verified(r.previous));
    auto rollback_pending=r;rollback_pending.state=TrialState::ABORTED_HAND_BACK;
    assert(TrialNvs::save(rollback_pending));
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read==rollback_pending);
    assert(read.auto_handback()&&!read.accepted()&&read.terminal());
    assert(auto_handback_matches(TrialLoad::VALID,read,r.previous,r.previous));
    assert(!auto_handback_matches(TrialLoad::VALID,read,r.candidate,r.candidate));
    assert(InterlockNvs::release_from_hold()&&TrialNvs::consume_handback());
    assert(TrialNvs::read(read)==TrialLoad::VALID&&read.state==TrialState::ABORTED);
    assert(!TrialNvs::save(rollback_pending));
    // Integrated durable record sequence: use production NVS adapters,
    // native observations are simulated, never call this hardware validation.
    for(bool rollback:{false,true}){
        fake_nvs::reset();assert(InterlockNvs::initialize_hold());
        assert(CurrentImageNvs::save_verified(r.previous)&&TrialNvs::save(r));
        ExpectedImage intent;
        fake_nvs::fail_commit=true;assert(!ExpectedImageNvs::write_new(r.candidate));fake_nvs::fail_commit=false;
        assert(ExpectedImageNvs::read(intent)==ExpectedState::ABSENT);
        fake_nvs::fail_read_after_commit=true;assert(!ExpectedImageNvs::write_new(r.candidate));fake_nvs::fail_read=false;
        assert(ExpectedImageNvs::read(intent)==ExpectedState::VALID&&intent==r.candidate);
        BootObservation native{0,0,NativeOtaState::VALID,NativeOtaState::UNKNOWN,true,false,false};
        assert(reconcile_boot(ExpectedState::VALID,intent,native)==BootDisposition::INTERRUPTED);
        native.selected=1;native.expected_state=NativeOtaState::NEW;native.expected_matches=true;
        assert(reconcile_boot(ExpectedState::VALID,intent,native)==BootDisposition::REBOOT_SELECTED);
        native.running=1;native.running_state=NativeOtaState::PENDING_VERIFY;native.rollback_possible=true;
        assert(reconcile_boot(ExpectedState::VALID,intent,native)==BootDisposition::PENDING_UPDATE);
        auto handback=r;
        const auto actual=rollback?r.previous:r.candidate;
        if(rollback){
            native.running=0;native.selected=0;native.running_state=NativeOtaState::VALID;
            native.expected_state=NativeOtaState::ABORTED;
            assert(reconcile_boot(ExpectedState::VALID,intent,native)==BootDisposition::ROLLED_BACK);
            handback.state=TrialState::ABORTED_HAND_BACK;
            assert(TrialNvs::save(handback));
        }else{
            native.running_state=NativeOtaState::VALID;
            assert(reconcile_boot(ExpectedState::VALID,intent,native)==BootDisposition::CONFIRMED);
            assert(TrialNvs::save(opened));
            fake_nvs::fail_read_after_commit=true;assert(!CurrentImageNvs::save_verified(actual));fake_nvs::fail_read=false;
            assert(CurrentImageNvs::save_verified(actual));
            handback.state=TrialState::ACCEPTED_HAND_BACK;
        }
        // Intent cannot be erased with another identity; failed commits
        // retain it. Readback uncertainty after erase must be resolved at boot.
        assert(!ExpectedImageNvs::erase_matching(r.previous));
        fake_nvs::fail_commit=true;assert(!ExpectedImageNvs::erase_matching(intent));fake_nvs::fail_commit=false;
        assert(ExpectedImageNvs::read(intent)==ExpectedState::VALID);
        fake_nvs::fail_read_after_commit=true;assert(!ExpectedImageNvs::erase_matching(intent));fake_nvs::fail_read=false;
        assert(ExpectedImageNvs::read(intent)==ExpectedState::ABSENT);
        assert(reconcile_boot(ExpectedState::ABSENT,intent,native)==BootDisposition::READY);
        if(!rollback)assert(TrialNvs::save(handback));
        assert(TrialNvs::read(read)==TrialLoad::VALID&&read==handback);
        assert(CurrentImageNvs::read(current)==ExpectedState::VALID&&auto_handback_matches(TrialLoad::VALID,read,current,actual));
        StorageBootFacts storage{BootInterlock::HOLD,StorageGuard::CLEAN,BootDisposition::READY,true,false,false};
        assert(storage_boot_action(storage)==StorageBootAction::BLOCK_HOLD);
        storage.guard=StorageGuard::CONSULTING;
        assert(storage_boot_action(storage)==StorageBootAction::BLOCK_HOLD);
        storage.guard=StorageGuard::CLEAN;storage.acquisition_card_admitted=true;
        assert(storage_boot_action(storage)==StorageBootAction::BLOCK_HOLD);
        assert(InterlockNvs::release_from_hold()&&TrialNvs::consume_handback());
        storage.interlock=InterlockNvs::read();
        assert(storage_boot_action(storage)==StorageBootAction::START_ACQUISITION);
        assert(TrialNvs::read(read)==TrialLoad::VALID&&!read.auto_handback());
        assert(InterlockNvs::enter_hold_from_released());
        assert(!TrialNvs::save(handback));
    }
    std::puts("PASS C3 OTA trial record: persistent pair, protected slot, serial recovery, commit failure and handback transitions");
}
