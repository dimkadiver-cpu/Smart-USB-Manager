#pragma once
#include "ota_boot_record.hpp"

namespace smartusb::c3 {
enum class TrialState : uint8_t { PREPARED=1, OPEN=2, ACCEPTED=3, ABORTED=4,
    OPEN_COMPATIBLE=5, RESTORE_REQUESTED=6, RESTORED=7, RESTORE_FAILED=8, SERIAL_RECONCILED=9,
    ACCEPTED_HAND_BACK=10, ABORTED_HAND_BACK=11 };
enum class TrialLoad { ABSENT, VALID, INVALID };
struct TrialRecord {
    TrialState state=TrialState::PREPARED;
    ExpectedImage previous{},candidate{};
    bool valid()const{
        return previous.valid()&&candidate.valid()&&previous.kind==ExpectedKind::UPDATE&&
            candidate.kind==ExpectedKind::UPDATE&&previous.slot!=candidate.slot&&
            (state==TrialState::PREPARED||state==TrialState::OPEN||
             state==TrialState::ACCEPTED||state==TrialState::ABORTED||
             state==TrialState::OPEN_COMPATIBLE||state==TrialState::RESTORE_REQUESTED||
             state==TrialState::RESTORED||state==TrialState::RESTORE_FAILED||state==TrialState::SERIAL_RECONCILED||
             state==TrialState::ACCEPTED_HAND_BACK||state==TrialState::ABORTED_HAND_BACK);
    }
    // Acceptance and pending handback are committed atomically with the exact pair.
    bool auto_handback()const{return state==TrialState::ACCEPTED_HAND_BACK||state==TrialState::ABORTED_HAND_BACK;}
    bool accepted()const{return state==TrialState::ACCEPTED||state==TrialState::ACCEPTED_HAND_BACK;}
    bool terminal()const{return accepted()||state==TrialState::ABORTED_HAND_BACK||state==TrialState::ABORTED||state==TrialState::RESTORED||state==TrialState::SERIAL_RECONCILED;}
    bool compatible()const{return state==TrialState::OPEN_COMPATIBLE;}
    bool open()const{return state==TrialState::OPEN||compatible()||state==TrialState::RESTORE_FAILED;}
    const ExpectedImage &terminal_image()const{return state==TrialState::ABORTED||state==TrialState::ABORTED_HAND_BACK||state==TrialState::RESTORED?previous:candidate;}
    bool same_pair(const TrialRecord &r)const{return previous==r.previous&&candidate==r.candidate;}
    bool operator==(const TrialRecord &r)const{return state==r.state&&same_pair(r);}
};
using TrialBytes=std::array<uint8_t,96>;
inline TrialBytes encode_trial(const TrialRecord &r){
    TrialBytes b{};
    if(!r.valid())return b;
    b[0]='C';b[1]='3';b[2]='T';b[3]=1;b[4]=static_cast<uint8_t>(r.state);
    const auto p=encode_expected(r.previous),c=encode_expected(r.candidate);
    for(size_t i=0;i<p.size();++i){b[8+i]=p[i];b[52+i]=c[i];}
    return b;
}
inline bool decode_trial(const TrialBytes &b,TrialRecord &out){
    out={};
    if(b[0]!='C'||b[1]!='3'||b[2]!='T'||b[3]!=1||b[5]||b[6]||b[7])return false;
    TrialRecord r;r.state=static_cast<TrialState>(b[4]);
    ExpectedBytes p{},c{};
    for(size_t i=0;i<p.size();++i){p[i]=b[8+i];c[i]=b[52+i];}
    if(!decode_expected(p,r.previous)||!decode_expected(c,r.candidate)||!r.valid())return false;
    out=r;return true;
}
// ABSENT is legacy/commissioning, not a proof of compatibility.
inline bool trial_terminal_slot(TrialLoad load,const TrialRecord &r,uint8_t running){
    return running<=1&&(load==TrialLoad::ABSENT||
        (load==TrialLoad::VALID&&r.valid()&&r.terminal()&&r.terminal_image().slot==running));
}
inline bool trial_terminal_image(TrialLoad load,const TrialRecord &r,const ExpectedImage &running){
    return running.valid()&&trial_terminal_slot(load,r,running.slot)&&
        (load==TrialLoad::ABSENT||r.terminal_image()==running);
}
// Storage and staging intentionally have different policies: an attested
// open trial can use storage but must never overwrite the previous slot.
inline bool trial_storage_slot(TrialLoad load,const TrialRecord &r,uint8_t running,bool pc_only=false){
    return trial_terminal_slot(load,r,running)||
        (load==TrialLoad::VALID&&r.valid()&&r.candidate.slot==running&&
         (r.compatible()||(pc_only&&r.state==TrialState::OPEN)));
}
// A legacy predecessor can reconcile expected_v1 without knowing ota_trial_v1.
// A subsequent incoming, verified PENDING image may replace only a stale
// PREPARED intent with the exact same verified predecessor and target slot.
// No open trial or terminal decision can be superseded by this special case.
inline bool superseded_legacy_prepare(const TrialRecord &old,const TrialRecord &next,
    bool incoming_pending_verified){
    return incoming_pending_verified&&old.valid()&&next.valid()&&
        old.state==TrialState::PREPARED&&next.state==TrialState::PREPARED&&
        old.previous==next.previous&&old.candidate.slot==next.candidate.slot&&
        !(old.candidate==next.candidate);
}
// Only an exact image identity previously recorded by signed OTA may be
// considered for an explicit service rebind. A serial flash may relocate
// the same bytes to the other slot; native selection is checked separately.
// This is preserved software evidence, not a hardware root of trust.
inline bool serial_identity_previously_verified(ExpectedState state,const ExpectedImage &known,
                                                 const ExpectedImage &actual){
    return state==ExpectedState::VALID&&known.valid()&&actual.valid()&&
        known.kind==ExpectedKind::UPDATE&&actual.kind==ExpectedKind::UPDATE&&
        known.length==actual.length&&known.sha256==actual.sha256;
}
// Construct the replacement only; caller MUST independently check the
// existing verified identity, explicit authorization and coherent native boot.
// The other image is historical evidence, never rollback compatibility.
inline bool serial_reconciled_record(const TrialRecord &old,const ExpectedImage &actual,TrialRecord &next){
    if(!old.valid()||!old.terminal()||old.auto_handback()||
        !actual.valid()||actual.kind!=ExpectedKind::UPDATE||actual==old.terminal_image())return false;
    next={};next.state=TrialState::SERIAL_RECONCILED;
    next.previous=old.previous.slot==actual.slot?old.candidate:old.previous;
    next.candidate=actual;
    return next.valid();
}
// SPEC09: classify legacy evidence without granting firmware or storage admission.
enum class LegacyIdentity { ABSENT, INVALID, TERMINAL_MATCH, TERMINAL_SAME_SLOT,
    TERMINAL_OTHER_SLOT, UNRESOLVED };
inline LegacyIdentity classify_legacy_identity(TrialLoad load,const TrialRecord &r,
    const ExpectedImage &actual){
    if(!actual.valid()||actual.kind!=ExpectedKind::UPDATE)return LegacyIdentity::INVALID;
    if(load==TrialLoad::ABSENT)return LegacyIdentity::ABSENT;
    if(load!=TrialLoad::VALID||!r.valid())return LegacyIdentity::INVALID;
    if(!r.terminal())return LegacyIdentity::UNRESOLVED;
    if(r.terminal_image()==actual)return LegacyIdentity::TERMINAL_MATCH;
    return r.terminal_image().slot==actual.slot?LegacyIdentity::TERMINAL_SAME_SLOT:
        LegacyIdentity::TERMINAL_OTHER_SLOT;
}
inline bool trial_transition(TrialLoad load,const TrialRecord &old,const TrialRecord &next){
    if(!next.valid()||load==TrialLoad::INVALID)return false;
    if(load==TrialLoad::ABSENT)return next.state==TrialState::PREPARED;
    if(!old.valid())return false;
    if(old==next)return true;
    // Consume this one-shot intent before any later maintenance generation.
    if(old.auto_handback())return next.state==(old.state==TrialState::ABORTED_HAND_BACK?TrialState::ABORTED:TrialState::ACCEPTED)&&old.same_pair(next);
    if(old.terminal())return next.state==TrialState::PREPARED&&next.previous==old.terminal_image();
    if(!old.same_pair(next))return false;
    return (old.state==TrialState::PREPARED&&(next.state==TrialState::OPEN||next.state==TrialState::OPEN_COMPATIBLE||(next.state==TrialState::ABORTED||next.state==TrialState::ABORTED_HAND_BACK)))||
        (old.open()&&next.state==TrialState::ACCEPTED)||
        ((old.state==TrialState::OPEN||old.compatible())&&next.auto_handback())||
        (old.compatible()&&next.state==TrialState::RESTORE_REQUESTED)||
        (old.state==TrialState::RESTORE_REQUESTED&&(next.state==TrialState::RESTORED||
            next.state==TrialState::RESTORE_FAILED||next.state==TrialState::OPEN_COMPATIBLE));
}
// Recover only a durable, exact PREPARED update whose predecessor is
// demonstrably running. Never infer rollback from interrupted selection.
inline bool recover_prepared_update(TrialLoad load,const TrialRecord &r,
    ExpectedState expected_state,const ExpectedImage &expected,
    BootDisposition disposition,const BootObservation &boot,const ExpectedImage &running){
    if(load!=TrialLoad::VALID||!r.valid()||
       (r.state!=TrialState::PREPARED&&r.state!=TrialState::ABORTED&&r.state!=TrialState::ABORTED_HAND_BACK)||
       !(running==r.previous)||boot.running!=running.slot||boot.selected!=running.slot||
       boot.running_state!=NativeOtaState::VALID||!boot.running_contract)return false;
    if(expected_state==ExpectedState::ABSENT)
        return r.state==TrialState::PREPARED&&disposition==BootDisposition::READY;
    return expected_state==ExpectedState::VALID&&expected==r.candidate&&
        (disposition==BootDisposition::ROLLED_BACK||disposition==BootDisposition::INTERRUPTED);
}
// A historical ACCEPTED record is never an auto-release authorization.
inline bool auto_handback_matches(TrialLoad load,const TrialRecord &r,
    const ExpectedImage &current,const ExpectedImage &running){
    return load==TrialLoad::VALID&&r.valid()&&r.auto_handback()&&
        current.valid()&&current==r.terminal_image()&&running==current;
}
inline const char *trial_label(TrialLoad load,const TrialRecord &r){
    if(load==TrialLoad::ABSENT)return "LEGACY";
    if(load!=TrialLoad::VALID||!r.valid())return "ERROR";
    switch(r.state){
        case TrialState::PREPARED:return "PREPARED";
        case TrialState::OPEN:return "TRIAL_RESTRICTED";
        case TrialState::ACCEPTED_HAND_BACK:
        case TrialState::ACCEPTED:return "ACCEPTED";
        case TrialState::ABORTED_HAND_BACK:
        case TrialState::ABORTED:return "ABORTED";
        case TrialState::OPEN_COMPATIBLE:return "TRIAL";
        case TrialState::RESTORE_REQUESTED:return "RESTORE_REQUESTED";
        case TrialState::RESTORED:return "RESTORED";
        case TrialState::RESTORE_FAILED:return "RESTORE_FAILED";
        case TrialState::SERIAL_RECONCILED:return "SERIAL_RECONCILED";
    }
    return "ERROR";
}
}
