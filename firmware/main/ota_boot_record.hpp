#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include "ota_upload_policy.hpp"

namespace smartusb {
enum class ExpectedKind:uint8_t { BOOTSTRAP=1, UPDATE=2 };
enum class ExpectedState { ABSENT, VALID, INVALID };
struct ExpectedImage {
    ExpectedKind kind=ExpectedKind::UPDATE;
    uint8_t slot=0xff;
    uint32_t length=0;
    std::array<uint8_t,32> sha256{};
    bool valid() const{
        uint8_t nonzero=0;for(auto b:sha256)nonzero|=b;
        return slot<=1&&valid_ota_size(length)&&nonzero&&
            (kind==ExpectedKind::UPDATE||(kind==ExpectedKind::BOOTSTRAP&&slot==0));
    }
    bool operator==(const ExpectedImage &other)const{
        return kind==other.kind&&slot==other.slot&&length==other.length&&sha256==other.sha256;
    }
};
using ExpectedBytes=std::array<uint8_t,44>;
inline ExpectedBytes encode_expected(const ExpectedImage &v){
    ExpectedBytes b{};
    if(!v.valid())return b;
    b[0]='S';b[1]='U';b[2]='O';b[3]=1;
    b[4]=static_cast<uint8_t>(v.kind);b[5]=v.slot;
    for(unsigned i=0;i<4;++i)b[8+i]=static_cast<uint8_t>(v.length>>(8*i));
    for(unsigned i=0;i<32;++i)b[12+i]=v.sha256[i];
    return b;
}
inline bool decode_expected(const ExpectedBytes &b,ExpectedImage &out){
    out={};
    if(b[0]!='S'||b[1]!='U'||b[2]!='O'||b[3]!=1||b[6]||b[7])return false;
    ExpectedImage v;
    v.kind=static_cast<ExpectedKind>(b[4]);v.slot=b[5];
    for(unsigned i=0;i<4;++i)v.length|=static_cast<uint32_t>(b[8+i])<<(8*i);
    for(unsigned i=0;i<32;++i)v.sha256[i]=b[12+i];
    if(!v.valid())return false;
    out=v;return true;
}
enum class NativeOtaState { ABSENT, NEW, PENDING_VERIFY, VALID, INVALID, ABORTED, UNKNOWN };
enum class BootDisposition { ERROR, BOOTSTRAP_REQUIRED, READY, REBOOT_SELECTED,
    PENDING_BOOTSTRAP, PENDING_UPDATE, CONFIRMED, ROLLED_BACK, INTERRUPTED };
struct BootObservation {
    uint8_t running=0xff,selected=0xff;
    NativeOtaState running_state=NativeOtaState::UNKNOWN;
    NativeOtaState expected_state=NativeOtaState::UNKNOWN;
    bool running_contract=false,expected_matches=false,rollback_possible=false;
};
inline BootDisposition reconcile_boot(ExpectedState status,const ExpectedImage &expected,const BootObservation &o){
    using D=BootDisposition;using N=NativeOtaState;
    if(o.running>1||o.selected>1||!o.running_contract||status==ExpectedState::INVALID)return D::ERROR;
    if(status==ExpectedState::ABSENT){
        if(o.running!=o.selected)return D::ERROR;
        if(o.running_state==N::VALID)return D::READY;
        if(o.running==0&&o.running_state==N::ABSENT)return D::BOOTSTRAP_REQUIRED;
        return D::ERROR; // Pending without durable record is never accepted.
    }
    if(!expected.valid())return D::ERROR;
    if(expected.slot==o.running){
        if(o.selected!=o.running||!o.expected_matches)return D::ERROR;
        if(o.running_state==N::VALID)return D::CONFIRMED;
        if(o.running_state==N::NEW&&expected.kind==ExpectedKind::BOOTSTRAP)return D::REBOOT_SELECTED;
        if(o.running_state==N::PENDING_VERIFY){
            if(expected.kind==ExpectedKind::BOOTSTRAP)return D::PENDING_BOOTSTRAP;
            return o.rollback_possible?D::PENDING_UPDATE:D::ERROR;
        }
        // Selection interrupted during the first bootstrap: not yet VALID.
        if(o.running_state==N::ABSENT&&expected.kind==ExpectedKind::BOOTSTRAP)return D::INTERRUPTED;
        return D::ERROR;
    }
    if(expected.kind!=ExpectedKind::UPDATE||o.running_state!=N::VALID)return D::ERROR;
    if(o.selected==expected.slot)
        return o.expected_state==N::NEW&&o.expected_matches?D::REBOOT_SELECTED:D::ERROR;
    if(o.selected!=o.running)return D::ERROR;
    if(o.expected_state==N::ABORTED||o.expected_state==N::INVALID)return D::ROLLED_BACK;
    return D::INTERRUPTED; // Distinguish from a demonstrated rollback. No auto-clear.
}
}
