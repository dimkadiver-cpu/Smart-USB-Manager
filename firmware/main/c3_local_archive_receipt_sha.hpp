#pragma once
#include "c3_local_archive_receipt.hpp"
#include "mbedtls/sha256.h"
namespace smartusb::archive_test::local_receipt {
inline bool sha256_text(const string &text,Stamp &out){
    out={};if(text.size()>MAX_FILE)return false;
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);uint8_t digest[32];
    const bool good=mbedtls_sha256_starts(&ctx,0)==0&&
        mbedtls_sha256_update(&ctx,reinterpret_cast<const uint8_t *>(text.data()),text.size())==0&&
        mbedtls_sha256_finish(&ctx,digest)==0;
    mbedtls_sha256_free(&ctx);if(!good)return false;
    out={text.size(),hex_text(string(reinterpret_cast<const char *>(digest),sizeof(digest)))};return true;
}
inline bool sha256_file(const string &path,Stamp &out){
    out={};if(!regular(path))return false;
    FILE *f=fopen(path.c_str(),"rb");if(!f)return false;
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
    bool good=mbedtls_sha256_starts(&ctx,0)==0;
    uint8_t bytes[1024],digest[32];uint64_t total=0;
    while(good){
        const size_t n=fread(bytes,1,sizeof(bytes),f);total+=n;
        if(total>MAX_FILE||ferror(f)||mbedtls_sha256_update(&ctx,bytes,n)!=0){good=false;break;}
        if(n<sizeof(bytes))break;
    }
    if(fclose(f)!=0)good=false;
    good=good&&mbedtls_sha256_finish(&ctx,digest)==0;
    mbedtls_sha256_free(&ctx);
    if(!good)return false;
    out.bytes=total;
    out.sha=hex_text(string(reinterpret_cast<const char *>(digest),sizeof(digest)));
    return stamp_valid(out,MAX_FILE);
}
}
