#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace smartusb::c3 {
// One versioned, PC-only record. A qualification is not a host-eject proof.
// Bind to the running image as well as CID so legacy/unsupported upgrades
// cannot automatically inherit an authorization created by another image.
enum class PcCardState:uint8_t { REVOKED=0, QUALIFIED=1, CONSULTING=2, UNMOUNTED=3 };
struct PcCardIdentity {
    std::array<uint32_t,5> fields{}; // manufacturer, OEM, revision, serial, date
    std::array<uint8_t,8> name{};
    bool valid()const{
        bool populated=false;
        for(auto v:fields)populated|=v!=0;
        bool named=false;for(auto v:name)named|=v!=0;
        return populated&&named;
    }
    bool operator==(const PcCardIdentity &o)const{return fields==o.fields&&name==o.name;}
};
using PcImageId=std::array<char,32>;
inline bool valid_pc_image(const PcImageId &v){
    const auto *end=static_cast<const char*>(std::memchr(v.data(),0,v.size()));
    if(!end||end==v.data())return false;
    for(const char *p=v.data();p<end;++p)if(*p<33||*p>126)return false;
    for(const char *p=end;p<v.data()+v.size();++p)if(*p)return false;
    return true;
}
struct PcCardRecord {
    PcCardState state=PcCardState::REVOKED;
    PcImageId image{};
    PcCardIdentity cid{};
    bool valid()const{
        if(state==PcCardState::REVOKED)return image==PcImageId{}&&cid==PcCardIdentity{};
        return (state==PcCardState::QUALIFIED||state==PcCardState::CONSULTING||state==PcCardState::UNMOUNTED)&&
            valid_pc_image(image)&&cid.valid();
    }
    bool matches(PcCardState expected,const PcImageId &running,const PcCardIdentity &card)const{
        return valid()&&state==expected&&state!=PcCardState::REVOKED&&image==running&&cid==card;
    }
};
using PcCardBytes=std::array<uint8_t,68>;
inline bool encode_pc_card(const PcCardRecord &r,PcCardBytes &b){
    b={};if(!r.valid())return false;
    b[0]='C';b[1]='3';b[2]='P';b[3]=1;b[4]=static_cast<uint8_t>(r.state);
    for(size_t i=0;i<r.image.size();++i)b[8+i]=static_cast<uint8_t>(r.image[i]);
    for(size_t i=0;i<r.cid.fields.size();++i)
        for(unsigned j=0;j<4;++j)b[40+4*i+j]=static_cast<uint8_t>(r.cid.fields[i]>>(8*j));
    for(size_t i=0;i<r.cid.name.size();++i)b[60+i]=r.cid.name[i];
    return true;
}
inline bool decode_pc_card(const PcCardBytes &b,PcCardRecord &out){
    out={};if(b[0]!='C'||b[1]!='3'||b[2]!='P'||b[3]!=1||b[5]||b[6]||b[7])return false;
    PcCardRecord r;r.state=static_cast<PcCardState>(b[4]);
    for(size_t i=0;i<r.image.size();++i)r.image[i]=static_cast<char>(b[8+i]);
    for(size_t i=0;i<r.cid.fields.size();++i)
        for(unsigned j=0;j<4;++j)r.cid.fields[i]|=uint32_t(b[40+4*i+j])<<(8*j);
    for(size_t i=0;i<r.cid.name.size();++i)r.cid.name[i]=b[60+i];
    PcCardBytes canonical{};
    if(!encode_pc_card(r,canonical)||canonical!=b)return false;
    out=r;return true;
}
}
