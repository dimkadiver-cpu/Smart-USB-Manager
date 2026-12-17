#pragma once
#include "c3_ota_trial_record.hpp"
#include "nvs.h"

namespace smartusb::c3 {
// SPEC09: current identity is independent of historical predecessor metadata.
// Persistence is not authentication. Only a verified admission controller may
// call save_verified; this record alone never authorizes boot or storage.
class CurrentImageNvs {
public:
    static ExpectedState read(ExpectedImage &out){
        out={};nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return ExpectedState::ABSENT;
        if(e!=ESP_OK)return ExpectedState::INVALID;
        ExpectedBytes b{};size_t n=b.size();
        e=nvs_get_blob(h,"ota_current_v1",b.data(),&n);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return ExpectedState::ABSENT;
        return e==ESP_OK&&n==b.size()&&decode_expected(b,out)&&
            out.kind==ExpectedKind::UPDATE?ExpectedState::VALID:ExpectedState::INVALID;
    }
    static bool save_verified(const ExpectedImage &next){
        if(!next.valid()||next.kind!=ExpectedKind::UPDATE)return false;
        ExpectedImage old;const auto state=read(old);
        if(state==ExpectedState::INVALID)return false;
        if(state==ExpectedState::VALID&&old==next)return true;
        const auto b=encode_expected(next);
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_blob(h,"ota_current_v1",b.data(),b.size());
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        ExpectedImage check;
        return e==ESP_OK&&read(check)==ExpectedState::VALID&&check==next;
    }
};
// Single serialized OTA coordinator. Commit and readback; never erase
// an invalid record or treat a failed read as ABSENT.
class TrialNvs {
public:
    static TrialLoad read(TrialRecord &out){
        out={};nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return TrialLoad::ABSENT;
        if(e!=ESP_OK)return TrialLoad::INVALID;
        TrialBytes b{};size_t n=b.size();
        e=nvs_get_blob(h,"ota_trial_v1",b.data(),&n);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return TrialLoad::ABSENT;
        return e==ESP_OK&&n==b.size()&&decode_trial(b,out)?TrialLoad::VALID:TrialLoad::INVALID;
    }
    static bool save(const TrialRecord &next){
        TrialRecord old;const auto state=read(old);
        if(!trial_transition(state,old,next))return false;
        if(state==TrialLoad::VALID&&old==next)return true;
        return persist(next);
    }
    // Must run under the serialized OTA coordinator, or before boot enables
    // storage/HTTP. A missing record is legacy; unreadable is not absent.
    // Once RELEASED is durable, consume before storage startup or a new HOLD.
    static bool consume_handback(){
        TrialRecord r;const auto state=read(r);
        if(state==TrialLoad::ABSENT)return true;
        if(state!=TrialLoad::VALID)return false;
        if(!r.auto_handback())return true;
        r.state=r.state==TrialState::ABORTED_HAND_BACK?TrialState::ABORTED:TrialState::ACCEPTED;
        return save(r);
    }
    // Explicit, authenticated service only. Never seed the independent
    // current-image record from the serial image being reconciled, even if
    // its digest matches a browser input. Missing/invalid proof fails closed.
    static bool reconcile_serial(const TrialRecord &observed,const ExpectedImage &actual){
        ExpectedImage known;
        const auto evidence=CurrentImageNvs::read(known);
        if(!serial_identity_previously_verified(evidence,known,actual))return false;
        TrialRecord old,next;
        if(read(old)!=TrialLoad::VALID||!(old==observed)||!serial_reconciled_record(old,actual,next))return false;
        return persist(next);
    }
private:
    static bool persist(const TrialRecord &next){
        const auto b=encode_trial(next);
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_blob(h,"ota_trial_v1",b.data(),b.size());
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        TrialRecord check;
        return e==ESP_OK&&read(check)==TrialLoad::VALID&&check==next;
    }
};
}
