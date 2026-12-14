#pragma once
#include <cstdint>
namespace smartusb::c3::next {
// Pure design-gate policy for SPEC 07. Not a driver or authorization.
// All evidence must be supplied by a serialized, exclusive coordinator.
enum class Boot { WAIT_SD, BLOCK_OTA, BLOCK_STORAGE, INSPECT, RECOVER, START_USB };
enum class Work { UNKNOWN, NONE, PREPARING, READY, DONE, CLEANUP, AMBIGUOUS };
struct StorageFacts {
    bool ota_ready=false, released=false, guard_valid=false, commissioned=false;
    bool sd_present=false, exclusive=false, compatible=false, inspected=false;
    bool interrupted=false, audit_verified=false, session_valid=false;
    bool work_verified=false, flush_ok=false, unmount_ok=false, clean_readback=false;
    Work work=Work::UNKNOWN;
};
constexpr Boot storage_decision(const StorageFacts &f){
    if(!f.ota_ready||!f.released)return Boot::BLOCK_OTA;
    if(!f.guard_valid||!f.commissioned||!f.exclusive)return Boot::BLOCK_STORAGE;
    if(!f.sd_present)return Boot::WAIT_SD;
    if(!f.session_valid)return Boot::BLOCK_STORAGE;
    if(!f.inspected)return Boot::INSPECT;
    if(!f.compatible||(f.interrupted&&!f.audit_verified))return Boot::BLOCK_STORAGE;
    if(f.work==Work::UNKNOWN||f.work==Work::PREPARING||f.work==Work::AMBIGUOUS||!f.work_verified)
        return Boot::BLOCK_STORAGE;
    if(f.work!=Work::NONE)return Boot::RECOVER;
    return f.flush_ok&&f.unmount_ok&&f.clean_readback?Boot::START_USB:Boot::INSPECT;
}
enum class Replay { BLOCK, NEW_JOB, RESUME_DISK, ALREADY_COMPLETE };
enum class Receipt { ABSENT, MATCH, CONFLICT, INVALID };
constexpr Replay replay_decision(Work work,Receipt receipt,bool disk_verified){
    if(!disk_verified||receipt==Receipt::INVALID||receipt==Receipt::CONFLICT)return Replay::BLOCK;
    if(work==Work::NONE)return receipt==Receipt::MATCH?Replay::ALREADY_COMPLETE:Replay::NEW_JOB;
    if(work==Work::READY&&receipt==Receipt::ABSENT)return Replay::RESUME_DISK;
    if(work==Work::DONE)return Replay::RESUME_DISK;
    if(work==Work::CLEANUP&&receipt==Receipt::MATCH)return Replay::RESUME_DISK;
    return Replay::BLOCK;
}
constexpr bool valid_timeout(unsigned minutes){
    return minutes==0||minutes==5||minutes==10||minutes==15||minutes==30||minutes==60;
}
enum class Timeout { DISABLED, WAIT, WARN, DEFER, RETURN };
class ConsultationTimer {
    uint64_t last_=0;
    uint32_t generation_=0;
    unsigned minutes_=0;
    bool active_=false;
public:
    bool start(uint32_t generation,uint64_t now,unsigned minutes){
        if(!generation||!valid_timeout(minutes))return false;
        generation_=generation;last_=now;minutes_=minutes;active_=true;return true;
    }
    void stop(){active_=false;}
    uint64_t remaining(uint64_t now)const{
        if(!active_||!minutes_||now<last_)return 0;
        const uint64_t elapsed=now-last_,limit=uint64_t(minutes_)*60000;
        return elapsed>=limit?0:limit-elapsed;
    }
    // Only the adapter calls this after actual authorized operator activity.
    bool activity(uint32_t generation,uint64_t now,bool significant){
        if(!active_||!significant||generation!=generation_||now<last_)return false;
        last_=now;return true;
    }
    Timeout decision(uint64_t now,bool consulting,bool busy,bool work_safe,bool maintenance)const{
        if(!active_||!minutes_||!consulting)return Timeout::DISABLED;
        if(now<last_)return Timeout::DEFER;
        const uint64_t elapsed=now-last_, limit=uint64_t(minutes_)*60000;
        if(elapsed<limit)return limit-elapsed<=60000?Timeout::WARN:Timeout::WAIT;
        return busy||!work_safe||maintenance?Timeout::DEFER:Timeout::RETURN;
    }
};
}
