#pragma once
#include "c3_config_record.hpp"
#include "mbedtls/pkcs5.h"
#include "mbedtls/md.h"

namespace smartusb::c3 {
// Factory record v1 retains PBKDF2-HMAC-SHA256 at 120000 rounds for OTA
// rollback. Supplemental admin_fast_v2 uses SHA256(salt || password).
inline bool valid_admin_password(const char *p,size_t n){
    if(!p||n<8||n>63)return false;
    for(size_t i=0;i<n;++i){
        auto c=static_cast<unsigned char>(p[i]);
        if(c<32||c==127)return false;
    }
    return true;
}
inline bool derive_admin(const char *p,size_t n,const uint8_t (&salt)[admin_salt_bytes],
                         uint8_t (&out)[admin_digest_bytes]){
    wipe_secret(out,sizeof(out));
    if(!valid_admin_password(p,n)||!nonzero(salt,sizeof(salt)))return false;
    if(mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
        reinterpret_cast<const unsigned char*>(p),n,salt,sizeof(salt),
        admin_kdf_rounds,sizeof(out),out)!=0){
        wipe_secret(out,sizeof(out));return false;
    }
    return nonzero(out,sizeof(out));
}
inline bool derive_admin_fast(const char *p,size_t n,const uint8_t (&salt)[admin_salt_bytes],
                              uint8_t (&out)[admin_digest_bytes]){
    wipe_secret(out,sizeof(out));
    if(!valid_admin_password(p,n)||!nonzero(salt,sizeof(salt)))return false;
    uint8_t input[admin_salt_bytes+63]{};
    std::memcpy(input,salt,sizeof(salt));std::memcpy(input+sizeof(salt),p,n);
    const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    const bool ok=md&&mbedtls_md(md,input,sizeof(salt)+n,out)==0&&nonzero(out,sizeof(out));
    wipe_secret(input,sizeof(input));
    if(!ok)wipe_secret(out,sizeof(out));
    return ok;
}
inline bool verify_admin_fast(const FactoryRecord &r,const uint8_t (&expected)[admin_digest_bytes],
                              const char *p,size_t n){
    uint8_t digest[admin_digest_bytes]{};
    const bool derived=valid_factory(r)&&r.admin_configured&&derive_admin_fast(p,n,r.salt,digest);
    uint8_t mismatch=0;
    for(size_t i=0;i<sizeof(digest);++i)mismatch|=digest[i]^expected[i];
    wipe_secret(digest,sizeof(digest));return derived&&mismatch==0;
}
inline bool verify_admin(const FactoryRecord &r,const char *p,size_t n){
    uint8_t digest[admin_digest_bytes]{};
    const bool derived=valid_factory(r)&&r.admin_configured&&derive_admin(p,n,r.salt,digest);
    uint8_t mismatch=0;
    for(size_t i=0;i<sizeof(digest);++i)mismatch|=digest[i]^r.digest[i];
    wipe_secret(digest,sizeof(digest));return derived&&mismatch==0;
}
inline bool set_admin_digest(FactoryRecord &r,const char *p,size_t n,
                             const uint8_t (&salt)[admin_salt_bytes]){
    if(!valid_factory(r))return false;
    // Do not change the in-memory record if KDF fails.
    uint8_t digest[admin_digest_bytes]{};
    const bool fresh=!r.admin_configured||std::memcmp(r.salt,salt,sizeof(salt))!=0;
    const bool good=fresh&&derive_admin(p,n,salt,digest);
    if(good){
        std::memcpy(r.salt,salt,sizeof(salt));
        std::memcpy(r.digest,digest,sizeof(digest));
        r.admin_configured=true;
    }
    wipe_secret(digest,sizeof(digest));return good;
}
}
