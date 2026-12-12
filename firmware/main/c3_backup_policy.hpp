#pragma once
#include <cstdint>
#include <cstring>
namespace smartusb::c3 {
struct BackupSchedule {bool enabled=false;uint8_t day=5;};
inline bool valid_schedule(const BackupSchedule &v){return v.day>=1&&v.day<=28;}
inline uint32_t encode_schedule(const BackupSchedule &v){
    return valid_schedule(v)?0x43334200u|(v.enabled?0x80u:0u)|v.day:0;
}
inline bool decode_schedule(uint32_t n,BackupSchedule &out){
    if((n&0xffffff60u)!=0x43334200u)return false;
    BackupSchedule v{(n&0x80u)!=0,static_cast<uint8_t>(n&31u)};
    if(!valid_schedule(v)||encode_schedule(v)!=n)return false;
    out=v;return true;
}
inline int month_index(const char *s){
    if(!s||std::strlen(s)!=7||s[4]!='-')return -1;
    for(int i=0;i<7;++i)if(i!=4&&(s[i]<'0'||s[i]>'9'))return -1;
    const int y=(s[0]-'0')*1000+(s[1]-'0')*100+(s[2]-'0')*10+s[3]-'0';
    const int m=(s[5]-'0')*10+s[6]-'0';
    return y>=1&&m>=1&&m<=12?y*12+m-1:-1;
}
inline bool backup_due(const char *candidate,const char *current,unsigned day,const BackupSchedule &schedule){
    const int a=month_index(candidate),b=month_index(current);
    return schedule.enabled&&valid_schedule(schedule)&&day>=1&&day<=31&&a>=0&&b>=0&&
        a<b&&(a<b-1||day>=schedule.day);
}
}
