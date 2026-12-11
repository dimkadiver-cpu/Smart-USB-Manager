#pragma once
#include <cstring>
namespace smartusb {
// Single device identity for this P5 candidate. DNS is not authentication:
// the browser must validate the certificate, and socket peer/destination
// checks remain mandatory before the Host and exact Origin checks.
inline constexpr char https_identity_label[]="turb-01";
inline constexpr char https_identity_name[]="turb-01.local";
inline bool https_host_allowed(const char *host,const char *destination,bool via_sta){
    if(!host||!destination||!destination[0])return false;
    return std::strcmp(host,destination)==0||
        (via_sta&&std::strcmp(host,https_identity_name)==0);
}
}
