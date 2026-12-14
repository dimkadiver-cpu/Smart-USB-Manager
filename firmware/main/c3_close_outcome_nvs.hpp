#pragma once
#include "c3_pc_card_record.hpp"
#include "c3_backup_policy.hpp"
#include "c3_storage_boot_policy.hpp"
#include "nvs.h"
namespace smartusb::c3 {
// One descriptive last-job checkpoint; never authorizes FAT, MSC or deletion.
enum class ClosePhase:uint8_t { PREPARING=1, READY=2, ARCHIVED=3, USB_RESTORED=4 };
struct CloseOutcome {
    ClosePhase phase=ClosePhase::PREPARING;
    PcCardIdentity cid{};
    char job[9]{};
    char month[8]{};
    bool valid()const{
        if(unsigned(phase)<1||unsigned(phase)>4||!cid.valid()||job[8]||month[7]||month_index(month)<0)return false;
        for(unsigned i=0;i<8;++i)if(!((job[i]>='0'&&job[i]<='9')||(job[i]>='a'&&job[i]<='f')))return false;
        return true;
    }
    bool same_job(const CloseOutcome &o)const{
        return cid==o.cid&&!std::memcmp(job,o.job,sizeof(job));
    }
    bool same(const CloseOutcome &o)const{
        return same_job(o)&&!std::memcmp(month,o.month,sizeof(month));
    }
};
using CloseBytes=std::array<uint8_t,52>;
inline bool encode_close_outcome(const CloseOutcome &o,CloseBytes &out){
    out={};if(!o.valid())return false;
    out[0]='C';out[1]='3';out[2]='J';out[3]=1;out[4]=uint8_t(o.phase);
    for(size_t i=0;i<o.cid.fields.size();++i)
        for(unsigned j=0;j<4;++j)out[8+i*4+j]=uint8_t(o.cid.fields[i]>>(8*j));
    for(size_t i=0;i<o.cid.name.size();++i)out[28+i]=o.cid.name[i];
    std::memcpy(out.data()+36,o.job,8);std::memcpy(out.data()+44,o.month,7);
    return true;
}
inline bool decode_close_outcome(const CloseBytes &in,CloseOutcome &out){
    out={};if(in[0]!='C'||in[1]!='3'||in[2]!='J'||in[3]!=1||in[5]||in[6]||in[7]||in[51])return false;
    CloseOutcome o;o.phase=static_cast<ClosePhase>(in[4]);
    for(size_t i=0;i<o.cid.fields.size();++i)
        for(unsigned j=0;j<4;++j)o.cid.fields[i]|=uint32_t(in[8+i*4+j])<<(8*j);
    for(size_t i=0;i<o.cid.name.size();++i)o.cid.name[i]=in[28+i];
    std::memcpy(o.job,in.data()+36,8);std::memcpy(o.month,in.data()+44,7);
    CloseBytes check{};if(!encode_close_outcome(o,check)||check!=in)return false;
    out=o;return true;
}
enum class CloseLoad { ABSENT, VALID, INVALID };
// Automatic recovery must also agree with the durable acceptance/cleanup
// checkpoint. No last outcome or another card is fine only for NO_PENDING.
// A pre-admission receipt can coexist with a verified READY/DONE disk job.
inline bool auto_recovery_outcome_allowed(RecoveryWork work,const char *job,CloseLoad state,
    const CloseOutcome &o,const PcCardIdentity &cid){
    if(state==CloseLoad::INVALID)return false;
    const bool same_card=state==CloseLoad::VALID&&o.valid()&&o.cid==cid;
    if(work==RecoveryWork::NO_PENDING)return !same_card||o.phase!=ClosePhase::READY;
    if(!same_card||!job||std::strcmp(job,o.job))return false;
    switch(work){
        case RecoveryWork::READY:return o.phase==ClosePhase::PREPARING||o.phase==ClosePhase::READY;
        case RecoveryWork::DONE:return o.phase==ClosePhase::PREPARING||o.phase==ClosePhase::READY||o.phase==ClosePhase::ARCHIVED;
        case RecoveryWork::CLEANUP:return o.phase==ClosePhase::ARCHIVED;
        default:return false;
    }
}
inline const char *close_phase_name(ClosePhase p){
    switch(p){
        case ClosePhase::PREPARING:return "PREPARING";
        case ClosePhase::READY:return "READY";
        case ClosePhase::ARCHIVED:return "ARCHIVED";
        case ClosePhase::USB_RESTORED:return "USB_RESTORED";
    }
    return "UNKNOWN";
}
// RAM-only diagnostic for the last save; never used to authorize storage.
struct CloseNvsDiagnostic {
    const char *reason="NONE";
    esp_err_t error=ESP_OK;
};
class CloseOutcomeNvs {
    inline static CloseNvsDiagnostic last_{};
    static bool fail(const char *reason,esp_err_t error=ESP_OK){
        last_={reason,error};return false;
    }
public:
    static CloseNvsDiagnostic last_save_diagnostic(){return last_;}
    static CloseLoad read(CloseOutcome &out,CloseNvsDiagnostic *detail=nullptr){
        if(detail)*detail={};
        out={};nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return CloseLoad::ABSENT;
        if(e!=ESP_OK){if(detail)*detail={"READ_OPEN_FAILED",e};return CloseLoad::INVALID;}
        CloseBytes b{};size_t n=b.size();
        e=nvs_get_blob(h,"close_last_v1",b.data(),&n);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return CloseLoad::ABSENT;
        if(e!=ESP_OK){if(detail)*detail={"READ_BLOB_FAILED",e};return CloseLoad::INVALID;}
        if(n!=b.size()){if(detail)*detail={"RECORD_LENGTH_INVALID",ESP_OK};return CloseLoad::INVALID;}
        if(!decode_close_outcome(b,out)){if(detail)*detail={"RECORD_DECODE_INVALID",ESP_OK};return CloseLoad::INVALID;}
        return CloseLoad::VALID;
    }
    // Only the archive coordinator calls this after verified checkpoints.
    // A replay of the same job must never lower its descriptive phase.
    static bool save(CloseOutcome next){
        last_={};
        if(!next.cid.valid())return fail("CARD_IDENTITY_INVALID");
        CloseBytes b{};if(!encode_close_outcome(next,b))return fail("OUTCOME_INVALID");
        CloseOutcome old;CloseNvsDiagnostic detail;
        const auto state=read(old,&detail);
        if(state==CloseLoad::INVALID)return fail(detail.reason,detail.error);
        if(state==CloseLoad::VALID&&old.same_job(next)){
            if(!old.same(next))return fail("JOB_MONTH_CONFLICT");
            if(unsigned(old.phase)>=unsigned(next.phase)){last_={"OK",ESP_OK};return true;}
        }
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return fail("WRITE_OPEN_FAILED",e);
        e=nvs_set_blob(h,"close_last_v1",b.data(),b.size());
        if(e!=ESP_OK){nvs_close(h);return fail("WRITE_BLOB_FAILED",e);}
        e=nvs_commit(h);nvs_close(h);
        if(e!=ESP_OK)return fail("COMMIT_FAILED",e);
        CloseOutcome check;CloseBytes encoded{};
        const auto verified=read(check,&detail);
        if(verified!=CloseLoad::VALID)return fail("READBACK_INVALID",detail.error);
        if(!encode_close_outcome(check,encoded)||encoded!=b)return fail("READBACK_MISMATCH");
        last_={"OK",ESP_OK};return true;
    }
};
}
