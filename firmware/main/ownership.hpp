#pragma once
#include <cstdint>

namespace smartusb {
enum class Owner { NONE, USB_HOST, FIRMWARE };

// Called by one serialized control context. No hardware callback grants ownership.
class Ownership {
public:
    Owner owner() const { return owner_; }
    bool busy() const { return io_ || quiescing_ || pending_ != Owner::NONE; }
    bool failed() const { return failed_; }
    uint32_t begin(Owner target, bool host_ejected = false) {
        if (failed_ || busy() || target == Owner::NONE || target == owner_) return 0;
        if (target == Owner::FIRMWARE && (owner_ != Owner::USB_HOST || !host_ejected)) return 0;
        owner_ = Owner::NONE;
        pending_ = target;
        if (++generation_ == 0) ++generation_;
        return generation_;
    }
    bool complete(uint32_t token, Owner observed, bool success) {
        if (failed_ || pending_ == Owner::NONE || token != generation_) return false;
        if (!success || observed != pending_) { fault(); return false; }
        owner_ = pending_;
        pending_ = Owner::NONE;
        return true;
    }
    // Explicit FIRMWARE -> NONE transition for maintenance. No USB-host
    // path; NONE is confirmed only after exclusive FAT unmount succeeds.
    uint32_t begin_quiesce() {
        if(failed_||busy()||owner_!=Owner::FIRMWARE)return 0;
        owner_=Owner::NONE;quiescing_=true;
        if(++generation_==0)++generation_;
        return generation_;
    }
    bool complete_quiesce(uint32_t token,bool unmounted){
        if(failed_||!quiescing_||token!=generation_)return false;
        if(!unmounted){fault();return false;}
        quiescing_=false;return true;
    }
    bool begin_io() {
        if (failed_ || busy() || owner_ != Owner::FIRMWARE) return false;
        io_ = true;
        return true;
    }
    void end_io() { io_ = false; }
    void fault() { owner_ = pending_ = Owner::NONE; quiescing_=false; failed_ = true; }
private:
    Owner owner_ = Owner::NONE;
    Owner pending_ = Owner::NONE;
    uint32_t generation_ = 0;
    bool io_ = false;
    bool quiescing_ = false;
    bool failed_ = false;
};
}
