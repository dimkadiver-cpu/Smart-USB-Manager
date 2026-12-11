#include "c3_smb_record.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace smartusb::c3;
int main(){
    SmbProfile s,t;
    std::strcpy(s.server,"files.lab.example");
    std::strcpy(s.share,"Dati Lab$");
    std::strcpy(s.path,"Laboratorio/Sede 01/Torbidita");
    std::strcpy(s.user,"backup-user");
    std::strcpy(s.password,"test-only");
    std::strcpy(s.domain,"LAB");
    uint8_t raw[smb_size]{};
    assert(encode_smb(s,raw)&&decode_smb(raw,sizeof(raw),t));
    assert(std::strcmp(s.path,t.path)==0&&std::strcmp(s.password,t.password)==0);
    assert(!decode_smb(raw,sizeof(raw)-1,t)&&!t.password[0]);
    raw[3]=2;assert(!decode_smb(raw,sizeof(raw),t));raw[3]=1;
    raw[4+std::strlen(s.server)+1]=1;assert(!decode_smb(raw,sizeof(raw),t));
    for(auto path:{"../test","a/../b","/a","a//b","a/","a\\b","a/./b","a:","a/ " }){
        std::strcpy(s.path,path);assert(!encode_smb(s,raw));
    }
    s.path[0]=0;assert(encode_smb(s,raw)); // share root
    for(auto host:{"-host","host-","host..lab","host:445","http://host"," host"}){
        std::strcpy(s.server,host);assert(!encode_smb(s,raw));
    }
    std::strcpy(s.server,"192.168.1.10");assert(encode_smb(s,raw));
    std::strcpy(s.share,"..");assert(!encode_smb(s,raw));
    std::puts("PASS c3 SMB record and path validation");
}
