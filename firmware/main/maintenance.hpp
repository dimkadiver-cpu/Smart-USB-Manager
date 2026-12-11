#pragma once
#include <cstdint>
#include "ownership.hpp"

namespace smartusb {
// Pure policy, NOT a storage driver. All calls must run in the serialized
// coordinator. Evidence below is produced by trusted adapters, not HTTP inputs.
enum class BootInterlock { ABSENT, RELEASED, HOLD, INVALID };
enum class MaintenanceState { IDLE, HOLD, RECEIVING, VERIFIED, COMMITTED,
                              PENDING_VERIFY, VALID, ROLLED_BACK, ERROR };
struct MaintenanceFacts {
    Owner owner = Owner::NONE;
    bool busy = false;
    bool fault = false;
    bool unfinished_work = false;
    bool host_release_verified = false;
    bool msc_stopped = false;
    bool fat_unmounted = false;
};
class Maintenance {
public:
    Maintenance(bool ota_profile, BootInterlock record, bool pending_verify) {
        // Even the first OTA boot starts held; only explicit reconciliation releases.
        if (record == BootInterlock::INVALID ||
            (pending_verify && record != BootInterlock::HOLD))
            state_ = MaintenanceState::ERROR;
        else if (pending_verify) state_ = MaintenanceState::PENDING_VERIFY;
        else if (record == BootInterlock::HOLD ||
                 (ota_profile && record == BootInterlock::ABSENT))
            state_ = MaintenanceState::HOLD;
    }
    MaintenanceState state() const { return state_; }
    bool blocks_storage() const { return state_ != MaintenanceState::IDLE; }
    uint32_t generation() const { return generation_; }
    // HOLD must have been durably committed and read back by the adapter.
    bool enter(const MaintenanceFacts &f, bool durable_hold) {
        if (state_ != MaintenanceState::IDLE || !entry_safe(f)) return false;
        if (!durable_hold) { state_ = MaintenanceState::ERROR; return false; }
        new_generation();
        state_ = MaintenanceState::HOLD;
        return true;
    }
    // This generation is process-local, not an HTTP authorization token.
    // Adapters must bind it to a new boot/session nonce; after reboot, old
    // external tokens must be rejected even if the generation repeats.
    // Resume requires fresh trusted re-evaluation.
    bool resume_hold(const MaintenanceFacts &f, bool durable_hold) {
        if (state_ != MaintenanceState::HOLD || generation_ != 0 ||
            !entry_safe(f) || !durable_hold) return false;
        new_generation();
        return true;
    }
    bool start_receive(uint32_t token, const MaintenanceFacts &f) {
        if (!matches(token, MaintenanceState::HOLD) || !quiescent(f)) return false;
        state_ = MaintenanceState::RECEIVING;
        return true;
    }
    bool verify(uint32_t token, bool image_verified) {
        if (!matches(token, MaintenanceState::RECEIVING)) return false;
        state_ = image_verified ? MaintenanceState::VERIFIED : MaintenanceState::HOLD;
        if (!image_verified) generation_ = 0;
        return image_verified;
    }
    bool commit(uint32_t token, const MaintenanceFacts &f, bool durable_expected,
                bool boot_selected) {
        if (!matches(token, MaintenanceState::VERIFIED) || !quiescent(f)) return false;
        // Caller must persist expected slot/hash BEFORE selection. If either
        // operation fails the adapter reconciles; no automatic release or reboot.
        if (!durable_expected || !boot_selected) {
            state_ = MaintenanceState::ERROR;
            return false;
        }
        state_ = MaintenanceState::COMMITTED;
        return true;
    }
    // First-slot bootstrap is distinct from an uploaded image; caller must
    // verify A and an absent native state before selecting it.
    bool bootstrap_commit(uint32_t token, const MaintenanceFacts &f, bool durable_expected,
                          bool boot_selected) {
        if (!matches(token, MaintenanceState::HOLD) || !quiescent(f)) return false;
        if (!durable_expected || !boot_selected) {
            state_ = MaintenanceState::ERROR;
            return false;
        }
        state_ = MaintenanceState::COMMITTED;
        return true;
    }
    bool cancel(uint32_t token, bool ota_aborted) {
        if (!token || token != generation_ ||
            (state_ != MaintenanceState::HOLD && state_ != MaintenanceState::RECEIVING &&
             state_ != MaintenanceState::VERIFIED)) return false;
        state_ = ota_aborted ? MaintenanceState::HOLD : MaintenanceState::ERROR;
        generation_ = 0;
        return ota_aborted;
    }
    bool confirm(bool self_tests_ok, bool authenticated_reconnect, bool native_valid) {
        if (state_ != MaintenanceState::PENDING_VERIFY ||
            !self_tests_ok || !authenticated_reconnect) return false;
        state_ = native_valid ? MaintenanceState::VALID : MaintenanceState::ERROR;
        return native_valid;
    }
    void rolled_back() {
        // Adapter calls only after reconciling actual native OTA state.
        if (state_ == MaintenanceState::HOLD) state_ = MaintenanceState::ROLLED_BACK;
    }
    bool release(const MaintenanceFacts &f, bool staging_cleared, bool durable_release) {
        if (state_ != MaintenanceState::HOLD && state_ != MaintenanceState::VALID &&
            state_ != MaintenanceState::ROLLED_BACK) return false;
        if (!quiescent(f) || !staging_cleared) return false;
        if (!durable_release) { state_ = MaintenanceState::ERROR; return false; }
        state_ = MaintenanceState::IDLE;
        generation_ = 0;
        return true;
    }
    bool retain_hold_after_terminal(const MaintenanceFacts &f,bool durable_hold,bool record_cleared) {
        if ((state_ != MaintenanceState::HOLD && state_ != MaintenanceState::VALID &&
             state_ != MaintenanceState::ROLLED_BACK) || !quiescent(f) || !durable_hold || !record_cleared)
            return false;
        state_ = MaintenanceState::HOLD;
        generation_ = 0;
        return true;
    }
    void fault() { state_ = MaintenanceState::ERROR; generation_ = 0; }
private:
    MaintenanceState state_ = MaintenanceState::IDLE;
    uint32_t generation_ = 0;
    uint32_t counter_ = 0;
    void new_generation() { if (++counter_ == 0) ++counter_; generation_ = counter_; }
    bool matches(uint32_t t, MaintenanceState s) const {
        return t != 0 && t == generation_ && state_ == s;
    }
    static bool entry_safe(const MaintenanceFacts &f) {
        return f.owner != Owner::USB_HOST && !f.busy && !f.fault &&
               !f.unfinished_work && f.host_release_verified && f.msc_stopped;
    }
    static bool quiescent(const MaintenanceFacts &f) {
        return entry_safe(f) && f.fat_unmounted && f.owner == Owner::NONE;
    }
};
}
