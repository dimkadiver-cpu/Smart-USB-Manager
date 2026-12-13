#include "c3_close_outcome_nvs.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    fake_nvs::reset();CloseOutcome o,r;
    o.cid.fields={3,0x5344,1,1234567,0x125};o.cid.name={'S','D',0,0,0,0,0,0};
    std::memcpy(o.job,"0123abcd",8);std::memcpy(o.month,"2026-12",7);
    assert(CloseOutcomeNvs::read(r)==CloseLoad::ABSENT);
    assert(CloseOutcomeNvs::save(o));
    assert(CloseOutcomeNvs::read(r)==CloseLoad::VALID&&r.same(o)&&r.phase==ClosePhase::PREPARING);
    o.phase=ClosePhase::READY;fake_nvs::fail_commit=true;assert(!CloseOutcomeNvs::save(o));
    fake_nvs::fail_commit=false;
    assert(CloseOutcomeNvs::read(r)==CloseLoad::VALID&&r.phase==ClosePhase::PREPARING);
    assert(CloseOutcomeNvs::save(o));
    o.phase=ClosePhase::ARCHIVED;assert(CloseOutcomeNvs::save(o));
    assert(auto_recovery_outcome_allowed(RecoveryWork::CLEANUP,o.job,CloseLoad::VALID,o,o.cid));
    assert(!auto_recovery_outcome_allowed(RecoveryWork::READY,o.job,CloseLoad::VALID,o,o.cid));
    assert(!auto_recovery_outcome_allowed(RecoveryWork::DONE,"11223344",CloseLoad::VALID,o,o.cid));
    assert(!auto_recovery_outcome_allowed(RecoveryWork::DONE,o.job,CloseLoad::ABSENT,o,o.cid));
    assert(!auto_recovery_outcome_allowed(RecoveryWork::NO_PENDING,nullptr,CloseLoad::INVALID,o,o.cid));
    auto previous=o;previous.phase=ClosePhase::READY;
    assert(!auto_recovery_outcome_allowed(RecoveryWork::NO_PENDING,nullptr,CloseLoad::VALID,previous,o.cid));
    assert(auto_recovery_outcome_allowed(RecoveryWork::READY,o.job,CloseLoad::VALID,previous,o.cid));
    const auto writes=fake_nvs::writes;
    assert(CloseOutcomeNvs::save(previous)&&fake_nvs::writes==writes);
    assert(CloseOutcomeNvs::read(r)==CloseLoad::VALID&&r.phase==ClosePhase::ARCHIVED);
    o.phase=ClosePhase::USB_RESTORED;assert(CloseOutcomeNvs::save(o));
    auto moved=o;std::memcpy(moved.month,"2027-01",7);
    assert(moved.same_job(o)&&!moved.same(o)&&!CloseOutcomeNvs::save(moved));
    auto changed=o;changed.cid.fields[3]++;
    assert(!changed.same(o));
    changed=o;changed.job[0]='z';assert(!CloseOutcomeNvs::save(changed));
    fake_nvs::values["close_last_v1"][51]=1;
    assert(CloseOutcomeNvs::read(r)==CloseLoad::INVALID&&!CloseOutcomeNvs::save(o));
    std::puts("PASS last closure durable phases, CID/job binding and NVS failure");
}
