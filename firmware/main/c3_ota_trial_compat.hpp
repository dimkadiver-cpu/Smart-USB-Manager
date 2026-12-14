#pragma once
#include "c3_ota_trial_record.hpp"

namespace smartusb::c3 {
// The exact candidate binary contains this reviewed predecessor list. An
// entry is evidence of a tested bidirectional protocol pair, not a version
// prefix, signature alone or client assertion. Slot placement is irrelevant.
struct CompatiblePredecessor {
    uint32_t length=0;
    std::array<uint8_t,32> sha256{};
};
template<size_t N> inline bool compatible_predecessor(
    const ExpectedImage &previous,const std::array<CompatiblePredecessor,N> &approved){
    if(!previous.valid()||previous.kind!=ExpectedKind::UPDATE)return false;
    for(const auto &p:approved)if(p.length==previous.length&&p.sha256==previous.sha256)return true;
    return false;
}
// Deliberately empty until SPEC 06/07 A/B gate passes. No network or browser
// setter. Any disposable fixture build with an entry must not be released.
inline constexpr std::array<CompatiblePredecessor,0> approved_trial_predecessors{};
inline bool approved_trial_previous(const ExpectedImage &previous){
    return compatible_predecessor(previous,approved_trial_predecessors);
}
// Temporary PC_TEST_ONLY admission for the physically read-back A image.
// A cannot handle the large FAT32 card; this is NOT rollback compatibility.
// Only an explicit release-test action plus a verified disposable marker
// can expose media. No legacy predecessor or arbitrary signed image qualifies.
inline constexpr std::array<CompatiblePredecessor,1> pc_test_predecessors{{
    {1511424,{{0x9b,0x9d,0x97,0xee,0x52,0xf2,0xc1,0xf5,0xcd,0xa4,0x3a,0x3b,0x17,0xb3,0x09,0xa8,0x9a,0x3e,0xfd,0x1b,0x57,0x92,0x19,0x01,0xde,0xa7,0x58,0x97,0x37,0x31,0xa7,0xd5}}}
}};
inline bool pc_test_trial(const TrialRecord &r){
    return r.valid()&&r.state==TrialState::OPEN&&
        compatible_predecessor(r.previous,pc_test_predecessors);
}
}
