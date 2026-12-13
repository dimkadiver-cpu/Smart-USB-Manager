#pragma once
#include <cstring>
#include <cstddef>
namespace smartusb {
constexpr size_t FIELD_PATH_MAX=192;
inline bool csv_suffix(const char *s) {
    const size_t n=std::strlen(s);
    if(n<4)return false;
    const char *e=s+n-4;
    return e[0]=='.'&&(e[1]=='c'||e[1]=='C')&&(e[2]=='s'||e[2]=='S')&&(e[3]=='v'||e[3]=='V');
}
inline bool csv_name(const char *s) {
    const size_t n=std::strlen(s);
    if(n<5 || n>100 || s[0]=='.' || s[0]==' ' || s[n-5]==' ' || s[n-5]=='.') return false;
    for(size_t i=0;i<n;++i) {
        const unsigned char c=s[i];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c==' '||c=='('||c==')')) return false;
    }
    return csv_suffix(s);
}
inline bool year_name(const char *s) {
    if(std::strlen(s)!=4 || std::strcmp(s,"0000")==0) return false;
    for(int i=0;i<4;i++) if(s[i]<'0'||s[i]>'9') return false;
    return true;
}
inline bool month_name(const char *s) {
    return std::strlen(s)==2 && ((s[0]=='0'&&s[1]>='1'&&s[1]<='9') || (s[0]=='1'&&s[1]>='0'&&s[1]<='2'));
}
inline bool field_path(const char *p) {
    if(std::strlen(p)>=FIELD_PATH_MAX) return false;
    if(std::strncmp(p,"logger/",7)==0) return csv_name(p+7);
    if(std::strncmp(p,"Backup/",7)!=0 || std::strlen(p)<20 || p[11]!='/' || p[14]!='/') return false;
    char year[5]{},month[3]{};
    std::memcpy(year,p+7,4);std::memcpy(month,p+12,2);
    if(!year_name(year)||!month_name(month))return false;
    const char *name=p+15;
    if(std::strncmp(name,"Originali/",10)==0)return csv_name(name+10);
    char expected[12]{};
    std::memcpy(expected,year,4);expected[4]='-';std::memcpy(expected+5,month,2);std::memcpy(expected+7,".csv",4);
    return std::strcmp(name,expected)==0;
}
inline int hex_digit(char c) {
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
inline bool decode_field_id(const char *id,char (&out)[FIELD_PATH_MAX]) {
    const size_t n=std::strlen(id);
    if(!n || n%2 || n/2>=sizeof(out))return false;
    for(size_t i=0;i<n;i+=2){
        const int hi=hex_digit(id[i]),lo=hex_digit(id[i+1]);
        if(hi<0||lo<0||(hi==0&&lo==0))return false;
        out[i/2]=static_cast<char>((hi<<4)|lo);
    }
    out[n/2]=0;
    return field_path(out);
}
}
