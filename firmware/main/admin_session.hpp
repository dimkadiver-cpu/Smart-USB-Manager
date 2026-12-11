#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "secure_sta_record.hpp"
namespace smartusb {
inline bool equal_secret(const char *a,const char *b,size_t n){
    uint8_t diff=0;for(size_t i=0;i<n;++i)diff|=static_cast<uint8_t>(a[i]^b[i]);return diff==0;
}
inline bool hex_token(const char *s,size_t n){
    if(n!=64)return false;
    for(size_t i=0;i<n;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
class AdminSession {
public:
    bool may_login(uint64_t now)const{return now>=blocked_until_;}
    void failed_login(uint64_t now){
        clear();
        if(++failures_>=5){blocked_until_=now+60000;failures_=0;}
    }
    bool issue(const char *session,const char *csrf,uint64_t now){
        if(!may_login(now)||!hex_token(session,64)||!hex_token(csrf,64)||equal_secret(session,csrf,64))return false;
        clear();std::memcpy(session_,session,64);std::memcpy(csrf_,csrf,64);
        expiry_=now+300000;active_=true;failures_=0;return true;
    }
    bool authorized(const char *token,size_t n,uint64_t now)const{
        return active_&&now<expiry_&&hex_token(token,n)&&equal_secret(token,session_,64);
    }
    bool mutation(const char *token,size_t n,const char *csrf,size_t cn,bool same_origin,uint64_t now)const{
        return same_origin&&authorized(token,n,now)&&hex_token(csrf,cn)&&equal_secret(csrf,csrf_,64);
    }
    void clear(){wipe_secret(session_,sizeof(session_));wipe_secret(csrf_,sizeof(csrf_));active_=false;expiry_=0;}
private:
    char session_[65]{},csrf_[65]{};
    uint64_t expiry_=0,blocked_until_=0;
    unsigned failures_=0;bool active_=false;
};
}
