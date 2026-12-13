#pragma once
#include <cstddef>
#include <cstring>
namespace smartusb::c3 {
constexpr size_t ntp_host_capacity=254;
// Empty is explicit DHCP. Manual accepts DNS hostname or IPv4 text;
// no URL, port, path, spaces, JSON escapes, or arbitrary query.
inline bool valid_ntp_host(const char *s){
    if(!s)return false;
    const size_t n=strnlen(s,ntp_host_capacity);
    if(n>=ntp_host_capacity)return false;
    if(!n)return true;
    size_t label=0;
    for(size_t i=0;i<n;++i){
        const char c=s[i];
        if(c=='.'){
            if(!label||s[i-1]=='-')return false;
            label=0;continue;
        }
        const bool alnum=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
        if(!alnum&&(c!='-'||!label))return false;
        if(++label>63)return false;
    }
    return label&&s[n-1]!='-';
}
}
