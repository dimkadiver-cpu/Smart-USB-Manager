#pragma once
#include "field_paths.hpp"
#include "c3_raw_patch.hpp"
#include "c3_backup_policy.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// Real filesystem implementation for a sacrificial, explicitly marked FieldTest root.
// Never invoked on the production logger. Work directories retained as test evidence.
// Fault injection is host-test-only via an optional callback at safe checkpoints.
namespace smartusb::archive_test {
using std::string;using std::vector;
inline constexpr char HEADER[]="Data misura;Ora;ID campione;NTU;Operatore;Data report;Sede;Cespite\r\n"; // legacy
inline constexpr char HEADER_V2[]="Data misura;Ora;ID campione;NTU;Operatore;Data report;Note;Cespite\r\n";
static_assert(sizeof(HEADER)==sizeof(HEADER_V2),"Versioned headers must have the same encoded length");
inline constexpr size_t MAX_FILE=8*1024*1024,MAX_PAYLOAD=16384,MAX_FILES=16;
// A closure contains at most 16 source CSVs; a month accumulates many closures.
inline constexpr size_t MAX_MONTH_ORIGINALS=256;
inline bool absent(const string &p){struct stat s{};return stat(p.c_str(),&s)!=0&&errno==ENOENT;}
inline bool regular(const string &p){struct stat s{};return stat(p.c_str(),&s)==0&&S_ISREG(s.st_mode);}
inline bool directory(const string &p){struct stat s{};return stat(p.c_str(),&s)==0&&S_ISDIR(s.st_mode);}
inline bool mkdir_ok(const string &p){return mkdir(p.c_str(),0700)==0||directory(p);}
inline bool write_all(FILE *f,const void *p,size_t n){return fwrite(p,1,n,f)==n;}
inline bool close_write(FILE *f,bool good){
    if(fflush(f)!=0)good=false;
    if(fsync(fileno(f))!=0)good=false;
    return fclose(f)==0&&good;
}
inline FILE *create(const string &p){
    int fd=open(p.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return nullptr;
    FILE *f=fdopen(fd,"wb");if(!f)close(fd);return f;
}
inline bool save(const string &p,const string &v){
    FILE *f=create(p);if(!f)return false;return close_write(f,write_all(f,v.data(),v.size()));
}
inline bool small(const string &p,string &out,size_t limit){
    FILE *f=fopen(p.c_str(),"rb");if(!f)return false;
    char b[512];out.clear();bool good=true;
    for(;;){size_t n=fread(b,1,sizeof(b),f);if(out.size()+n>limit){good=false;break;}out.append(b,n);if(n<sizeof(b)){good=!ferror(f);break;}}
    return fclose(f)==0&&good;
}
inline bool append_file(FILE *out,const string &src,size_t skip=0){
    FILE *f=fopen(src.c_str(),"rb");if(!f)return false;
    bool good=fseek(f,static_cast<long>(skip),SEEK_SET)==0;
    char b[1024];size_t total=0;
    while(good){size_t n=fread(b,1,sizeof(b),f);total+=n;
        if(total>MAX_FILE||!write_all(out,b,n)){good=false;break;}
        if(n<sizeof(b)){good=!ferror(f);break;}}
    return fclose(f)==0&&good;
}
inline bool equal(const string &a,const string &b){
    FILE *x=fopen(a.c_str(),"rb");if(!x)return false;
    FILE *y=fopen(b.c_str(),"rb");if(!y){fclose(x);return false;}
    char u[1024],v[1024];bool good=true;size_t total=0;
    for(;;){size_t n=fread(u,1,sizeof(u),x),m=fread(v,1,sizeof(v),y);total+=n;
        if(total>MAX_FILE||n!=m||memcmp(u,v,n)||ferror(x)||ferror(y)){good=false;break;}
        if(n<sizeof(u))break;}
    if(fclose(x)!=0)good=false;
    if(fclose(y)!=0)good=false;
    return good;
}
inline bool copy_new(const string &src,const string &dst){
    FILE *f=create(dst);if(!f)return false;
    return close_write(f,append_file(f,src))&&equal(src,dst);
}
// Header kinds are explicit; never append one schema to another.
inline unsigned cumulative_header_kind(const char *data,size_t size){
    if(size<sizeof(HEADER)-1)return 0;
    if(!memcmp(data,HEADER,sizeof(HEADER)-1))return 1;
    if(!memcmp(data,HEADER_V2,sizeof(HEADER_V2)-1))return 2;
    return 0;
}
inline unsigned cumulative_file_kind(const string &p){
    FILE *f=fopen(p.c_str(),"rb");if(!f)return 0;
    char b[sizeof(HEADER)-1];const auto n=fread(b,1,sizeof(b),f);
    const auto kind=cumulative_header_kind(b,n);
    return fclose(f)==0?kind:0;
}
inline bool header_ok(const string &p){return cumulative_file_kind(p)!=0;}
inline bool payload_ok(const string &p){
    if(p.size()>MAX_PAYLOAD||!cumulative_header_kind(p.data(),p.size())||p.find('\0')!=string::npos)return false;
    return p.size()>=2&&p.compare(p.size()-2,2,"\r\n")==0;
}
// Strict cumulative CSV shape: eight fields, CRLF outside quotes, one
// header. No analytical reinterpretation of values.
inline bool cumulative_payload_ok(const string &p){
    if(!payload_ok(p)||!smartusb::c3::valid_utf8(p))return false;
    size_t col=0;bool quoted=false,closed=false,started=false;
    vector<string> fields;string value;
    auto push=[&](){fields.push_back(value);value.clear();closed=false;started=false;};
    constexpr const char *header[]={"Data misura","Ora","ID campione","NTU","Operatore","Data report","Sede","Cespite"};
    constexpr const char *header_v2[]={"Data misura","Ora","ID campione","NTU","Operatore","Data report","Note","Cespite"};
    for(size_t i=sizeof(HEADER)-1;i<p.size();++i){
        const char c=p[i];
        if(quoted){
            if(c=='"'){
                if(i+1<p.size()&&p[i+1]=='"'){value+='"';++i;}
                else {quoted=false;closed=true;}
            }else value+=c;
            continue;
        }
        if(c==';'){
            if(++col>=8)return false;
            push();
        }else if(c=='\r'){
            if(i+1>=p.size()||p[++i]!='\n'||col!=7)return false;
            push();bool repeated=true,repeated_v2=true;
            for(size_t j=0;j<8;++j){if(fields[j]!=header[j])repeated=false;if(fields[j]!=header_v2[j])repeated_v2=false;}
            if(repeated||repeated_v2)return false;
            fields.clear();col=0;
        }else if(c=='\n'||closed)return false;
        else if(c=='"'){if(started)return false;quoted=true;started=true;}
        else{value+=c;started=true;}
    }
    return !quoted&&!closed&&!started&&col==0&&fields.empty()&&value.empty();
}
inline bool valid_month(const string &m){return m.size()==7&&m[4]=='-'&&year_name(m.substr(0,4).c_str())&&month_name(m.substr(5).c_str());}
inline bool valid_job(const string &j){
    if(j.size()!=8)return false;
    for(char c:j)if(hex_digit(c)<0)return false;
    return true;
}
inline bool names(const string &dir,vector<string> &out,size_t limit=MAX_FILES,bool ignore_non_csv=false){
    DIR *d=opendir(dir.c_str());if(!d)return false;
    bool good=true;out.clear();
    for(;;){errno=0;dirent *e=readdir(d);if(!e){good=errno==0;break;}
        string n=e->d_name;
        if(n=="."||n=="..")continue;
        // PC logger shares the same CSV filter as consultation; isolated test folders remain strict.
        if(ignore_non_csv&&!smartusb::csv_suffix(n.c_str()))continue;
        if(!csv_name(n.c_str())||!regular(dir+"/"+n)||out.size()>=limit){good=false;break;}
        for(const auto &prior:out)if(strcasecmp(prior.c_str(),n.c_str())==0)good=false;
        if(!good)break;
        out.push_back(n);}
    if(closedir(d)!=0)good=false;
    std::sort(out.begin(),out.end());return good;
}
struct Item{string source,destination;};
// PC_WORKFLOW is the historical name of the normal local transaction format.
enum class Mode { FIELD_TEST, PC_WORKFLOW };
struct FileEdits { string name; std::vector<smartusb::c3::RawEdit> edits; };
using Corrections=vector<FileEdits>;
inline bool test_marker(const string &root,Mode mode){
    string marker;
    return mode==Mode::FIELD_TEST?
        small(root+"/ENABLE-TEST.txt",marker,64)&&marker=="SMARTUSB-FIELD-TEST\n":
        small(root+"/C3-PC-TEST.txt",marker,64)&&marker=="SMARTUSB-C3-PC-TEST\n";
}
inline string work_root(const string &root,Mode mode){
    return root+(mode==Mode::FIELD_TEST?"/work":"/.smartusb-work");
}
inline const FileEdits *file_edits(const Corrections &all,const string &name){
    for(const auto &file:all)if(file.name==name)return &file;
    return nullptr;
}
// Canonical edit manifest: filenames validated by csv_name, field values hex
// encoded so that tabs, quotes, and embedded newlines cannot change structure.
inline string hex_text(const string &s){
    constexpr char digits[]="0123456789abcdef";
    string out;
    for(unsigned char c:s){out+=digits[c>>4];out+=digits[c&15];}
    return out;
}
inline bool corrections_manifest(const Corrections &all,string &out){
    out="C3EDIT1\n";size_t total=0,bytes=0;string prior;
    if(all.size()>MAX_FILES)return false;
    for(const auto &file:all){
        if(!csv_name(file.name.c_str())||file.name.find('\0')!=string::npos||
           (!prior.empty()&&file.name<=prior)||file.edits.empty()||
           !smartusb::c3::valid_edits(file.edits))return false;
        for(const auto &e:file.edits){
            if(++total>smartusb::c3::raw_edit_limit)return false;
            bytes+=e.expected.size()+e.new_comment.size();
            if(bytes>8192)return false;
            out+=file.name+"\t"+std::to_string(e.record_index)+"\t"+
                 hex_text(e.expected)+"\t"+hex_text(e.new_comment)+"\n";
        }
        prior=file.name;
    }
    return out.size()<=32768;
}
inline bool matches_edits(const string &source,const string &corrected,const FileEdits &file){
    FILE *in=fopen(source.c_str(),"rb");if(!in)return false;
    FILE *out=fopen(corrected.c_str(),"rb");if(!out){fclose(in);return false;}
    const bool match=smartusb::c3::verify_patched(in,out,file.edits);
    const bool in_closed=fclose(in)==0,out_closed=fclose(out)==0;
    return match&&in_closed&&out_closed;
}
inline bool stage_edits(const string &source,const string &corrected,const FileEdits &file){
    FILE *in=fopen(source.c_str(),"rb");if(!in)return false;
    FILE *out=create(corrected);if(!out){fclose(in);return false;}
    const bool written=smartusb::c3::write_patched(in,out,file.edits);
    const bool in_closed=fclose(in)==0;
    return close_write(out,written&&in_closed)&&matches_edits(source,corrected,file);
}
inline string publish_source(const string &work,const string &name,const Corrections &all){
    return work+(file_edits(all,name)?"/corrected/":"/raw/")+name;
}
inline bool pending_work(const string &jobs,const string &except={}){
    DIR *d=opendir(jobs.c_str());
    if(!d)return errno!=ENOENT;
    bool pending=false;
    for(;;){errno=0;dirent *e=readdir(d);if(!e){if(errno)pending=true;break;}
        string n=e->d_name;
        if(n!=except&&valid_job(n)&&!absent(jobs+"/"+n+"/ready")&&absent(jobs+"/"+n+"/done")){pending=true;break;}}
    if(closedir(d)!=0)pending=true;
    return pending;
}
// Return to USB is not transaction recovery. Refuse even a partially staged
// job, malformed marker, or unreadable/bounded scan. Absent work directory
// on a normal acquisition volume is allowed.
inline bool safe_to_return(const string &jobs){
    DIR *d=opendir(jobs.c_str());
    if(!d)return errno==ENOENT;
    bool safe=true;unsigned visited=0;
    for(;;){
        errno=0;dirent *e=readdir(d);
        if(!e){if(errno)safe=false;break;}
        const string n=e->d_name;
        if(n=="."||n=="..")continue;
        if(++visited>256||!valid_job(n)||!directory(jobs+"/"+n)){safe=false;break;}
        string ready,done;
        if(!small(jobs+"/"+n+"/ready",ready,16)||ready!="READY\n"||
           !small(jobs+"/"+n+"/done",done,16)||done!="DONE\n"){safe=false;break;}
    }
    if(closedir(d)!=0)safe=false;
    return safe;
}
inline string cleanup_marker(const string &root){return root+"/.smartusb-cleanup";}
inline bool all_work_safe(const string &root){
    return absent(cleanup_marker(root))&&safe_to_return(root+"/FieldTest/work")&&safe_to_return(work_root(root,Mode::PC_WORKFLOW));
}
// PC transactions are disposable working copies, not retained evidence.
// A DONE directory before cleanup must still be reconciled before USB/SMB/OTA.
inline bool pc_work_reconciled(const string &root){
    if(!all_work_safe(root))return false;
    DIR *d=opendir(work_root(root,Mode::PC_WORKFLOW).c_str());
    if(!d)return errno==ENOENT;
    bool empty=true;
    for(;;){
        errno=0;dirent *e=readdir(d);
        if(!e){if(errno)empty=false;break;}
        if(strcmp(e->d_name,".")&&strcmp(e->d_name,"..")){empty=false;break;}
    }
    return closedir(d)==0&&empty;
}
inline bool name_taken(const string &dir,const string &name){
    DIR *d=opendir(dir.c_str());if(!d)return true;
    bool taken=false;
    for(;;){errno=0;dirent *e=readdir(d);if(!e){if(errno)taken=true;break;}
        if(!strcasecmp(name.c_str(),e->d_name)){taken=true;break;}}
    if(closedir(d)!=0)taken=true;
    return taken;
}
inline bool staged_cumulative_matches(const string &work,const string &payload,bool had_old){
    FILE *f=fopen((work+"/new").c_str(),"rb");if(!f)return false;
    bool good=true;size_t total=0;
    if(had_old){
        if(cumulative_file_kind(work+"/old")!=cumulative_header_kind(payload.data(),payload.size())){fclose(f);return false;}
        FILE *old=fopen((work+"/old").c_str(),"rb");
        if(!old)good=false;
        else{
            char a[1024],b[1024];
            for(;;){
                size_t n=fread(a,1,sizeof(a),old);total+=n;
                if(total>MAX_FILE||fread(b,1,n,f)!=n||memcmp(a,b,n)||ferror(old)||ferror(f)){good=false;break;}
                if(n<sizeof(a))break;
            }
            if(fclose(old)!=0)good=false;
        }
    }
    const size_t start=had_old?sizeof(HEADER)-1:0;
    for(size_t i=start;good&&i<payload.size();++i){
        if(++total>MAX_FILE||fgetc(f)!=static_cast<unsigned char>(payload[i]))good=false;
    }
    if(good&&(fgetc(f)!=EOF||ferror(f)))good=false;
    return fclose(f)==0&&good;
}
inline string collision(const string &dir,const string &name,const vector<Item> &plan){
    for(unsigned i=0;i<1000;++i){
        char suffix[16];snprintf(suffix,sizeof(suffix),"_%03u.csv",i);
        string n=i?name.substr(0,name.size()-4)+suffix:name;
        if(!csv_name(n.c_str()))continue;
        bool used=name_taken(dir,n);
        for(const auto &p:plan)if(strcasecmp(p.destination.c_str(),n.c_str())==0)used=true;
        if(!used)return n;
    }
    return {};
}
// V1 is historical. V2 stores the accepted civil date/source in the same
// immutable plan, before READY. Older firmware rejects V2 rather than
// accidentally replaying it with a different destination.
inline bool load_plan(const string &work,const string &month,vector<Item> &plan,bool &had_old,
                      c3::ClosureDate *accepted=nullptr){
    if(accepted)*accepted={};
    string data;if(!small(work+"/plan",data,8192))return false;
    const bool v2=data.compare(0,3,"V2\t")==0;
    string prefix=(v2?"V2\t":"V1\t")+month+"\t";
    if(data.compare(0,prefix.size(),prefix)!=0||data.size()<=prefix.size()+1)return false;
    char prior=data[prefix.size()];if(prior!='0'&&prior!='1')return false;
    had_old=prior=='1';size_t at=prefix.size()+1;
    if(v2){
        // TAB, date (10), TAB, origin (D/M), LF.
        if(data.size()<at+15||data[at]!='\t'||data[at+11]!='\t'||
           (data[at+12]!='D'&&data[at+12]!='M')||data[at+13]!='\n')return false;
        c3::ClosureDate date;
        std::memcpy(date.date,data.data()+at+1,10);
        date.source=data[at+12]=='D'?c3::ClosureDateSource::DEVICE:c3::ClosureDateSource::MANUAL;
        if(!c3::valid_closure_date(date,month.c_str()))return false;
        if(accepted)*accepted=date;
        at+=14;
    }else{
        if(data[at]!='\n')return false;
        ++at;
    }
    plan.clear();
    while(at<data.size()){
        size_t end=data.find('\n',at),tab=data.find('\t',at);
        if(end==string::npos||tab==string::npos||tab>=end||plan.size()>=MAX_FILES)return false;
        Item p{data.substr(at,tab-at),data.substr(tab+1,end-tab-1)};
        if(!csv_name(p.source.c_str())||!csv_name(p.destination.c_str()))return false;
        for(const auto &old:plan)if(!strcasecmp(p.source.c_str(),old.source.c_str())||!strcasecmp(p.destination.c_str(),old.destination.c_str()))return false;
        plan.push_back(p);at=end+1;
    }
    return !plan.empty();
}
// Returns a stable status string, never reports success after partial work.
inline const char *run(const string &root,const string &job,const string &month,const string &payload,
                       bool (*stop)(int)=nullptr,Mode mode=Mode::FIELD_TEST,
                       const Corrections &corrections={},void (*trace)(const char *)=nullptr,
                       const c3::ClosureDate *accepted=nullptr,
                       bool (*accepted_checkpoint)(void *)=nullptr,void *checkpoint_context=nullptr){
    if(trace)trace("VALIDATING_TRANSACTION");
    if(mode==Mode::FIELD_TEST&&!test_marker(root,mode))return "TEST_MARKER_REQUIRED";
    if(mode==Mode::PC_WORKFLOW&&!absent(cleanup_marker(root)))return "CLEANUP_PENDING";
    if(accepted&&(mode!=Mode::PC_WORKFLOW||!c3::valid_closure_date(*accepted,month.c_str())))
        return "INVALID_CLOSURE_DATE";
    string edits_manifest;
    if(!valid_job(job)||!valid_month(month)||!payload_ok(payload)||
       !corrections_manifest(corrections,edits_manifest)||
       (mode==Mode::FIELD_TEST&&!corrections.empty())||
       (mode==Mode::PC_WORKFLOW&&!cumulative_payload_ok(payload)))return "INVALID_REQUEST";
    const string src=root+"/logger",backup=root+"/Backup",year=backup+"/"+month.substr(0,4),
      dest=year+"/"+month.substr(5),raw=dest+"/Originali",cumulative=dest+"/"+month+".csv",
      jobs=work_root(root,mode),work=jobs+"/"+job;
    if(trace)trace("CREATING_DIRECTORIES");
    if(!directory(src)||!mkdir_ok(backup)||!mkdir_ok(year)||!mkdir_ok(dest)||!mkdir_ok(raw)||!mkdir_ok(jobs))return "DIRECTORY_ERROR";
    vector<Item> plan;bool had_old=false;
    if(absent(work)){
        // Stop even for an incomplete staging job. No new closure until
        // all earlier work is reconciled.
        if(!(mode==Mode::PC_WORKFLOW?pc_work_reconciled(root):safe_to_return(jobs)))return "OTHER_JOB_PENDING";
        vector<string> list;if(!names(src,list,MAX_FILES,mode==Mode::PC_WORKFLOW)||list.empty())return "NO_OR_INVALID_CSV";
        for(const auto &file:corrections)
            if(std::find(list.begin(),list.end(),file.name)==list.end())return "EDIT_SOURCE_MISSING";
        had_old=!absent(cumulative);
        if(had_old&&(!regular(cumulative)||!header_ok(cumulative)))return "INVALID_CUMULATIVE";
        if(had_old&&cumulative_file_kind(cumulative)!=cumulative_header_kind(payload.data(),payload.size()))return "CUMULATIVE_SCHEMA_CONFLICT";
        if(trace)trace("STAGING_FILES");
        if(!mkdir_ok(work)||!mkdir_ok(work+"/raw")||
           (!corrections.empty()&&!mkdir_ok(work+"/corrected")))return "WORK_ERROR";
        string manifest=(accepted?"V2\t":"V1\t")+month+"\t"+(had_old?"1":"0");
        if(accepted)manifest+="\t"+string(accepted->date)+"\t"+
            (accepted->source==c3::ClosureDateSource::DEVICE?"D":"M");
        manifest+="\n";
        for(const auto &name:list){
            string target=collision(raw,name,plan);if(target.empty())return "COLLISION";
            if(!copy_new(src+"/"+name,work+"/raw/"+name))return "STAGE_RAW_ERROR";
            if(const auto *edits=file_edits(corrections,name))
                if(!stage_edits(work+"/raw/"+name,work+"/corrected/"+name,*edits))return "STAGE_EDIT_ERROR";
            plan.push_back({name,target});manifest+=name+"\t"+target+"\n";
        }
        if(!save(work+"/payload",payload)||!save(work+"/plan",manifest)||
           (mode==Mode::PC_WORKFLOW&&!save(work+"/edits",edits_manifest)))return "STAGE_PLAN_ERROR";
        if(had_old&&!copy_new(cumulative,work+"/old"))return "STAGE_OLD_ERROR";
        FILE *f=create(work+"/new");if(!f)return "STAGE_NEW_ERROR";
        bool good=(!had_old||append_file(f,work+"/old"))&&append_file(f,work+"/payload",had_old?sizeof(HEADER)-1:0);
        if(!close_write(f,good)||!header_ok(work+"/new")||!save(work+"/ready","READY\n"))return "STAGE_NEW_ERROR";
    }
    if(trace)trace("VERIFYING_STAGING");
    string saved,ready;c3::ClosureDate stored_date;
    if(!small(work+"/ready",ready,16)||ready!="READY\n"||
       !small(work+"/payload",saved,MAX_PAYLOAD)||saved!=payload||!load_plan(work,month,plan,had_old,&stored_date))return "INCOMPLETE_OR_CONFLICTING_JOB";
    if(accepted&&!c3::same_closure_date(*accepted,stored_date))return "CLOSURE_DATE_CONFLICT";
    if(mode==Mode::PC_WORKFLOW){
        string stored;
        if(!small(work+"/edits",stored,32768)||stored!=edits_manifest)return "EDIT_MANIFEST_CONFLICT";
        for(const auto &file:corrections){
            if(std::none_of(plan.begin(),plan.end(),[&](const Item &i){return i.source==file.name;})||
               !matches_edits(work+"/raw/"+file.name,work+"/corrected/"+file.name,file))
                return "STAGED_EDIT_CHANGED";
        }
    }
    if(!staged_cumulative_matches(work,payload,had_old))return "STAGED_CUMULATIVE_CHANGED";
    // Durable acceptance is recorded only after the prepared plan and
    // cumulative have been validated, before the first publication.
    if(accepted_checkpoint&&!accepted_checkpoint(checkpoint_context))return "CLOSURE_ACCEPTANCE_UNCERTAIN";
    if(!absent(work+"/done")){
        string done;if(!small(work+"/done",done,16)||done!="DONE\n")return "INVALID_DONE";
        if(!equal(cumulative,work+"/new"))return "DONE_CUMULATIVE_CHANGED";
        for(const auto &p:plan)if(!equal(raw+"/"+p.destination,publish_source(work,p.source,corrections)))return "DONE_ORIGINAL_CHANGED";
        return "ALREADY_DONE";
    }
    vector<string> current_names;
    if(!names(src,current_names,MAX_FILES,mode==Mode::PC_WORKFLOW))return "SOURCE_LIST_ERROR";
    for(const auto &n:current_names){
        bool planned=false;for(const auto &p:plan)if(p.source==n)planned=true;
        if(!planned)return "UNEXPECTED_SOURCE";
    }
    // A missing source is only consistent with a previous removal after
    // ALL published outputs were verified. Never recreate blindly from staging.
    bool removed=false;
    for(const auto &p:plan)if(absent(src+"/"+p.source))removed=true;
    if(removed){
        if(!equal(cumulative,work+"/new"))return "MISSING_SOURCE_UNVERIFIED";
        for(const auto &p:plan)
            if(!equal(raw+"/"+p.destination,publish_source(work,p.source,corrections)))
                return "MISSING_SOURCE_UNVERIFIED";
    }
    if(trace)trace("PUBLISHING_ORIGINALS");
    if(stop&&stop(1))return "INJECTED_STOP";
    for(const auto &p:plan){
        const string stage=work+"/raw/"+p.source,target=raw+"/"+p.destination,source=src+"/"+p.source;
        if(!regular(stage)||(!absent(source)&&!equal(source,stage)))return "SOURCE_CHANGED";
        const string published=publish_source(work,p.source,corrections);
        if(absent(target)){if(!copy_new(published,target))return "PUBLISH_RAW_ERROR";}
        else if(!equal(published,target))return "ORIGINAL_CONFLICT";
    }
    if(trace)trace("PUBLISHING_CUMULATIVE");
    if(stop&&stop(2))return "INJECTED_STOP";
    if(!equal(cumulative,work+"/new")){
        if(!absent(cumulative)){
            if(!had_old||!equal(cumulative,work+"/old")||!absent(work+"/previous"))return "CUMULATIVE_CONFLICT";
            if(rename(cumulative.c_str(),(work+"/previous").c_str())!=0||!equal(work+"/previous",work+"/old"))return "OLD_RENAME_ERROR";
        }else if(had_old&&!equal(work+"/previous",work+"/old"))return "PREVIOUS_NOT_VERIFIED";
        if(!copy_new(work+"/new",cumulative))return "PUBLISH_CUMULATIVE_ERROR";
    }
    if(trace)trace("VERIFYING_ARCHIVE");
    if(stop&&stop(3))return "INJECTED_STOP";
    if(!equal(cumulative,work+"/new"))return "CUMULATIVE_VERIFY_ERROR";
    for(const auto &p:plan)if(!equal(raw+"/"+p.destination,publish_source(work,p.source,corrections)))return "ORIGINAL_VERIFY_ERROR";
    if(trace)trace("REMOVING_VERIFIED_SOURCES");
    for(const auto &p:plan){
        const string source=src+"/"+p.source;
        if(!absent(source)&&(!equal(source,work+"/raw/"+p.source)||unlink(source.c_str())!=0))return "SOURCE_REMOVE_ERROR";
        if(stop&&stop(4))return "INJECTED_STOP";
    }
    if(!save(work+"/done","DONE\n"))return "DONE_MARKER_ERROR";
    return "DONE";
}
// Parse only the exact canonical edit manifest previously persisted by run().
// The caller never supplies new analytical results or a new month on recovery.
inline bool unhex_text(const string &in,string &out){
    out.clear();
    if(in.size()%2||in.size()>2*smartusb::c3::raw_field_limit)return false;
    for(size_t i=0;i<in.size();i+=2){
        const int hi=hex_digit(in[i]),lo=hex_digit(in[i+1]);
        if(hi<0||lo<0)return false;
        out+=static_cast<char>((hi<<4)|lo);
    }
    return smartusb::c3::valid_utf8(out);
}
inline bool load_corrections(const string &work,Corrections &out){
    string data;out.clear();
    if(!small(work+"/edits",data,32768)||data.compare(0,8,"C3EDIT1\n"))return false;
    size_t at=8,total=0;
    while(at<data.size()){
        size_t end=data.find('\n',at),a=data.find('\t',at);
        if(end==string::npos||a==string::npos||a>=end)return false;
        size_t b=data.find('\t',a+1);
        if(b==string::npos||b>=end)return false;
        size_t c=data.find('\t',b+1);
        if(c==string::npos||c>=end||++total>smartusb::c3::raw_edit_limit)return false;
        string name=data.substr(at,a-at),index=data.substr(a+1,b-a-1);
        if(!csv_name(name.c_str())||name.find('\0')!=string::npos||
           index.empty()||index.size()>7)return false;
        size_t row=0;
        for(char d:index){if(d<'0'||d>'9')return false;row=row*10+static_cast<unsigned>(d-'0');}
        if(!row||row>smartusb::c3::raw_file_limit)return false;
        smartusb::c3::RawEdit e;e.record_index=row;
        if(!unhex_text(data.substr(b+1,c-b-1),e.expected)||
           !unhex_text(data.substr(c+1,end-c-1),e.new_comment))return false;
        if(out.empty()||out.back().name!=name){
            if(out.size()>=MAX_FILES)return false;
            out.push_back({name,{}});
        }
        out.back().edits.push_back(std::move(e));at=end+1;
    }
    string canonical;
    return corrections_manifest(out,canonical)&&canonical==data;
}
struct PendingJob{string root,job;Mode mode=Mode::FIELD_TEST;};
// Full bounded inspection of both work directories precedes any replay.
// Refuse unprepared/malformed work and multiple pending jobs. Only isolated
// FIELD_TEST replay requires its disposable-test marker.
inline bool find_pending(const string &root,Mode mode,vector<PendingJob> &out){
    const string jobs=work_root(root,mode);
    DIR *d=opendir(jobs.c_str());
    if(!d)return errno==ENOENT;
    unsigned visited=0;bool good=true;
    for(;;){
        errno=0;dirent *e=readdir(d);if(!e){good=errno==0;break;}
        const string n=e->d_name;
        if(n=="."||n=="..")continue;
        const string work=jobs+"/"+n;
        if(++visited>256||!valid_job(n)||!directory(work)){good=false;break;}
        string ready,done;
        if(!small(work+"/ready",ready,16)||ready!="READY\n"){good=false;break;}
        if(!absent(work+"/done")){
            if(!small(work+"/done",done,16)||done!="DONE\n"){good=false;break;}
            if(mode==Mode::FIELD_TEST)continue; // retained historical evidence
        }
        // PC DONE before cleanup is not "no work": re-verify the published
        // outputs against the staged plan before removing temporary copies.
        if(!out.empty()||(mode==Mode::FIELD_TEST&&!test_marker(root,mode))){good=false;break;}
        out.push_back({root,n,mode});
    }
    if(closedir(d)!=0)good=false;
    return good;
}
// Remove ONLY redundant working copies of an already verified completed
// PC job. A durable, separate cleanup marker precedes removal. The final
// done marker is deleted last, and the cleanup marker survives until the
// job directory is gone. Nothing under logger or Backup is ever removed here.
inline bool remove_if_present(const string &path){
    return absent(path)||(regular(path)&&unlink(path.c_str())==0);
}
inline bool cleanup_entries(const string &work,vector<string> &files,vector<string> &dirs){
    DIR *d=opendir(work.c_str());if(!d)return false;
    bool good=true;unsigned visited=0;
    for(;;){
        errno=0;dirent *e=readdir(d);if(!e){good=errno==0;break;}
        const string n=e->d_name;
        if(n=="."||n=="..")continue;
        if(++visited>10){good=false;break;}
        const string path=work+"/"+n;
        if(n=="raw"||n=="corrected"){
            vector<string> list;
            if(!directory(path)||!names(path,list)){good=false;break;}
            for(const auto &name:list)files.push_back(path+"/"+name);
            dirs.push_back(path);
        }else if(n=="plan"||n=="payload"||n=="edits"||n=="old"||n=="new"||n=="previous"){
            if(!regular(path)){good=false;break;}
            files.push_back(path);
        }else if(n=="ready"||n=="done"){
            string value;
            if(!small(path,value,16)||value!=(n=="ready"?"READY\n":"DONE\n")){good=false;break;}
        }else{good=false;break;}
    }
    if(closedir(d)!=0)good=false;
    return good;
}
inline bool finish_pc_cleanup(const string &root,bool (*stop)(int)=nullptr){
    const string marker=cleanup_marker(root);
    if(absent(marker))return true;
    string data;
    if(!small(marker,data,32)||data.size()!=18||data.compare(0,9,"C3CLEAN1\t")||
       data.back()!='\n')return false;
    const string job=data.substr(9,8);
    if(!valid_job(job)||data!="C3CLEAN1\t"+job+"\n")return false;
    const string work=work_root(root,Mode::PC_WORKFLOW)+"/"+job;
    if(!absent(work)){
        vector<string> files,dirs;
        if(!directory(work)||!cleanup_entries(work,files,dirs))return false;
        // A missing DONE is allowed only after the last removal step,
        // with no working copies or READY left to delete.
        if(absent(work+"/done")&&(!files.empty()||!dirs.empty()||!absent(work+"/ready")))return false;
        for(const auto &p:files)if(!remove_if_present(p))return false;
        if(stop&&stop(1))return false;
        for(const auto &p:dirs)if(rmdir(p.c_str())!=0)return false;
        if(stop&&stop(2))return false;
        if(!remove_if_present(work+"/ready"))return false;
        if(stop&&stop(3))return false;
        if(!remove_if_present(work+"/done"))return false;
        if(stop&&stop(4))return false;
        if(rmdir(work.c_str())!=0)return false;
    }
    if(stop&&stop(5))return false;
    return remove_if_present(marker);
}
inline bool cleanup_completed_pc(const string &root,const string &job,const string &month,
                                  const string &payload,const Corrections &edits,
                                  bool (*stop)(int)=nullptr){
    if(!valid_job(job)||!all_work_safe(root))return false;
    const string work=work_root(root,Mode::PC_WORKFLOW)+"/"+job;
    string done;
    if(!small(work+"/done",done,16)||done!="DONE\n"||
       strcmp(run(root,job,month,payload,nullptr,Mode::PC_WORKFLOW,edits),"ALREADY_DONE"))return false;
    vector<string> files,dirs;
    if(!cleanup_entries(work,files,dirs))return false;
    if(!save(cleanup_marker(root),"C3CLEAN1\t"+job+"\n"))return false;
    return finish_pc_cleanup(root,stop);
}
inline const char *recover_pc_work(const string &root,
    bool (*archive_checkpoint)(const string &,const string &,void *)=nullptr,void *context=nullptr){
    if(!finish_pc_cleanup(root))return "CLEANUP_RECOVERY_BLOCKED";
    vector<PendingJob> pending;
    if(!find_pending(root+"/FieldTest",Mode::FIELD_TEST,pending)||
       !find_pending(root,Mode::PC_WORKFLOW,pending))return "AMBIGUOUS_OR_UNPREPARED_WORK";
    if(pending.empty())return "NO_PENDING_WORK";
    const auto &p=pending.front();
    const string work=work_root(p.root,p.mode)+"/"+p.job;
    string plan,payload;
    if(!small(work+"/plan",plan,8192)||plan.size()<12||
       (plan.compare(0,3,"V1\t")&&plan.compare(0,3,"V2\t"))||
       !small(work+"/payload",payload,MAX_PAYLOAD))return "RECOVERY_PLAN_INVALID";
    const string month=plan.substr(3,7);
    Corrections corrections;
    if(!valid_month(month)||(p.mode==Mode::PC_WORKFLOW&&!load_corrections(work,corrections)))
        return "RECOVERY_PLAN_INVALID";
    const char *result=run(p.root,p.job,month,payload,nullptr,p.mode,corrections);
    if((!strcmp(result,"DONE")||!strcmp(result,"ALREADY_DONE"))&&all_work_safe(root)){
        if(p.mode==Mode::PC_WORKFLOW){
            if(archive_checkpoint&&!archive_checkpoint(p.job,month,context))return "ARCHIVE_OUTCOME_UNCERTAIN";
            if(!cleanup_completed_pc(p.root,p.job,month,payload,corrections))return "ARCHIVE_DONE_CLEANUP_PENDING";
        }
        return "RECOVERED";
    }
    return result;
}
}
