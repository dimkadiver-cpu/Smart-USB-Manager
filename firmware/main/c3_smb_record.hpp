#pragma once
#include "secure_sta_record.hpp"

namespace smartusb::c3 {
// Full destination split into server, share, and path relative to share.
// No derivation from laboratory or instrument. Empty path means share root.
struct SmbProfile {
    char server[254]{};
    char share[65]{};
    char path[256]{};
    char user[65]{};
    char password[128]{};
    char domain[65]{};
};
inline bool smb_alnum(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
}
inline bool smb_server(const char (&s)[254]){
    if(!bounded_text(s,sizeof(s),1))return false;
    size_t label=0;
    for(size_t i=0;;++i){
        const char c=s[i];
        if(c=='.'||c==0){
            if(!label||label>63||!smb_alnum(s[i-1]))return false;
            if(!c)return true;
            label=0;continue;
        }
        if(!smb_alnum(c)&&(c!='-'||!label))return false;
        ++label;
    }
}
inline bool smb_component(const char *s,size_t n){
    if(!n||s[0]==' '||s[n-1]==' '||s[n-1]=='.')return false;
    for(size_t i=0;i<n;++i){
        const unsigned char c=s[i];
        if(c<32||c==127||c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||
           c=='"'||c=='<'||c=='>'||c=='|')return false;
    }
    return true;
}
inline bool smb_path(const char (&p)[256]){
    if(!bounded_text(p,sizeof(p),0))return false;
    if(!p[0])return true;
    size_t start=0;
    for(size_t i=0;;++i){
        if(p[i]=='/'||p[i]==0){
            if(!smb_component(p+start,i-start))return false;
            if(!p[i])return true;
            start=i+1;
        }
    }
}
inline bool valid_smb(const SmbProfile &s){
    return smb_server(s.server)&&bounded_text(s.share,sizeof(s.share),1)&&
        smb_component(s.share,std::strlen(s.share))&&smb_path(s.path)&&
        bounded_text(s.user,sizeof(s.user),1)&&bounded_text(s.password,sizeof(s.password),0)&&
        bounded_text(s.domain,sizeof(s.domain),0);
}
constexpr size_t smb_size=4+254+65+256+65+128+65;
inline bool encode_smb(const SmbProfile &s,uint8_t (&out)[smb_size]){
    wipe_secret(out,sizeof(out));if(!valid_smb(s))return false;
    out[0]='C';out[1]='3';out[2]='S';out[3]=1;
    size_t pos=4;
    auto put=[&](const char *v,size_t cap){
        std::memcpy(out+pos,v,std::strlen(v));pos+=cap;
    };
    put(s.server,sizeof(s.server));put(s.share,sizeof(s.share));put(s.path,sizeof(s.path));
    put(s.user,sizeof(s.user));put(s.password,sizeof(s.password));put(s.domain,sizeof(s.domain));
    return pos==sizeof(out);
}
inline bool decode_smb(const uint8_t *p,size_t n,SmbProfile &out){
    wipe_secret(&out,sizeof(out));
    if(!p||n!=smb_size||p[0]!='C'||p[1]!='3'||p[2]!='S'||p[3]!=1)return false;
    SmbProfile tmp;size_t pos=4;
    auto get=[&](char *v,size_t cap){std::memcpy(v,p+pos,cap);pos+=cap;};
    get(tmp.server,sizeof(tmp.server));get(tmp.share,sizeof(tmp.share));get(tmp.path,sizeof(tmp.path));
    get(tmp.user,sizeof(tmp.user));get(tmp.password,sizeof(tmp.password));get(tmp.domain,sizeof(tmp.domain));
    uint8_t canonical[smb_size]{};
    const bool ok=pos==n&&encode_smb(tmp,canonical)&&std::memcmp(p,canonical,n)==0;
    if(ok)out=tmp;
    wipe_secret(&tmp,sizeof(tmp));wipe_secret(canonical,sizeof(canonical));return ok;
}
}
