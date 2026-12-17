#pragma once
#include "c3_storage_guard.hpp"
#include "maintenance.hpp"
#include "ota_boot_record.hpp"

namespace smartusb::c3 {
// SPEC 05 P1: pure decision policy, not a driver or authorization.
// Inputs must come from the serialized coordinator and verified durable
// records; never from HTTP flags. No network, clock or SMB facts here.
// The split-state boot decision is used by app_main. The automatic FAT
// verification/replay decision remains gated pending physical evidence.
enum class StorageBootAction {
    BLOCK_RECORD, BLOCK_OTA, BLOCK_HOLD, BLOCK_COMMISSIONING,
    BLOCK_IDENTITY, START_ACQUISITION, INSPECT_INTERRUPTED
};
struct StorageBootFacts {
    BootInterlock interlock=BootInterlock::INVALID;
    StorageGuard guard=StorageGuard::INVALID;
    BootDisposition ota=BootDisposition::ERROR;
    bool commissioned=false;
    // For ordinary boot: admitted card identity verified before MSC install.
    bool acquisition_card_admitted=false;
    // For interrupted consultation: durable expected CID/profile is available.
    // The actual card must be matched before any recovery write.
    bool recovery_identity_available=false;
};
constexpr StorageBootAction storage_boot_action(const StorageBootFacts &f){
    using A=StorageBootAction;
    if((f.interlock!=BootInterlock::RELEASED&&f.interlock!=BootInterlock::HOLD)||
       (f.guard!=StorageGuard::CLEAN&&f.guard!=StorageGuard::CONSULTING))
        return A::BLOCK_RECORD;
    if(f.ota!=BootDisposition::READY)return A::BLOCK_OTA;
    // Includes bootstrap and legacy HOLD of unknown origin. Never auto-release.
    if(f.interlock==BootInterlock::HOLD)return A::BLOCK_HOLD;
    if(!f.commissioned)return A::BLOCK_COMMISSIONING;
    if(f.guard==StorageGuard::CLEAN)
        return f.acquisition_card_admitted?A::START_ACQUISITION:A::BLOCK_IDENTITY;
    return f.recovery_identity_available?A::INSPECT_INTERRUPTED:A::BLOCK_IDENTITY;
}

// Preserve RELEASED only for clean boot or an identified interrupted PC
// consultation. Other historical/invalid cases remain conservatively held.
constexpr bool retain_released_interlock(const StorageBootFacts &f){
    return storage_boot_action(f)==StorageBootAction::START_ACQUISITION||
           storage_boot_action(f)==StorageBootAction::INSPECT_INTERRUPTED;
}
// A separately persisted UNMOUNTED checkpoint proves the previous
// session completed its work and successfully unmounted before the cut.
// This does not certify an interrupted mounted FAT or a card modified offline.
// The adapter must independently re-read the expected CID before CLEAN/MSC.
constexpr bool may_finish_unmounted_checkpoint(const StorageBootFacts &f,bool durable_unmounted){
    return durable_unmounted&&storage_boot_action(f)==StorageBootAction::INSPECT_INTERRUPTED;
}
// Admission for OTA only, never for acquisition or filesystem access.
// A failed read-only boot inspection may leave the SD unavailable but the
// controller positively quiescent. No client input can supply these facts.
// Missing/unreadable media is not evidence that its filesystem is clean.
// Only a completed read-only inspection with controller deinitialized can
// classify storage as unavailable for firmware-only operation.
constexpr bool offline_media_unavailable(bool audit_verified,bool controller_quiescent,
                                         bool work_pending,bool host_never_exposed,bool fault){
    return !audit_verified&&controller_quiescent&&!work_pending&&host_never_exposed&&!fault;
}
struct OfflineOtaFacts {
    BootInterlock interlock=BootInterlock::INVALID;
    StorageGuard guard=StorageGuard::INVALID;
    BootDisposition ota=BootDisposition::ERROR;
    bool expected_absent=false,terminal_trial=false,stage_idle=false;
    bool storage_unavailable=false,controller_quiescent=false,host_never_exposed=false;
    bool owner_none=false,msc_absent=false,fat_unmounted=false,no_known_work=false;
    bool busy=false,fault=false,storage_allowed=false;
};
constexpr bool offline_controller_safe(const OfflineOtaFacts &f){
    return f.interlock==BootInterlock::RELEASED&&
        f.ota==BootDisposition::READY&&f.expected_absent&&f.stage_idle&&
        f.controller_quiescent&&f.host_never_exposed&&f.owner_none&&
        f.msc_absent&&f.fat_unmounted&&!f.busy&&!f.fault&&!f.storage_allowed;
}
constexpr bool offline_pending_work(const OfflineOtaFacts &f){
    // CONSULTING is durable evidence of unresolved storage, not active I/O.
    // Neither FAT readability nor absence of work is required to write FLASH.
    // No path here clears CONSULTING or admits MSC.
    return offline_controller_safe(f)&&f.guard==StorageGuard::CONSULTING;
}
constexpr bool offline_network_recovery(const OfflineOtaFacts &f){
    // Protected network/admin recovery does not itself admit an image.
    return offline_pending_work(f)||(offline_controller_safe(f)&&
        f.guard==StorageGuard::CLEAN&&f.storage_unavailable&&f.no_known_work);
}
constexpr bool offline_ota_entry(const OfflineOtaFacts &f){
    return offline_network_recovery(f)&&f.terminal_trial;
}
// A fresh or retained HOLD can be used without opening/mounting the SD.
// The durable storage guard remains authoritative for acquisition only.
constexpr bool offline_hold_resume(const MaintenanceFacts &f,BootInterlock interlock,
                                   BootDisposition ota,bool expected_absent,
                                   bool stage_idle,bool storage_allowed){
    return interlock==BootInterlock::HOLD&&
        (ota==BootDisposition::READY||ota==BootDisposition::BOOTSTRAP_REQUIRED)&&
        expected_absent&&stage_idle&&!storage_allowed&&f.owner==Owner::NONE&&
        !f.busy&&!f.fault&&!f.unfinished_work&&f.host_release_verified&&
        f.msc_stopped&&f.fat_unmounted;
}
enum class RecoveryWork { UNKNOWN, NO_PENDING, READY, DONE, CLEANUP, AMBIGUOUS };
enum class RecoveryAction { BLOCK, VERIFY_NO_WORK, RECONCILE };
struct RecoveryInspection {
    // Includes no active MSC, exclusive SD access, no concurrent I/O or fault.
    bool exclusive=false;
    bool cid_matches=false;
    bool marker_valid=false;
    // A successful mount alone is not sufficient. Positive local integrity
    // evidence must be defined and validated by the actual storage adapter.
    bool filesystem_verified=false;
    RecoveryWork work=RecoveryWork::UNKNOWN;
};
constexpr RecoveryAction storage_recovery_action(const StorageBootFacts &boot,
                                                const RecoveryInspection &i){
    using A=RecoveryAction;
    if(storage_boot_action(boot)!=StorageBootAction::INSPECT_INTERRUPTED||
       !i.exclusive||!i.cid_matches||!i.marker_valid||!i.filesystem_verified)
        return A::BLOCK;
    switch(i.work){
        case RecoveryWork::NO_PENDING:return A::VERIFY_NO_WORK;
        case RecoveryWork::READY:
        case RecoveryWork::DONE:
        case RecoveryWork::CLEANUP:return A::RECONCILE;
        default:return A::BLOCK;
    }
}
// Re-read durable interlock/guard and boot disposition after the exclusive
// recovery. The recovery result is bound to the same inspected card by the
// coordinator, not by the caller or a browser. This policy cannot perform
// flush, unmount, commit or readback; it only requires their positive evidence.
struct RecoveryCompletion {
    bool verified_work_safe=false;
    bool flushed=false;
    bool unmounted=false;
    bool guard_clean_readback=false;
    bool same_card_verified=false;
    bool exclusive_no_fault=false;
};
constexpr bool recovery_may_start_acquisition(const StorageBootFacts &before,
                                              const RecoveryInspection &inspection,
                                              const RecoveryCompletion &completed,
                                              const StorageBootFacts &after){
    return storage_recovery_action(before,inspection)!=RecoveryAction::BLOCK&&
        completed.verified_work_safe&&completed.flushed&&completed.unmounted&&
        completed.guard_clean_readback&&completed.same_card_verified&&
        completed.exclusive_no_fault&&
        storage_boot_action(after)==StorageBootAction::START_ACQUISITION;
}
}
