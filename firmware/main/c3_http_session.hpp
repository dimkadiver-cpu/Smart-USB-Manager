#pragma once
#include "admin_session.hpp"
#include <cstdint>
#include <cstring>
namespace smartusb::c3 {
// Bounded one-use pre-authentication challenges, scoped to socket addresses.
// The HTTP adapter verifies Host/Origin before issuing or consuming challenges.
// Not user authentication; does not authorize storage or OTA.
class PreAuth {
public:
    bool issue(const char *token,uint32_t source,uint32_t destination,uint64_t now){
        if(!token||!hex_token(token,64)||!source||!destination||now>UINT64_MAX-60000)return false;
        Slot *choice=nullptr;
        for(auto &s:slots_){
            if(s.active&&now<s.until&&equal_secret(token,s.token,64))return false;
            if(!choice&&(!s.active||now>=s.until))choice=&s;
        }
        if(!choice)return false;
        wipe_secret(choice,sizeof(*choice));
        std::memcpy(choice->token,token,64);
        choice->source=source;choice->destination=destination;choice->until=now+60000;
        choice->active=true;return true;
    }
    bool consume(const char *token,size_t n,uint32_t source,uint32_t destination,uint64_t now){
        if(!token||!hex_token(token,n))return false;
        for(auto &s:slots_)
            if(s.active&&now<s.until&&s.source==source&&s.destination==destination&&
               equal_secret(token,s.token,64)){
                wipe_secret(&s,sizeof(s));return true;
            }
        return false;
    }
    void clear(){wipe_secret(slots_,sizeof(slots_));}
private:
    struct Slot{char token[65]{};uint32_t source=0,destination=0;uint64_t until=0;bool active=false;};
    Slot slots_[4]{};
};
inline bool c3_cookie(const char *header,char (&out)[65]){
    wipe_secret(out,sizeof(out));
    constexpr char prefix[]="smartusb_c3=";
    constexpr size_t n=sizeof(prefix)-1;
    if(!header||std::strlen(header)!=n+64||std::memcmp(header,prefix,n)!=0||
       !hex_token(header+n,64))return false;
    std::memcpy(out,header+n,64);return true;
}
}
