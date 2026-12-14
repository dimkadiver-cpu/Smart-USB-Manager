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
}
