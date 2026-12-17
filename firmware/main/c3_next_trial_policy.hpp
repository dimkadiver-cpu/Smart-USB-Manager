#pragma once
namespace smartusb::c3::next {
// SPEC 06 design-gate model. Evidence is derived from real slot/record
// readback; this pure policy cannot mark VALID, select, erase or reboot.
enum class TrialPhase { IDLE, STAGING, BOOT_PENDING, TECH_VERIFY, TECH_VALID,
    TRIAL, ACCEPTED, RESTORE_REQUESTED, RESTORE_BOOT, ERROR };
enum class Native { UNKNOWN, PENDING, VALID, FAILED };
struct TrialFacts {
    TrialPhase phase=TrialPhase::ERROR;
    Native native=Native::UNKNOWN;
    bool record_valid=false, slot_matches=false, previous_verified=false;
    bool compatible=false, self_test_ok=false, deadline_expired=false;
    bool storage_quiescent=false, hold=false, admin=false, busy=false;
};
constexpr bool allow_staging(const TrialFacts &f){
    return (f.phase==TrialPhase::IDLE||f.phase==TrialPhase::ACCEPTED)&&
        f.native==Native::VALID&&f.record_valid&&f.slot_matches&&f.admin&&
        f.storage_quiescent&&f.hold&&!f.busy;
}
constexpr bool mark_technical_valid(const TrialFacts &f){
    return f.phase==TrialPhase::TECH_VERIFY&&f.native==Native::PENDING&&
        f.record_valid&&f.slot_matches&&f.previous_verified&&f.self_test_ok&&
        !f.deadline_expired&&f.hold&&f.storage_quiescent&&!f.busy;
}
constexpr bool allow_trial_writes(const TrialFacts &f){
    return f.phase==TrialPhase::TRIAL&&f.native==Native::VALID&&f.record_valid&&
        f.slot_matches&&f.previous_verified&&f.compatible&&!f.hold;
}
constexpr bool allow_accept(const TrialFacts &f){
    return f.phase==TrialPhase::TRIAL&&f.native==Native::VALID&&f.record_valid&&
        f.slot_matches&&f.admin&&!f.busy;
}
constexpr bool allow_restore(const TrialFacts &f){
    return f.phase==TrialPhase::TRIAL&&f.native==Native::VALID&&f.record_valid&&
        f.slot_matches&&f.previous_verified&&f.compatible&&f.admin&&
        f.storage_quiescent&&f.hold&&!f.busy;
}
struct TechnicalFacts {
    bool controller=false,config=false,guard_clean=false,hold=false;
    bool quiescent=false,resources=false,pending=false,within_deadline=false;
    bool native_valid=false,confirmed_update=false;
};
constexpr bool technical_local_ready(const TechnicalFacts &f){
    // SPEC09: offline storage evidence gates handback, not native firmware validity.
    return f.controller&&f.config&&f.hold&&f.quiescent&&f.resources;
}
constexpr bool technical_ready(const TechnicalFacts &f){
    return technical_local_ready(f)&&f.pending&&f.within_deadline;
}
// After a reset between native VALID and clearing expected_v1, reconcile
// the confirmed update without re-marking VALID or restarting its deadline.
constexpr bool technical_reconcile_ready(const TechnicalFacts &f){
    return technical_local_ready(f)&&f.native_valid&&f.confirmed_update&&!f.pending;
}
constexpr bool native_rollback_due(const TrialFacts &f){
    return f.native==Native::PENDING&&(f.deadline_expired||f.phase==TrialPhase::ERROR);
}
}
