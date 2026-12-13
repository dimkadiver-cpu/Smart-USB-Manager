#pragma once
#include "ota_upload_policy.hpp"
#include <cstring>
#include <cstdio>

namespace smartusb::c3::release_ota {
constexpr char repo_url[]="https://github.com/dimkadiver-cpu/Smart-USB-Manager/releases/";
constexpr char latest_url[]="https://github.com/dimkadiver-cpu/Smart-USB-Manager/releases/latest/download/smartusb-ota.txt";
constexpr size_t manifest_limit=256,url_limit=4096;
struct Manifest {
    char version[23]{};
    char sha256[65]{};
    size_t bytes=0;
};
inline bool lower_hex(const char *s,size_t n){
    if(!s||std::strlen(s)!=n)return false;
    for(size_t i=0;i<n;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
inline bool valid_manifest(const Manifest &m){
    return m.version[22]==0&&m.sha256[64]==0&&std::strncmp(m.version,"ota-l1-c3-",10)==0&&
        lower_hex(m.version+10,12)&&lower_hex(m.sha256,64)&&valid_ota_size(m.bytes);
}
inline bool same(const Manifest &a,const Manifest &b){
    return valid_manifest(a)&&valid_manifest(b)&&a.bytes==b.bytes&&
        std::strcmp(a.version,b.version)==0&&std::strcmp(a.sha256,b.sha256)==0;
}
// Strict canonical ASCII, no unknown fields, no arbitrary URLs.
inline bool parse(const char *s,size_t n,Manifest &out){
    out={};if(!s||!n||n>manifest_limit||std::memchr(s,0,n))return false;
    const char prefix[]="SMARTUSB-OTA-C3-PC-1\nversion=";
    if(n<sizeof(prefix)-1+22+7+1+8+64+1||std::memcmp(s,prefix,sizeof(prefix)-1))return false;
    const char *p=s+sizeof(prefix)-1,*end=s+n;
    Manifest m;std::memcpy(m.version,p,22);p+=22;
    constexpr char bytes_key[]="\nbytes=";
    if(size_t(end-p)<sizeof(bytes_key)-1||std::memcmp(p,bytes_key,sizeof(bytes_key)-1))return false;
    p+=sizeof(bytes_key)-1;if(p==end||*p<'1'||*p>'9')return false;
    while(p<end&&*p>='0'&&*p<='9'){
        if(m.bytes>ota_slot_bytes/10)return false;
        m.bytes=m.bytes*10+size_t(*p++-'0');
    }
    constexpr char hash_key[]="\nsha256=";
    if(size_t(end-p)!=sizeof(hash_key)-1+65||std::memcmp(p,hash_key,sizeof(hash_key)-1)||end[-1]!='\n')return false;
    p+=sizeof(hash_key)-1;std::memcpy(m.sha256,p,64);
    if(!valid_manifest(m))return false;
    out=m;return true;
}
inline bool asset_url(const Manifest &m,bool binary,char *out,size_t cap){
    if(!valid_manifest(m)||!out||!cap)return false;
    const int n=std::snprintf(out,cap,"%sdownload/c3-%s/%s",repo_url,m.version+10,
        binary?"smart_usb_manager.bin":"smartusb-ota.txt");
    return n>0&&size_t(n)<cap;
}
inline bool allowed_url(const char *url){
    if(!url)return false;
    const size_t n=std::strlen(url);if(!n||n>=url_limit)return false;
    for(size_t i=0;i<n;++i)if(uint8_t(url[i])<=32||uint8_t(url[i])>=127||url[i]=='\\'||url[i]=='#')return false;
    // GitHub redirects the public release asset to its short-lived CDN URL.
    // No HTTP, custom port, userinfo, arbitrary host or client-chosen URL.
    constexpr char cdn[]="https://release-assets.githubusercontent.com/";
    constexpr char oldcdn[]="https://objects.githubusercontent.com/";
    return !std::strncmp(url,repo_url,sizeof(repo_url)-1)||
        !std::strncmp(url,cdn,sizeof(cdn)-1)||!std::strncmp(url,oldcdn,sizeof(oldcdn)-1);
}
inline bool digest_matches(const Manifest &m,const uint8_t (&digest)[32]){
    if(!valid_manifest(m))return false;
    constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i)if(m.sha256[2*i]!=digits[digest[i]>>4]||m.sha256[2*i+1]!=digits[digest[i]&15])return false;
    return true;
}
}
