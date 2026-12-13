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
// SPEC 05 date contract. The source is assigned by the trusted server, not
// chosen by a client. Civil date is independent of report/measurement dates.
enum class ClosureDateSource { LEGACY, DEVICE, MANUAL };
struct ClosureDate {
    char date[11]{};
    ClosureDateSource source=ClosureDateSource::LEGACY;
};
inline bool valid_civil_date(const char *s){
    if(!s||std::strlen(s)!=10||s[4]!='-'||s[7]!='-')return false;
    for(int i=0;i<10;++i)if(i!=4&&i!=7&&(s[i]<'0'||s[i]>'9'))return false;
    const unsigned y=(s[0]-'0')*1000+(s[1]-'0')*100+(s[2]-'0')*10+s[3]-'0';
    const unsigned m=(s[5]-'0')*10+s[6]-'0',d=(s[8]-'0')*10+s[9]-'0';
    if(y==0||m<1||m>12||d<1)return false;
    constexpr unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return d<=days[m-1]+unsigned(m==2&&y%4==0&&(y%100!=0||y%400==0));
}
inline bool valid_closure_date(const ClosureDate &v,const char *month){
    return (v.source==ClosureDateSource::DEVICE||v.source==ClosureDateSource::MANUAL)&&
        v.date[10]==0&&valid_civil_date(v.date)&&month_index(month)>=0&&
        std::strncmp(v.date,month,7)==0;
}
inline bool same_closure_date(const ClosureDate &a,const ClosureDate &b){
    return a.source==b.source&&std::memcmp(a.date,b.date,sizeof(a.date))==0;
}
inline bool resolve_closure_date(const char *trusted,const char *confirmed_manual,
                                ClosureDate &out){
    out={};
    const bool device=trusted&&*trusted;
    const char *selected=device?trusted:confirmed_manual;
    if(!valid_civil_date(selected))return false;
    std::memcpy(out.date,selected,10);
    out.source=device?ClosureDateSource::DEVICE:ClosureDateSource::MANUAL;
    return true;
}
// Operator closure uses the current synchronized local month. A prepared
// retry is checked against its durable plan by the archive engine instead.
inline bool closure_month_allowed(const char *requested,const char *synced,bool retry,bool test_admin){
    if(month_index(requested)<0)return false;
    return retry||test_admin||(month_index(synced)>=0&&std::strcmp(requested,synced)==0);
}
// One compact versioned audit record, never authorization to skip a backup.
// Timestamp zero = no synchronized timestamp at the time of manual PC copy.
struct BackupReceipt {int month=-1;uint32_t epoch=0;};
inline uint64_t encode_receipt(BackupReceipt r){
    if(r.month<12||r.month>9999*12+11)return 0;
    return (uint64_t{0xc3}<<56)|(uint64_t{r.epoch}<<17)|static_cast<uint64_t>(r.month+1);
}
inline bool decode_receipt(uint64_t n,BackupReceipt &out){
    out={};
    if((n>>56)!=0xc3||((n>>49)&0x7f)!=0)return false;
    BackupReceipt r{static_cast<int>(n&0x1ffffu)-1,static_cast<uint32_t>(n>>17)};
    if(!encode_receipt(r)||encode_receipt(r)!=n)return false;
    out=r;return true;
}
// A known empty history is distinct from absent or corrupt persistence.
// A watermark is a conservative upper bound, not a backup receipt.
struct BackupBoundary {int through=-1;};
inline bool valid_boundary(BackupBoundary b){
    return b.through==-1||(b.through>=12&&b.through<=9999*12+11);
}
inline uint64_t encode_boundary(BackupBoundary b){
    return valid_boundary(b)?(uint64_t{0xc34201}<<32)|uint64_t(b.through+1):0;
}
inline bool decode_boundary(uint64_t word,BackupBoundary &out){
    out={};
    if((word>>32)!=0xc34201u||(word&0xffffffffu)>120000u)return false;
    BackupBoundary b{int(word&0xffffffffu)-1};
    if(!valid_boundary(b)||encode_boundary(b)!=word)return false;
    out=b;return true;
}
inline bool new_closure_after_boundary(const char *month,BackupBoundary b){
    const int m=month_index(month);
    return valid_boundary(b)&&m>=12&&m>b.through;
}
inline bool backup_due(const char *candidate,const char *current,unsigned day,const BackupSchedule &schedule){
    const int a=month_index(candidate),b=month_index(current);
    return schedule.enabled&&valid_schedule(schedule)&&day>=1&&day<=31&&a>=0&&b>=0&&
        a<b&&(a<b-1||day>=schedule.day);
}
}
