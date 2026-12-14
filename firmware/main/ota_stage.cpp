#include "ota_stage.hpp"
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#include <cstring>
#include <new>
#include "esp_image_format.h"
#include "esp_app_desc.h"
#include "ota_expected_nvs.hpp"
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_ota_trial_nvs.hpp"
#endif

namespace smartusb {
namespace {
bool quiescent(const MaintenanceFacts &f){
    return f.owner==Owner::NONE&&!f.busy&&!f.fault&&!f.unfinished_work&&
        f.host_release_verified&&f.msc_stopped&&f.fat_unmounted;
}
bool slot(const esp_partition_t *p){
    return p&&p->type==ESP_PARTITION_TYPE_APP&&p->size==ota_slot_bytes&&
        ((p->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_0&&p->address==0x10000)||
         (p->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_1&&p->address==0x310000));
}
bool contract(const esp_partition_t *p){
    esp_app_desc_t desc{};
    return esp_ota_get_partition_description(p,&desc)==ESP_OK&&
        std::strncmp(desc.project_name,"smart_usb_manager",sizeof(desc.project_name))==0&&
        ota_version_contract(desc.version,sizeof(desc.version));
}
const esp_partition_t *inactive(){
    const auto *running=esp_ota_get_running_partition();
    const auto *boot=esp_ota_get_boot_partition();
    esp_ota_img_states_t state{};
    if(!slot(running)||!boot||boot->address!=running->address||
       esp_ota_get_state_partition(running,&state)!=ESP_OK||state!=ESP_OTA_IMG_VALID||
       !contract(running))return nullptr;
    const auto *next=esp_ota_get_next_update_partition(running);
    return slot(next)&&next->address!=running->address?next:nullptr;
}
bool digest_partition(const esp_partition_t *p,size_t length,uint8_t (&digest)[32]){
    // Fixed buffer, not the entire image. Use heap to avoid HTTPS stack growth.
    auto *buf=new(std::nothrow) uint8_t[ota_chunk_bytes];
    if(!buf)return false;
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
    bool ok=mbedtls_sha256_starts(&ctx,0)==0;
    for(size_t pos=0;ok&&pos<length;pos+=ota_chunk_bytes){
        const size_t n=length-pos<ota_chunk_bytes?length-pos:ota_chunk_bytes;
        ok=esp_partition_read(p,pos,buf,n)==ESP_OK&&mbedtls_sha256_update(&ctx,buf,n)==0;
    }
    ok=ok&&mbedtls_sha256_finish(&ctx,digest)==0;
    mbedtls_sha256_free(&ctx);delete[] buf;return ok;
}
}
uint8_t ota_slot_index(const esp_partition_t *p){
    if(!slot(p))return 0xff;
    return p->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_0?0:1;
}
const esp_partition_t *ota_partition(uint8_t index){
    if(index>1)return nullptr;
    const auto *p=esp_partition_find_first(ESP_PARTITION_TYPE_APP,
        index==0?ESP_PARTITION_SUBTYPE_APP_OTA_0:ESP_PARTITION_SUBTYPE_APP_OTA_1,nullptr);
    return ota_slot_index(p)==index?p:nullptr;
}
bool ota_signed_contract(const esp_partition_t *p){return slot(p)&&contract(p);}
bool ota_inspect_image(const esp_partition_t *p,size_t expected_length,VerifiedOtaImage &out){
    out={};
    if(!slot(p)||(expected_length&&!valid_ota_size(expected_length)))return false;
    esp_partition_pos_t pos{};pos.offset=p->address;pos.size=expected_length?expected_length:p->size;
    esp_image_metadata_t meta{};
    if(esp_image_verify(ESP_IMAGE_VERIFY,&pos,&meta)!=ESP_OK||
       !valid_ota_size(meta.image_len)||(expected_length&&meta.image_len!=expected_length)||
       !contract(p))return false;
    VerifiedOtaImage image;
    if(!digest_partition(p,meta.image_len,image.sha256))return false;
    image.slot=ota_slot_index(p);image.length=meta.image_len;out=image;return true;
}
OtaStage::~OtaStage(){if(open_)esp_ota_abort(handle_);clear();}
void OtaStage::clear(){
    if(hash_open_){mbedtls_sha256_free(&hash_);hash_open_=false;}
    open_=false;handle_=0;target_=nullptr;token_=0;budget_.reset();result_={};
}
bool OtaStage::abort_receive(){
    const bool aborted=!open_||esp_ota_abort(handle_)==ESP_OK;
    const auto token=token_;
    clear();
    if(aborted)maintenance_.verify(token,false);
    else maintenance_.fault();
    return false;
}
bool OtaStage::context(uint32_t token,const MaintenanceFacts &facts) const{
    return open_&&token&&token==token_&&maintenance_.generation()==token&&
        maintenance_.state()==MaintenanceState::RECEIVING&&quiescent(facts);
}
bool OtaStage::begin(uint32_t token,const MaintenanceFacts &facts,size_t length,uint64_t now){
    if(open_||token_||!quiescent(facts)||InterlockNvs::read()!=BootInterlock::HOLD||
       !valid_ota_size(length))return false;
    ExpectedImage previous;
    if(ExpectedImageNvs::read(previous)!=ExpectedState::ABSENT)return false;
    const auto *target=inactive();
    if(!target)return false;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    // Last line of defense for both manual and GitHub worker paths.
    c3::TrialRecord trial;const auto load=c3::TrialNvs::read(trial);
    if(!c3::trial_terminal_slot(load,trial,ota_slot_index(esp_ota_get_running_partition())))return false;
    if(load==c3::TrialLoad::VALID){
        VerifiedOtaImage running;
        if(!ota_inspect_image(esp_ota_get_running_partition(),trial.terminal_image().length,running))return false;
        ExpectedImage actual;actual.slot=running.slot;actual.length=static_cast<uint32_t>(running.length);
        for(unsigned i=0;i<32;++i)actual.sha256[i]=running.sha256[i];
        if(!c3::trial_terminal_image(load,trial,actual))return false;
    }
#endif
    if(!maintenance_.start_receive(token,facts))return false;
    token_=token;target_=target;
    if(!budget_.begin(length,now))return abort_receive();
    mbedtls_sha256_init(&hash_);hash_open_=true;
    if(mbedtls_sha256_starts(&hash_,0)!=0)return abort_receive();
    if(esp_ota_begin(target_,OTA_WITH_SEQUENTIAL_WRITES,&handle_)!=ESP_OK)return abort_receive();
    open_=true;return true;
}
bool OtaStage::write(uint32_t token,const MaintenanceFacts &facts,const uint8_t *bytes,size_t n,uint64_t now){
    // A replay/wrong token must not abort the current valid upload.
    if(!open_||token!=token_)return false;
    if(!context(token,facts)||!bytes||!budget_.accepts(n,now))return abort_receive();
    if(esp_ota_write(handle_,bytes,n)!=ESP_OK||mbedtls_sha256_update(&hash_,bytes,n)!=0||
       !budget_.record(n,now))return abort_receive();
    return true;
}
bool OtaStage::finish(uint32_t token,const MaintenanceFacts &facts,uint64_t now){
    if(!open_||token!=token_)return false;
    if(!context(token,facts)||!budget_.complete(now)||
       InterlockNvs::read()!=BootInterlock::HOLD||inactive()!=target_)return abort_receive();
    uint8_t uploaded[32]{};
    if(mbedtls_sha256_finish(&hash_,uploaded)!=0)return abort_receive();
    // esp_ota_end consumes the handle even when image verification fails.
    const auto err=esp_ota_end(handle_);open_=false;handle_=0;
    if(err!=ESP_OK)return abort_receive();
    // Verify within exact uploaded extent, not the rest of the inactive slot.
    VerifiedOtaImage actual;
    if(!ota_inspect_image(target_,budget_.length(),actual)||
       std::memcmp(uploaded,actual.sha256,32)!=0)return abort_receive();
    result_=actual;
    mbedtls_sha256_free(&hash_);hash_open_=false;budget_.reset();
    if(!maintenance_.verify(token,true)){clear();maintenance_.fault();return false;}
    return true;
}
bool OtaStage::cancel(uint32_t token){
    if(!token||token!=token_)return false;
    const bool aborted=!open_||esp_ota_abort(handle_)==ESP_OK;
    clear();return maintenance_.cancel(token,aborted);
}
const VerifiedOtaImage *OtaStage::verified() const{
    return token_&&result_.length&&maintenance_.generation()==token_&&
        maintenance_.state()==MaintenanceState::VERIFIED?&result_:nullptr;
}
}
#endif
