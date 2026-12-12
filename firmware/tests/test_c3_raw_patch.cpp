#include "c3_raw_patch.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
using namespace smartusb::c3;
static FILE *fixture(const std::string &s){
    FILE *f=tmpfile();assert(f);
    assert(fwrite(s.data(),1,s.size(),f)==s.size());rewind(f);return f;
}
static std::string contents(FILE *f){
    rewind(f);std::string s;int c;
    while((c=fgetc(f))!=EOF)s+=static_cast<char>(c);
    assert(!ferror(f));return s;
}
static std::string row(const std::string &log,const std::string &comment,const char *end){
    std::string s;
    for(size_t i=0;i<34;++i){
        if(i)s+=',';
        if(i==0)s+="2026/12/01 08:00:00";
        if(i==1)s+=log;
        if(i==2)s+="0.125";
        if(i==3)s+="NTU";
        if(i==22)s+=comment;
    }
    return s+end;
}
int main(){
    std::string header="\xef\xbb\xbfTL2310\r\nNumero di serie,TEST\r\nLocation:,TEST\nVersione strumento:,TEST\r\n";
    for(size_t i=0;i<34;++i){if(i)header+=',';header+=tl2310_header[i];}
    header+="\r\n";
    const std::string first=row("Reading Log","\"old, ID\"","\r\n");
    const std::string second=row("Calibration Log","QC","\n");
    const std::string third=row("Reading Log","0003","");
    const std::string original=header+first+second+third;
    const std::vector<RawEdit> edits={{1,"old, ID","001\"A"},{3,"0003","004"}};
    const std::string expected=header+row("Reading Log","\"001\"\"A\"","\r\n")+second+row("Reading Log","004","");
    FILE *in=fixture(original),*out=tmpfile();assert(out);
    assert(write_patched(in,out,edits));
    assert(contents(out)==expected);
    rewind(in);rewind(out);assert(verify_patched(in,out,edits));
    rewind(in);FILE *bad=fixture(expected+"x");assert(!verify_patched(in,bad,edits));fclose(bad);
    rewind(in);FILE *wrong=fixture(header+first+second+third);assert(!verify_patched(in,wrong,edits));fclose(wrong);
    fclose(out);fclose(in);
    auto reject=[&](const std::string &s,const std::vector<RawEdit> &e){
        FILE *x=fixture(s),*y=tmpfile();assert(y);
        assert(!write_patched(x,y,e));fclose(x);fclose(y);
    };
    reject(original,{{2,"QC","bad"}}); // non-reading record
    reject(original,{{1,"stale","new"}});
    reject(original,{{4,"missing","new"}});
    reject(original,{{1,"old, ID","x"},{1,"old, ID","y"}});
    reject(original,{{1,"old, ID",std::string("x\0y",3)}});
    reject(original,{{1,"old, ID","\xc0\x80"}});
    reject(header+row("Reading Log","\"unclosed",""),{});
    reject(header+row("Reading Log","x","")+",extra",{});
    reject("wrong\n"+original,{});
    FILE *x=fixture(original),*y=tmpfile();assert(y);
    assert(write_patched(x,y,{}));assert(contents(y)==original);fclose(x);fclose(y);
    std::cout<<"PASS bounded TL2310 Commento patch, exact bytes and negative cases\n";
}
