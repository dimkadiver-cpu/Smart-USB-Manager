#pragma once
#include "ota_boot_record.hpp"

namespace smartusb::c3 {
enum class TrialState : uint8_t { PREPARED=1, OPEN=2, ACCEPTED=3, ABORTED=4 };
enum class TrialLoad { ABSENT, VALID, INVALID };
struct TrialRecord {
    TrialState state=TrialState::PREPARED;
    ExpectedImage previous{},candidate{};
    bool valid()const{
        return previous.valid()&&candidate.valid()&&previous.kind==ExpectedKind::UPDATE&&
            candidate.kind==ExpectedKind::UPDATE&&previous.slot!=candidate.slot&&
            (state==TrialState::PREPARED||state==TrialState::OPEN||
             state==TrialState::ACCEPTED||state==TrialState::ABORTED);
    }
    bool terminal()const{return state==TrialState::ACCEPTED||state==TrialState::ABORTED;}
    const ExpectedImage &terminal_image()const{return state==TrialState::ABORTED?previous:candidate;}
    bool same_pair(const TrialRecord &r)const{return previous==r.previous&&candidate==r.candidate;}
    bool operator==(const TrialRecord &r)const{return state==r.state&&same_pair(r);}
};
using TrialBytes=std::array<uint8_t,96>;
inline TrialBytes encode_trial(const TrialRecord &r){
    TrialBytes b{};
    if(!r.valid())return b;
    b[0]='C';b[1]='3';b[2]='T';b[3]=1;b[4]=static_cast<uint8_t>(r.state);
    const auto p=encode_expected(r.previous),c=encode_expected(r.candidate);
    for(size_t i=0;i<p.size();++i){b[8+i]=p[i];b[52+i]=c[i];}
    return b;
}
inline bool decode_trial(const TrialBytes &b,TrialRecord &out){
    out={};
    if(b[0]!='C'||b[1]!='3'||b[2]!='T'||b[3]!=1||b[5]||b[6]||b[7])return false;
    TrialRecord r;r.state=static_cast<TrialState>(b[4]);
    ExpectedBytes p{},c{};
    for(size_t i=0;i<p.size();++i){p[i]=b[8+i];c[i]=b[52+i];}
    if(!decode_expected(p,r.previous)||!decode_expected(c,r.candidate)||!r.valid())return false;
    out=r;return true;
}
// ABSENT is legacy/commissioning, not a proof of compatibility.
inline bool trial_terminal_slot(TrialLoad load,const TrialRecord &r,uint8_t running){
    return running<=1&&(load==TrialLoad::ABSENT||
        (load==TrialLoad::VALID&&r.valid()&&r.terminal()&&r.terminal_image().slot==running));
}
inline bool trial_terminal_image(TrialLoad load,const TrialRecord &r,const ExpectedImage &running){
    return running.valid()&&trial_terminal_slot(load,r,running.slot)&&
        (load==TrialLoad::ABSENT||r.terminal_image()==running);
}
inline bool trial_transition(TrialLoad load,const TrialRecord &old,const TrialRecord &next){
    if(!next.valid()||load==TrialLoad::INVALID)return false;
    if(load==TrialLoad::ABSENT)return next.state==TrialState::PREPARED;
    if(!old.valid())return false;
    if(old==next)return true;
    if(old.terminal())return next.state==TrialState::PREPARED&&next.previous==old.terminal_image();
    if(!old.same_pair(next))return false;
    return (old.state==TrialState::PREPARED&&(next.state==TrialState::OPEN||next.state==TrialState::ABORTED))||
        (old.state==TrialState::OPEN&&next.state==TrialState::ACCEPTED);
}
inline const char *trial_label(TrialLoad load,const TrialRecord &r){
    if(load==TrialLoad::ABSENT)return "LEGACY";
    if(load!=TrialLoad::VALID||!r.valid())return "ERROR";
    switch(r.state){
        case TrialState::PREPARED:return "PREPARED";
        case TrialState::OPEN:return "TRIAL_RESTRICTED";
        case TrialState::ACCEPTED:return "ACCEPTED";
        case TrialState::ABORTED:return "ABORTED";
    }
    return "ERROR";
}
}
