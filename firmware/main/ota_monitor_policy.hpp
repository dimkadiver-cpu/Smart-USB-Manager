#pragma once
#include <cstdint>
#include <cstring>
#include "ota_boot_record.hpp"
#include "maintenance.hpp"
#include "c3_access_policy.hpp"

namespace smartusb::c3::ota_monitor {
// Descriptive state only. The caller serializes access and owns all actual
// authorization, flash, boot and HOLD decisions. Never use as an interlock.
enum class Source : uint8_t { UNKNOWN, MANUAL, GITHUB };
enum class Phase : uint8_t { IDLE, HOLD_UNKNOWN, PREPARING, FETCH_MANIFEST,
    CONNECTING, TRANSFERRING, VERIFYING, VERIFIED, REBOOT_SELECTED,
    PENDING_VERIFY, CONFIRMED, ROLLED_BACK, INTERRUPTED, FAILED, CANCELED,
    CLEANUP_REQUIRED, RELEASED, BOOTSTRAP_REQUIRED, ERROR };
enum class Error : uint8_t { NONE, RESOURCE, TRANSPORT, CLOCK, GUARD, TIMEOUT,
    MANIFEST, WRITE, VERIFY, CLEANUP, CANCELED };
struct Snapshot {
    static constexpr unsigned schema=1;
    uint64_t op_id=0, seq=0;
    Source source=Source::UNKNOWN;
    Phase phase=Phase::IDLE;
    Error error=Error::NONE;
    bool active=false, cancel_requested=false, progress_known=false;
    uint32_t bytes_written=0, bytes_total=0;
    char running_version[32]{},target_version[32]{};
    int percent() const {
        return progress_known&&bytes_total&&bytes_written<=bytes_total?
            static_cast<int>(uint64_t(bytes_written)*100/bytes_total):-1;
    }
};
inline bool copy_version(char (&out)[32],const char *v,size_t capacity){
    if(!ota_version_c3_integrated(v,capacity))return false;
    const size_t n=std::strlen(v);
    if(n>=sizeof(out))return false;
    std::memset(out,0,sizeof(out));std::memcpy(out,v,n);return true;
}
class Model {
public:
    Snapshot snapshot() const{return s_;}
    bool begin(uint64_t id,Source source,uint32_t total,const char *running,size_t rn,
               const char *target=nullptr,size_t tn=0){
        if(s_.active||!id||id==s_.op_id||!valid_ota_size(total)||
           (source!=Source::MANUAL&&source!=Source::GITHUB))return false;
        Snapshot next{};
        if(!copy_version(next.running_version,running,rn))return false;
        if(source==Source::GITHUB){
            if(!copy_version(next.target_version,target,tn)||!std::strcmp(next.running_version,next.target_version))return false;
        }else if(target||tn)return false;
        next.op_id=id;next.seq=1;next.source=source;next.phase=Phase::PREPARING;
        next.active=true;next.progress_known=true;next.bytes_total=total;s_=next;return true;
    }
    bool fetching(uint64_t id){return transition(id,Phase::PREPARING,Phase::FETCH_MANIFEST,Source::GITHUB);}
    bool connecting(uint64_t id){return transition(id,Phase::FETCH_MANIFEST,Phase::CONNECTING,Source::GITHUB);}
    bool receiving(uint64_t id){
        if(!matches(id)||s_.cancel_requested)return false;
        if((s_.source==Source::MANUAL&&s_.phase!=Phase::PREPARING)||
           (s_.source==Source::GITHUB&&s_.phase!=Phase::CONNECTING))return false;
        s_.phase=Phase::TRANSFERRING;changed();return true;
    }
    // Call only AFTER OtaStage::write returned true. An in-flight accepted write
    // may complete after a cancel request; count it, but never promote to verified.
    bool wrote(uint64_t id,size_t n){
        if(!matches(id)||s_.phase!=Phase::TRANSFERRING||!n||n>ota_chunk_bytes||
           n>s_.bytes_total-s_.bytes_written)return false;
        s_.bytes_written+=static_cast<uint32_t>(n);changed();return true;
    }
    bool verifying(uint64_t id){
        if(!matches(id)||s_.cancel_requested||s_.phase!=Phase::TRANSFERRING||
           s_.bytes_written!=s_.bytes_total)return false;
        s_.phase=Phase::VERIFYING;changed();return true;
    }
    bool request_cancel(uint64_t id){
        if(!matches(id)||s_.phase==Phase::CLEANUP_REQUIRED)return false;
        if(!s_.cancel_requested){s_.cancel_requested=true;changed();}return true;
    }
    // Called at serialized handback, after cleanup and final real guard/verification.
    // Returning false never authorizes or aborts flash; coordinator must reconcile.
    bool verified(uint64_t id,const char *actual,size_t n,bool evidence_ok){
        if(!matches(id)||s_.cancel_requested||s_.phase!=Phase::VERIFYING||!evidence_ok)return false;
        char version[32]{};if(!copy_version(version,actual,n))return false;
        if(s_.source==Source::GITHUB&&std::strcmp(s_.target_version,version))return false;
        std::memcpy(s_.target_version,version,sizeof(version));
        s_.active=false;s_.phase=Phase::VERIFIED;changed();return true;
    }
    bool failed(uint64_t id,Error error,bool cleanup_confirmed){
        if(!matches(id)||error==Error::NONE)return false;
        if(!cleanup_confirmed){s_.phase=Phase::CLEANUP_REQUIRED;s_.error=Error::CLEANUP;changed();return true;}
        s_.active=false;s_.error=error;
        s_.phase=error==Error::CANCELED?Phase::CANCELED:Phase::FAILED;changed();return true;
    }
    // New boot: no invented operation, source, byte count or success. Call only
    // from boot reconciliation with an observed controller disposition.
    bool restore(BootDisposition d,MaintenanceState m,const char *running,size_t n){
        if(s_.active)return false;
        Snapshot next{};
        if(!copy_version(next.running_version,running,n))return false;
        if(m==MaintenanceState::ERROR)next.phase=Phase::ERROR;
        else switch(d){
            case BootDisposition::READY:
                next.phase=m==MaintenanceState::IDLE?Phase::IDLE:m==MaintenanceState::HOLD?Phase::HOLD_UNKNOWN:Phase::ERROR;break;
            case BootDisposition::BOOTSTRAP_REQUIRED:next.phase=Phase::BOOTSTRAP_REQUIRED;break;
            case BootDisposition::REBOOT_SELECTED:next.phase=Phase::REBOOT_SELECTED;break;
            case BootDisposition::PENDING_BOOTSTRAP:case BootDisposition::PENDING_UPDATE:next.phase=Phase::PENDING_VERIFY;break;
            case BootDisposition::CONFIRMED:next.phase=Phase::CONFIRMED;break;
            case BootDisposition::ROLLED_BACK:next.phase=Phase::ROLLED_BACK;break;
            case BootDisposition::INTERRUPTED:next.phase=Phase::INTERRUPTED;break;
            default:next.phase=Phase::ERROR;break;
        }
        s_=next;return true;
    }
private:
    Snapshot s_{};
    bool matches(uint64_t id)const{return s_.active&&id&&s_.op_id==id;}
    void changed(){++s_.seq;}
    bool transition(uint64_t id,Phase from,Phase to,Source src){
        if(!matches(id)||s_.cancel_requested||s_.source!=src||s_.phase!=from)return false;
        s_.phase=to;changed();return true;
    }
};
// LCD labels use the panel's ASCII 3x5 glyphs, with no sensitive fields.
inline const char *lcd_label(Phase p,Source source){
    switch(p){
        case Phase::PREPARING:return "PREPARA";
        case Phase::FETCH_MANIFEST:return "PREPARAZIONE";
        case Phase::CONNECTING:return "CONNESSIONE";
        case Phase::TRANSFERRING:return source==Source::MANUAL?"CARICAMENTO":"DOWNLOAD";
        case Phase::VERIFYING:return "VERIFICA";
        case Phase::VERIFIED:return "VERIFICATO";
        case Phase::REBOOT_SELECTED:return "RIAVVIO";
        case Phase::PENDING_VERIFY:return "CONTROLLO";
        case Phase::CONFIRMED:return "MEMORIA";
        case Phase::RELEASED:return "ACQUISIZIONE";
        case Phase::ROLLED_BACK:return "ROLLBACK";
        case Phase::INTERRUPTED:return "INTERROTTO";
        case Phase::FAILED:case Phase::ERROR:case Phase::CLEANUP_REQUIRED:return "ERRORE";
        case Phase::CANCELED:return "ANNULLATO";
        case Phase::BOOTSTRAP_REQUIRED:return "CONVALIDA DA WEB";
        default:return "MANUTENZIONE";
    }
}
inline bool lcd_warning(Phase p){
    return p==Phase::FAILED||p==Phase::ERROR||p==Phase::CLEANUP_REQUIRED||p==Phase::ROLLED_BACK||p==Phase::INTERRUPTED;
}
// Bootstrap retains its exceptional explicit confirmation. A READY/HOLD
// with confirmed firmware and pending durable handback checks storage locally.
inline const char *lcd_operational_label(const Snapshot &s,bool bootstrap,bool waiting_storage,bool selection_failed){
    if(selection_failed)return "CONTROLLA WEB";
    if(s.phase==Phase::PENDING_VERIFY&&bootstrap)return "CONVALIDA DA WEB";
    if(waiting_storage)return "ATTESA MEMORIA";
    return lcd_label(s.phase,s.source);
}
inline int lcd_progress(const Snapshot &s){
    return s.phase==Phase::TRANSFERRING?s.percent():-1;
}
// A busy-route result is only a dispatch decision, never authentication.
// FAST_READ requires a dedicated implementation; do not invoke legacy GET.
enum class BusyRoute { DENY, READ, FAST_READ, SESSION, CANCEL };
inline BusyRoute busy_route(Method method,const char *path){
    if(!path)return BusyRoute::DENY;
    const auto is=[path](const char *p){return std::strcmp(path,p)==0;};
    if(method==Method::GET){
        if(is("/api/admin/firmware")||is("/api/status"))return BusyRoute::FAST_READ;
        if(is("/")||is("/report")||is("/api/c3/challenge")||is("/api/admin/status"))return BusyRoute::READ;
    }else if(method==Method::POST){
        if(is("/api/admin/logout"))return BusyRoute::SESSION;
        if(is("/api/admin/firmware/cancel"))return BusyRoute::CANCEL;
    }
    return BusyRoute::DENY;
}
// Correlation for a single bounded guard RPC. Caller holds the short mailbox
// lock, performs real checks outside it, and discards late replies. No pointers
// to worker stack and no reuse of an earlier successful reply.
class GuardTicket {
public:
    bool begin(uint64_t job,uint64_t seq,uint64_t now,uint64_t timeout){
        if(pending_||!job||!seq||!timeout||now>UINT64_MAX-timeout)return false;
        if(job==job_&&seq<=seq_)return false;
        job_=job;seq_=seq;deadline_=now+timeout;pending_=true;answered_=false;ok_=false;return true;
    }
    bool answer(uint64_t job,uint64_t seq,uint64_t now,bool ok){
        if(!match(job,seq)||answered_||now>=deadline_)return false;
        answered_=true;ok_=ok;return true;
    }
    bool consume(uint64_t job,uint64_t seq,uint64_t now){
        if(!match(job,seq))return false;
        const bool ok=answered_&&ok_&&now<deadline_;pending_=false;return ok;
    }
private:
    uint64_t job_=0,seq_=0,deadline_=0;
    bool pending_=false,answered_=false,ok_=false;
    bool match(uint64_t j,uint64_t s)const{return pending_&&j==job_&&s==seq_;}
};
}
