#pragma once
#include "c3_pc_card_record.hpp"
#include "nvs.h"
namespace smartusb::c3 {
enum class PcRecordLoad { ABSENT, VALID, INVALID };
// For the existing explicitly inspected ADMIN recovery only. No automatic
// storage release. QUALIFIED + CONSULTING guard can result from a cut after
// unmount and record commit but before the guard becomes CLEAN.
inline bool pc_manual_recovery_identity_allowed(PcRecordLoad loaded,const PcCardRecord &r,
    const PcImageId &image,const PcCardIdentity &cid,bool pc_marker){
    if(loaded==PcRecordLoad::ABSENT)return true; // legacy inspected path
    if(loaded!=PcRecordLoad::VALID||!r.valid())return false;
    if(r.state==PcCardState::REVOKED)return true; // legacy/unqualified inspected path
    return pc_marker&&(r.matches(PcCardState::CONSULTING,image,cid)||
                       r.matches(PcCardState::QUALIFIED,image,cid)||
                       r.matches(PcCardState::UNMOUNTED,image,cid));
}
class PcCardNvs {
public:
    static PcRecordLoad read(PcCardRecord &out){
        out={};nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return PcRecordLoad::ABSENT;
        if(e!=ESP_OK)return PcRecordLoad::INVALID;
        PcCardBytes b{};size_t n=b.size();
        e=nvs_get_blob(h,"pc_card_v1",b.data(),&n);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return PcRecordLoad::ABSENT;
        return e==ESP_OK&&n==b.size()&&decode_pc_card(b,out)?PcRecordLoad::VALID:PcRecordLoad::INVALID;
    }
    // Serialized coordinator only. Avoid extra writes on ordinary boots.
    static bool save(const PcCardRecord &r){
        PcCardBytes b{};if(!encode_pc_card(r,b))return false;
        PcCardRecord old;PcCardBytes old_bytes{};
        if(read(old)==PcRecordLoad::VALID&&encode_pc_card(old,old_bytes)&&old_bytes==b)return true;
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_blob(h,"pc_card_v1",b.data(),b.size());
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        PcCardRecord check;PcCardBytes checked{};
        return e==ESP_OK&&read(check)==PcRecordLoad::VALID&&encode_pc_card(check,checked)&&checked==b;
    }
    static bool revoke(){
        PcCardRecord old;const auto state=read(old);
        if(state==PcRecordLoad::ABSENT)return true;
        return save({});
    }
};
}
