// Integrated TLS certificate renewal. CA private key stays off-device.
// Only one leaf, same pinned CA and original TLS public key; AP IP and DNS SAN
// are mandatory. Never auto-reboot, change firmware, or touch FAT/USB.
#include "tls_trial_record.hpp"
#include "mbedtls/x509_crt.h"
#include "mbedtls/asn1.h"
#include "mbedtls/oid.h"

static uint8_t tls_ca[smartusb::tls_pem_max]{},tls_spki[32]{};
static uint8_t tls_scratch[smartusb::tls_trial_max]{};
static size_t tls_ca_len=0;
static const char *tls_state="ACTIVE";
static bool tls_pending=false,tls_trial=false;
static bool tls_recoverable=true;

static int tls_no_device_clock(void *,mbedtls_x509_crt *,int,uint32_t *flags){
    // No trusted RTC/NTP in this candidate. Only the date checks are delegated
    // to the trusted browser/PC; all signature, key and identity checks remain.
    *flags&=~(MBEDTLS_X509_BADCERT_EXPIRED|MBEDTLS_X509_BADCERT_FUTURE);
    return 0;
}
static bool tls_validate_leaf(const uint8_t *p,size_t n,bool initial){
    if(!smartusb::tls_pem_envelope(p,n)||!smartusb::tls_pem_envelope(tls_ca,tls_ca_len))return false;
    mbedtls_x509_crt leaf,ca;mbedtls_x509_crt_init(&leaf);mbedtls_x509_crt_init(&ca);
    uint8_t digest[32]{};uint32_t flags=0;
    bool ok=mbedtls_x509_crt_parse(&leaf,p,n)==0&&leaf.next==nullptr&&
        mbedtls_x509_crt_parse(&ca,tls_ca,tls_ca_len)==0&&ca.next==nullptr&&
        !mbedtls_x509_crt_get_ca_istrue(&leaf)&&mbedtls_x509_crt_get_ca_istrue(&ca);
    bool dns=false,ap=false;
    if(ok){
        constexpr uint8_t ap_bytes[]={192,168,4,1};
        for(auto *san=&leaf.subject_alt_names;san&&san->buf.p;san=san->next){
            const auto &b=san->buf;
            if(b.tag==(MBEDTLS_ASN1_CONTEXT_SPECIFIC|MBEDTLS_X509_SAN_DNS_NAME)&&
               b.len==sizeof(smartusb::https_identity_name)-1&&
               memcmp(b.p,smartusb::https_identity_name,b.len)==0)dns=true;
            if(b.tag==(MBEDTLS_ASN1_CONTEXT_SPECIFIC|MBEDTLS_X509_SAN_IP_ADDRESS)&&
               b.len==sizeof(ap_bytes)&&memcmp(b.p,ap_bytes,sizeof(ap_bytes))==0)ap=true;
        }
        ok=dns&&ap&&mbedtls_x509_crt_check_extended_key_usage(&leaf,MBEDTLS_OID_SERVER_AUTH,
            MBEDTLS_OID_SIZE(MBEDTLS_OID_SERVER_AUTH))==0&&
            mbedtls_x509_crt_verify(&leaf,&ca,nullptr,smartusb::https_identity_name,&flags,tls_no_device_clock,nullptr)==0&&
            flags==0&&leaf.pk_raw.p&&leaf.pk_raw.len&&mbedtls_sha256(leaf.pk_raw.p,leaf.pk_raw.len,digest,0)==0&&
            (initial||memcmp(digest,tls_spki,sizeof(digest))==0);
        if(ok&&initial)memcpy(tls_spki,digest,sizeof(digest));
    }
    mbedtls_x509_crt_free(&leaf);mbedtls_x509_crt_free(&ca);
    return ok;
}
static esp_err_t tls_read_blob(nvs_handle_t h,const char *name,size_t &n){
    n=sizeof(tls_scratch);return nvs_get_blob(h,name,tls_scratch,&n);
}
// Commit and verify readback; use the bounded scratch buffer for both paths.
static bool tls_write_blob(nvs_handle_t h,const char *name,const uint8_t *data,size_t n){
    uint8_t expected[32]{},actual[32]{};
    if(!n||n>sizeof(tls_scratch)||mbedtls_sha256(data,n,expected,0)!=0)return false;
    size_t read=0;
    return nvs_set_blob(h,name,data,n)==ESP_OK&&nvs_commit(h)==ESP_OK&&
        tls_read_blob(h,name,read)==ESP_OK&&read==n&&
        mbedtls_sha256(tls_scratch,read,actual,0)==0&&memcmp(expected,actual,32)==0;
}
static bool tls_erase_trial(nvs_handle_t h){
    auto err=nvs_erase_key(h,"cert_trial_v1");
    if(err==ESP_ERR_NVS_NOT_FOUND)return true;
    if(err!=ESP_OK||nvs_commit(h)!=ESP_OK)return false;
    size_t read=0;return tls_read_blob(h,"cert_trial_v1",read)==ESP_ERR_NVS_NOT_FOUND;
}
static bool tls_load_boot(){
    nvs_handle_t h;
    if(nvs_open_from_partition("secure_cfg","https_probe",NVS_READWRITE,&h)!=ESP_OK)return false;
    bool valid=probe_read(h,"ca",tls_ca,sizeof(tls_ca),tls_ca_len)&&
        tls_validate_leaf(probe_cert,probe_cert_len,true);
    if(!valid){nvs_close(h);return false;}
    size_t n=0;
    auto err=tls_read_blob(h,"cert_active",n);
    if(err==ESP_OK&&tls_validate_leaf(tls_scratch,n,false)){
        memcpy(probe_cert,tls_scratch,n);probe_cert_len=n;
    }else if(err!=ESP_ERR_NVS_NOT_FOUND){
        tls_state="FALLBACK";ESP_LOGW(TAG,"Invalid active TLS cert, using provisioned identity");
    }
    err=tls_read_blob(h,"cert_trial_v1",n);
    if(err==ESP_OK){
        if(!smartusb::tls_trial_record(tls_scratch,n)||tls_scratch[0]==smartusb::tls_running||
           !tls_validate_leaf(tls_scratch+1,n-1,false)){
            // Unconfirmed trial after another restart: retain previous active.
            tls_recoverable=tls_erase_trial(h);
            tls_state=tls_recoverable?"FALLBACK":"FALLBACK_UNCERTAIN";
        }else if(!probe_ota_network_allowed()){
            tls_pending=true;tls_state="STAGED"; // defer until safe OTA state
        }else{
            // Record RUNNING before using candidate. Power loss never destroys
            // the previously confirmed cert; next boot falls back.
            tls_scratch[0]=smartusb::tls_running;
            if(tls_write_blob(h,"cert_trial_v1",tls_scratch,n)){
                memcpy(probe_cert,tls_scratch+1,n-1);probe_cert_len=n-1;
                tls_trial=true;tls_state="TRIAL";
            }else{tls_recoverable=false;tls_state="FALLBACK_UNCERTAIN";}
        }
    }else if(err!=ESP_ERR_NVS_NOT_FOUND){
        tls_recoverable=false;tls_state="FALLBACK_UNCERTAIN";
    }
    nvs_close(h);return true;
}
static bool tls_change_allowed(httpd_req_t *req){
    return tls_recoverable&&probe_mutation(req,false)&&!network_trial&&probe_ota_network_allowed();
}
static esp_err_t tls_stage_handler(httpd_req_t *req){
    if(!tls_change_allowed(req)||tls_pending||tls_trial||
       !probe_header(req,"Content-Type","application/octet-stream")||
       req->content_len<100||req->content_len>=smartusb::tls_pem_max)
        return probe_reject(req,"409 Conflict","Certificate staging unavailable");
    const size_t n=req->content_len;size_t off=0;const uint64_t deadline=probe_now()+10000;
    tls_scratch[0]=smartusb::tls_staged;
    while(off<n&&probe_now()<deadline){
        int read=httpd_req_recv(req,reinterpret_cast<char*>(tls_scratch+1+off),n-off);
        if(read<=0)break;
        off+=static_cast<size_t>(read);
    }
    tls_scratch[n+1]=0;
    if(off!=n||!tls_validate_leaf(tls_scratch+1,n+1,false))
        return probe_reject(req,"400 Bad Request","Certificate invalid: CA, original key, DNS/AP SAN required");
    nvs_handle_t h;
    if(nvs_open_from_partition("secure_cfg","https_probe",NVS_READWRITE,&h)!=ESP_OK)
        return probe_reply(req,"503 Service Unavailable","Secure storage unavailable");
    const bool saved=tls_write_blob(h,"cert_trial_v1",tls_scratch,n+2);nvs_close(h);
    if(!saved){tls_recoverable=false;tls_state="SAVE_UNCERTAIN";return probe_reply(req,"503 Service Unavailable","Certificate staging uncertain");}
    tls_pending=true;tls_state="STAGED";
    return probe_reply(req,"202 Accepted","Certificate staged. Activate at next safe ordinary restart; no auto reboot.");
}
static esp_err_t tls_confirm_handler(httpd_req_t *req){
    if(req->content_len||!tls_change_allowed(req)||!tls_trial)
        return probe_reject(req,"409 Conflict","No authenticated certificate trial");
    nvs_handle_t h;
    if(nvs_open_from_partition("secure_cfg","https_probe",NVS_READWRITE,&h)!=ESP_OK)
        return probe_reply(req,"503 Service Unavailable","Secure storage unavailable");
    // Active commit first; a crash before erasing the trial still recovers
    // the same newly confirmed certificate rather than losing both copies.
    const bool saved=tls_write_blob(h,"cert_active",probe_cert,probe_cert_len);
    const bool erased=saved&&tls_erase_trial(h);nvs_close(h);
    if(!saved||!erased){tls_recoverable=false;tls_state="SAVE_UNCERTAIN";return probe_reply(req,"503 Service Unavailable","Certificate confirmation uncertain");}
    tls_trial=false;tls_state="ACTIVE";
    return probe_reply(req,"200 OK","Certificate confirmed and read back");
}
static esp_err_t tls_cancel_handler(httpd_req_t *req){
    if(req->content_len||!tls_change_allowed(req)||!tls_pending||tls_trial)
        return probe_reject(req,"409 Conflict","No staged certificate to cancel");
    nvs_handle_t h;
    if(nvs_open_from_partition("secure_cfg","https_probe",NVS_READWRITE,&h)!=ESP_OK)
        return probe_reply(req,"503 Service Unavailable","Secure storage unavailable");
    const bool erased=tls_erase_trial(h);nvs_close(h);
    if(!erased){tls_recoverable=false;tls_state="SAVE_UNCERTAIN";return probe_reply(req,"503 Service Unavailable","Cancellation uncertain");}
    tls_pending=false;tls_state="ACTIVE";
    return probe_reply(req,"200 OK","Staged certificate canceled");
}
