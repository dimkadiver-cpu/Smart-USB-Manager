#pragma once
#include "field_archive.hpp"
#include <cstdint>

namespace smartusb::archive_test::local_receipt {
// SPEC 07: an immutable receipt describes a completed local job, not a card.
// No function in this module grants MSC/FAT ownership or deletes work.
struct Stamp {
    uint64_t bytes=0;
    string sha;
    bool operator==(const Stamp &other)const{return bytes==other.bytes&&sha==other.sha;}
};
using StampFile=bool (*)(const string &,Stamp &);
struct Original {string source,destination;Stamp before,after;};
struct Receipt {
    string job,month,date;
    char origin='L';
    Stamp plan,payload,edits,cumulative;
    vector<Original> originals;
};
inline constexpr size_t MAX_RECEIPT=16384;
inline bool canonical_job(const string &job){
    return valid_job(job)&&std::all_of(job.begin(),job.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline bool canonical_name(const string &n){
    return n.find('\0')==string::npos&&n.find_first_of("\t\r\n")==string::npos&&csv_name(n.c_str());
}
inline bool stamp_valid(const Stamp &s,uint64_t limit){
    return s.bytes<=limit&&s.sha.size()==64&&
        std::all_of(s.sha.begin(),s.sha.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline bool receipt_valid(const Receipt &r){
    if(!canonical_job(r.job)||!valid_month(r.month)||r.originals.empty()||r.originals.size()>MAX_FILES||
       !stamp_valid(r.plan,8192)||!stamp_valid(r.payload,MAX_PAYLOAD)||!stamp_valid(r.edits,32768)||
       !stamp_valid(r.cumulative,MAX_FILE))return false;
    if(r.origin=='L'){if(r.date!="-")return false;}
    else{
        if(r.date.size()!=10||r.date.find('\0')!=string::npos||(r.origin!='D'&&r.origin!='M'))return false;
        c3::ClosureDate d;
        std::memcpy(d.date,r.date.data(),10);
        d.source=r.origin=='D'?c3::ClosureDateSource::DEVICE:c3::ClosureDateSource::MANUAL;
        if(!c3::valid_closure_date(d,r.month.c_str()))return false;
    }
    for(size_t i=0;i<r.originals.size();++i){
        const auto &v=r.originals[i];
        if(!canonical_name(v.source)||!canonical_name(v.destination)||
           !stamp_valid(v.before,MAX_FILE)||!stamp_valid(v.after,MAX_FILE))return false;
        for(size_t j=0;j<i;++j){
            if(strcasecmp(v.source.c_str(),r.originals[j].source.c_str())==0||
               strcasecmp(v.destination.c_str(),r.originals[j].destination.c_str())==0)return false;
        }
    }
    return true;
}
inline string encode_stamp(const Stamp &s){return std::to_string(s.bytes)+"\t"+s.sha;}
inline bool encode(const Receipt &r,string &out){
    out.clear();if(!receipt_valid(r))return false;
    out="C3RECEIPT1\t"+r.job+"\t"+r.month+"\t"+r.date+"\t"+r.origin+"\n";
    out+="PLAN\t"+encode_stamp(r.plan)+"\nPAYLOAD\t"+encode_stamp(r.payload)+"\nEDITS\t"+encode_stamp(r.edits)+
         "\nCUMULATIVE\t"+encode_stamp(r.cumulative)+"\n";
    for(const auto &v:r.originals)out+="RAW\t"+v.source+"\t"+v.destination+"\t"+encode_stamp(v.before)+"\t"+encode_stamp(v.after)+"\n";
    return out.size()<=MAX_RECEIPT;
}
inline vector<string> tabs(const string &s){
    vector<string> result;size_t at=0;
    for(;;){
        const auto end=s.find('\t',at);
        if(result.size()>=7)return {};
        result.push_back(s.substr(at,end==string::npos?end:end-at));
        if(end==string::npos)return result;
        at=end+1;
    }
}
inline bool decode_stamp(const string &n,const string &sha,Stamp &out,uint64_t limit){
    if(n.empty()||n.size()>10||(n.size()>1&&n[0]=='0'))return false;
    uint64_t bytes=0;
    for(char c:n){if(c<'0'||c>'9')return false;bytes=bytes*10+unsigned(c-'0');if(bytes>limit)return false;}
    out={bytes,sha};return stamp_valid(out,limit);
}
inline bool decode(const string &data,Receipt &out){
    out={};if(data.empty()||data.size()>MAX_RECEIPT||data.back()!='\n'||data.find('\0')!=string::npos)return false;
    vector<vector<string>> lines;size_t pos=0;
    while(pos<data.size()){
        const auto end=data.find('\n',pos);
        if(end==string::npos||lines.size()>=5+MAX_FILES)return false;
        lines.push_back(tabs(data.substr(pos,end-pos)));pos=end+1;
    }
    if(lines.size()<6||lines[0].size()!=5||lines[0][0]!="C3RECEIPT1"||lines[0][4].size()!=1)return false;
    Receipt r;r.job=lines[0][1];r.month=lines[0][2];r.date=lines[0][3];r.origin=lines[0][4][0];
    const char *names[]={"PLAN","PAYLOAD","EDITS","CUMULATIVE"};
    Stamp *stamps[]={&r.plan,&r.payload,&r.edits,&r.cumulative};
    const uint64_t limits[]={8192,MAX_PAYLOAD,32768,MAX_FILE};
    for(size_t i=0;i<4;++i){
        const auto &line=lines[i+1];
        if(line.size()!=3||line[0]!=names[i]||!decode_stamp(line[1],line[2],*stamps[i],limits[i]))return false;
    }
    for(size_t i=5;i<lines.size();++i){
        const auto &line=lines[i];Original v;
        if(line.size()!=7||line[0]!="RAW")return false;
        v.source=line[1];v.destination=line[2];
        if(!decode_stamp(line[3],line[4],v.before,MAX_FILE)||!decode_stamp(line[5],line[6],v.after,MAX_FILE))return false;
        r.originals.push_back(v);
    }
    string canonical;if(!encode(r,canonical)||canonical!=data)return false;
    out=std::move(r);return true;
}
inline string receipt_dir(const string &root){return root+"/.smartusb-receipts";}
inline string receipt_path(const string &root,const string &job){return receipt_dir(root)+"/"+job+".txt";}
enum class Load { ABSENT, VALID, INVALID };
inline Load load(const string &root,const string &job,Receipt &r){
    r={};if(!canonical_job(job))return Load::INVALID;
    const auto dir=receipt_dir(root);
    if(absent(dir))return Load::ABSENT;
    if(!directory(dir))return Load::INVALID;
    const auto path=receipt_path(root,job);
    if(absent(path))return Load::ABSENT;
    string bytes;
    if(!regular(path)||!small(path,bytes,MAX_RECEIPT)||!decode(bytes,r)||r.job!=job)return Load::INVALID;
    return Load::VALID;
}
// Never replace an existing receipt. A torn/incompatible receipt remains
// blocked, with all staging retained for explicit non-destructive recovery.
inline bool persist(const string &root,const Receipt &r){
    string bytes;if(!encode(r,bytes)||!mkdir_ok(receipt_dir(root)))return false;
    const auto path=receipt_path(root,r.job);
    if(absent(path)&&!save(path,bytes))return false;
    Receipt check;string canonical;
    return load(root,r.job,check)==Load::VALID&&encode(check,canonical)&&canonical==bytes;
}
inline string month_dir(const string &root,const string &month){
    return root+"/Backup/"+month.substr(0,4)+"/"+month.substr(5);
}
inline bool matches(StampFile stamp,const string &path,const Stamp &expected){
    Stamp actual;return stamp&&regular(path)&&stamp(path,actual)&&actual==expected;
}
// Only for an in-progress DONE/cleanup, before another cumulative append.
// Historical receipts are replay guards, not checksums of the current month.
inline bool verify_outputs(const string &root,const Receipt &r,StampFile stamp){
    if(!receipt_valid(r)||!test_marker(root,Mode::PC_WORKFLOW))return false;
    const auto dest=month_dir(root,r.month);
    if(!matches(stamp,dest+"/"+r.month+".csv",r.cumulative))return false;
    for(const auto &v:r.originals)
        if(!matches(stamp,dest+"/Originali/"+v.destination,v.after))return false;
    return true;
}
inline bool make_verified(const string &root,const string &job,const string &month,const string &payload,
                          const Corrections &edits,StampFile stamp,Receipt &out){
    out={};
    if(!stamp||!canonical_job(job)||!valid_month(month)||!test_marker(root,Mode::PC_WORKFLOW))return false;
    const auto work=work_root(root,Mode::PC_WORKFLOW)+"/"+job;
    string done;
    // The existing engine must verify a completed transaction, not start one.
    if(!small(work+"/done",done,16)||done!="DONE\n"||
       strcmp(run(root,job,month,payload,nullptr,Mode::PC_WORKFLOW,edits),"ALREADY_DONE"))return false;
    Receipt r;r.job=job;r.month=month;r.date="-";
    vector<Item> plan;bool had_old=false;c3::ClosureDate date;
    if(!load_plan(work,month,plan,had_old,&date))return false;
    if(date.source!=c3::ClosureDateSource::LEGACY){
        r.date=date.date;r.origin=date.source==c3::ClosureDateSource::DEVICE?'D':'M';
    }
    if(!stamp(work+"/plan",r.plan)||!stamp(work+"/payload",r.payload)||!stamp(work+"/edits",r.edits)||
       !stamp(work+"/new",r.cumulative))return false;
    for(const auto &item:plan){
        Original v;v.source=item.source;v.destination=item.destination;
        if(!stamp(work+"/raw/"+v.source,v.before)||!stamp(publish_source(work,v.source,edits),v.after))return false;
        r.originals.push_back(v);
    }
    if(!verify_outputs(root,r,stamp))return false;
    out=std::move(r);return true;
}
inline bool persist_verified(const string &root,const string &job,const string &month,const string &payload,
                             const Corrections &edits,StampFile stamp){
    Receipt r;return make_verified(root,job,month,payload,edits,stamp,r)&&persist(root,r);
}
inline bool cleanup_verified(const string &root,const string &job,StampFile stamp){
    Receipt r;return load(root,job,r)==Load::VALID&&verify_outputs(root,r,stamp);
}
}
