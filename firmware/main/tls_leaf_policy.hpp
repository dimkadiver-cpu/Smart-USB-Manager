#pragma once
#include "tls_trial_record.hpp"
#include "https_identity.hpp"
#include "mbedtls/sha256.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/asn1.h"
#include "mbedtls/oid.h"
namespace smartusb {
inline int tls_no_device_clock(void *,mbedtls_x509_crt *,int,uint32_t *flags){
    // No trusted RTC/NTP in this candidate. Only the date checks are delegated
    // to the trusted browser/PC; all signature, key and identity checks remain.
    *flags&=~(MBEDTLS_X509_BADCERT_EXPIRED|MBEDTLS_X509_BADCERT_FUTURE);
    return 0;
}
inline bool tls_validate_leaf(const uint8_t *p,size_t n,const uint8_t *ca_pem,size_t ca_len,uint8_t (&spki)[32],bool initial){
    if(!smartusb::tls_pem_envelope(p,n)||!smartusb::tls_pem_envelope(ca_pem,ca_len))return false;
    mbedtls_x509_crt leaf,ca;mbedtls_x509_crt_init(&leaf);mbedtls_x509_crt_init(&ca);
    uint8_t digest[32]{};uint32_t flags=0;
    bool ok=mbedtls_x509_crt_parse(&leaf,p,n)==0&&leaf.next==nullptr&&
        mbedtls_x509_crt_parse(&ca,ca_pem,ca_len)==0&&ca.next==nullptr&&
        mbedtls_x509_crt_get_ca_istrue(&leaf)==0&&mbedtls_x509_crt_get_ca_istrue(&ca)==1;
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
            (initial||memcmp(digest,spki,sizeof(digest))==0);
        if(ok&&initial)memcpy(spki,digest,sizeof(digest));
    }
    mbedtls_x509_crt_free(&leaf);mbedtls_x509_crt_free(&ca);
    return ok;
}
}
