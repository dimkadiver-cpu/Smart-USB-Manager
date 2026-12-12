#pragma once
#include "c3_config_store.hpp"

namespace smartusb::c3 {
enum class SetupState { NEED_ADMIN, CONFIGURED, RECOVERY };
// Caller supplies verified entropy (RF enabled or approved ESP-IDF entropy
// source). Never infer permission to create credentials from corrupt records.
// No Wi-Fi, display, logging, flash erase or USB operations here.
template<typename Entropy>
SetupState ensure_factory(ConfigStore &store,FactoryRecord &out,Entropy entropy){
    wipe_secret(&out,sizeof(out));
    StaProfile sta;SmbProfile smb;
    auto f=store.factory(out);
    auto n=store.network(sta);
    auto b=store.smb(smb);
    wipe_secret(&sta,sizeof(sta));wipe_secret(&smb,sizeof(smb));
    if(f==LoadState::INVALID||n==LoadState::INVALID||b==LoadState::INVALID||
       ((f==LoadState::ABSENT||!out.admin_configured)&&
        (n!=LoadState::ABSENT||b!=LoadState::ABSENT))){
        wipe_secret(&out,sizeof(out));return SetupState::RECOVERY;
    }
    const bool migrate=f==LoadState::VALID&&!out.admin_configured&&!numeric_setup_password(out.ap_password);
    if(f==LoadState::ABSENT||migrate){
        uint8_t bytes[ap_random_bytes]{};
        bool generated=false;
        for(unsigned attempt=0;attempt<4&&!generated;++attempt)
            generated=entropy(bytes,sizeof(bytes))&&factory_from_random(bytes,out);
        const bool ok=generated&&(migrate?store.migrate_unconfigured_ap(out):store.initialize_factory(out));
        wipe_secret(bytes,sizeof(bytes));
        if(!ok||store.factory(out)!=LoadState::VALID){
            wipe_secret(&out,sizeof(out));return SetupState::RECOVERY;
        }
    }
    return out.admin_configured?SetupState::CONFIGURED:SetupState::NEED_ADMIN;
}
}
