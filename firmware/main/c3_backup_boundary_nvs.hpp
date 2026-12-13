#pragma once
#include "c3_backup_receipt_nvs.hpp"
namespace smartusb::c3 {
enum class BoundaryState { UNKNOWN, VALID, INVALID };
class BoundaryNvs {
public:
    static BoundaryState read(BackupBoundary &out){
        out={};nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return BoundaryState::UNKNOWN;
        if(e!=ESP_OK)return BoundaryState::INVALID;
        uint64_t word=0;e=nvs_get_u64(h,"backup_max_v1",&word);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return BoundaryState::UNKNOWN;
        return e==ESP_OK&&decode_boundary(word,out)?BoundaryState::VALID:BoundaryState::INVALID;
    }
    // A previous signed image may not understand the monotonic watermark.
    // Mark review BEFORE selecting any update when a legacy SMB history
    // exists. This key is intentionally ignored by older images and remains
    // set when returning to the new firmware, including partial legacy writes.
    static bool review_required(){
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return false;
        if(e!=ESP_OK)return true;
        uint64_t word=0;e=nvs_get_u64(h,"backup_review_v1",&word);nvs_close(h);
        return e!=ESP_ERR_NVS_NOT_FOUND&&(e!=ESP_OK||word!=review_clear);
    }
    static bool require_review(){return write_review(review_pending);}
    // Call only after explicit reconciliation of ALL prior destinations,
    // including incomplete publications. A last-success receipt is a floor,
    // never sufficient evidence by itself. Existing boundary never decreases.
    static bool reconcile(BackupBoundary next){
        if(!valid_boundary(next))return false;
        BackupBoundary old;
        const auto state=read(old);
        if(state==BoundaryState::INVALID||
           (state==BoundaryState::VALID&&next.through<old.through))return false;
        BackupReceipt receipt;
        const auto receipt_state=ReceiptNvs::read(receipt);
        if(receipt_state==ReceiptState::INVALID||
           (receipt_state==ReceiptState::VALID&&next.through<receipt.month))return false;
        if((state!=BoundaryState::VALID||next.through!=old.through)&&!write(next))return false;
        return !review_required()||write_review(review_clear);
    }
    static bool consistent(BackupBoundary &b){
        if(review_required()||read(b)!=BoundaryState::VALID)return false;
        BackupReceipt receipt;
        const auto state=ReceiptNvs::read(receipt);
        return state!=ReceiptState::INVALID&&
            (state!=ReceiptState::VALID||receipt.month<=b.through);
    }
    // Serialized SMB coordinator. Commit AND read back BEFORE any remote
    // mutation, including a partial upload. Old-month repeat copy is allowed.
    static bool begin_publication(const char *month){
        const int candidate=month_index(month);
        BackupBoundary old;
        if(candidate<12||!consistent(old))return false;
        return candidate<=old.through||write({candidate});
    }
private:
    static constexpr uint64_t review_pending=0x4333425200000001ull,review_clear=0x4333425200000002ull;
    static bool write_review(uint64_t word){
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_u64(h,"backup_review_v1",word);
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        if(e!=ESP_OK)return false;
        e=nvs_open("c3_config",NVS_READONLY,&h);if(e!=ESP_OK)return false;
        uint64_t checked=0;e=nvs_get_u64(h,"backup_review_v1",&checked);nvs_close(h);
        return e==ESP_OK&&checked==word;
    }
    static bool write(BackupBoundary b){
        const auto word=encode_boundary(b);if(!word)return false;
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_u64(h,"backup_max_v1",word);
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        BackupBoundary check;
        return e==ESP_OK&&read(check)==BoundaryState::VALID&&check.through==b.through;
    }
};
}
