#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace smartusb {
inline constexpr size_t tls_pem_max=4096; // including terminating NUL
inline constexpr uint8_t tls_staged=1,tls_running=2;
inline constexpr size_t tls_trial_max=tls_pem_max+1;
inline bool tls_pem_envelope(const uint8_t *p,size_t n){
    constexpr char prefix[]="-----BEGIN CERTIFICATE-----";
    constexpr char suffix[]="-----END CERTIFICATE-----";
    if(!p||n<sizeof(prefix)+sizeof(suffix)||n>tls_pem_max||p[n-1]!=0||
       std::memchr(p,0,n-1)||std::memcmp(p,prefix,sizeof(prefix)-1))return false;
    size_t end=n-1;
    while(end&&(p[end-1]=='\r'||p[end-1]=='\n'||p[end-1]==' '||p[end-1]=='\t'))--end;
    return end>=sizeof(suffix)-1&&std::memcmp(p+end-(sizeof(suffix)-1),suffix,sizeof(suffix)-1)==0;
}
inline bool tls_trial_record(const uint8_t *p,size_t n){
    return p&&n>1&&n<=tls_trial_max&&(p[0]==tls_staged||p[0]==tls_running)&&tls_pem_envelope(p+1,n-1);
}
}
