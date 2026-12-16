#include "field_archive.hpp"
#include "c3_pc_recovery_inspection.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <iostream>
using namespace smartusb::archive_test;
static int cut=0;
static bool interrupt(int at){return at==cut;}
int main(){
    char path[]="/tmp/smartusb-archive-XXXXXX";assert(mkdtemp(path));
    const string root=path;
    assert(mkdir_ok(root+"/logger"));
    assert(safe_to_return(root+"/work"));
    const string row="01/12/2026;08:00:00;001;0.12;TEST;10/12/2026;LAB;T\r\n";
    const string payload=string(HEADER)+row;
    assert(!strcmp(run(root,"12345678","2026-12",payload),"TEST_MARKER_REQUIRED"));
    assert(save(root+"/ENABLE-TEST.txt","SMARTUSB-FIELD-TEST\n"));
    for(int i=1;i<=4;++i){
        const string job="0000000"+std::to_string(i);
        const string source=root+"/logger/POC.CSV";
        assert(save(source,"synthetic "+std::to_string(i)));
        assert(save(root+"/logger/other.csv","other "+std::to_string(i)));
        cut=i;assert(!strcmp(run(root,job,"2026-12",payload,interrupt),"INJECTED_STOP"));
        assert(!safe_to_return(root+"/work"));
        assert(!strcmp(run(root,job,"2026-12",payload),"DONE"));
        assert(safe_to_return(root+"/work"));
        assert(absent(source)&&absent(root+"/logger/other.csv"));
        assert(!strcmp(run(root,job,"2026-12",payload),"ALREADY_DONE"));
        string actual;assert(small(root+"/Backup/2026/12/2026-12.csv",actual,10000));
        string expected=HEADER;for(int j=0;j<i;++j)expected+=row;
        assert(actual==expected);
    }
    assert(mkdir_ok(root+"/work/abcdef00"));
    assert(!safe_to_return(root+"/work")); // incomplete staging without ready
    std::filesystem::remove_all(root+"/work/abcdef00");
    assert(safe_to_return(root+"/work"));
    assert(save(root+"/logger/POC.CSV","new raw"));
    assert(!strcmp(run(root,"00000005","2026-12",HEADER),"DONE")); // explicit zero results
    string actual;assert(small(root+"/Backup/2026/12/2026-12.csv",actual,10000));
    string expected=HEADER;for(int i=0;i<4;i++)expected+=row;assert(actual==expected);
    assert(save(root+"/logger/POC.CSV","conflict fixture"));
    cut=1;assert(!strcmp(run(root,"00000006","2026-12",payload,interrupt),"INJECTED_STOP"));
    assert(!strcmp(run(root,"00000007","2026-12",payload),"OTHER_JOB_PENDING"));
    assert(!strcmp(run(root,"00000006","2026-12",string(HEADER)),"INCOMPLETE_OR_CONFLICTING_JOB"));
    assert(!strcmp(run(root,"00000006","2026-12",payload),"DONE"));
    assert(save(root+"/logger/POC.CSV","new raw after 6"));
    cut=1;assert(!strcmp(run(root,"00000008","2026-12",payload,interrupt),"INJECTED_STOP"));
    assert(save(root+"/logger/extra.csv","unexpected"));
    assert(!strcmp(run(root,"00000008","2026-12",payload),"UNEXPECTED_SOURCE"));
    assert(unlink((root+"/logger/extra.csv").c_str())==0);
    assert(!strcmp(run(root,"00000008","2026-12",payload),"DONE"));
    assert(save(root+"/logger/POC.CSV","tamper source"));
    assert(!strcmp(run(root,"00000009","2026-12",payload,interrupt),"INJECTED_STOP"));
    assert(unlink((root+"/work/00000009/new").c_str())==0);
    assert(save(root+"/work/00000009/new","bad"));
    assert(!strcmp(run(root,"00000009","2026-12",payload),"STAGED_CUMULATIVE_CHANGED"));
    assert(regular(root+"/logger/POC.CSV"));
    assert(!safe_to_return(root+"/work"));
    assert(cumulative_payload_ok(payload)&&cumulative_payload_ok(HEADER));
    const string field_payload=string(HEADER)+"11/12/2026;08:49:30;vasiok;<0.1;TEST;13/12/2026;;\r\n"
        "11/12/2026;09:25:32;1146430;<0.1;TEST;13/12/2026;;\r\n"
        "11/12/2026;09:26:30;1145843;<0.1;TEST;13/12/2026;;\r\n";
    assert(cumulative_payload_ok(field_payload));
    assert(!cumulative_payload_ok(string(HEADER)+"a;b\r\n"));
    assert(!cumulative_payload_ok(string(HEADER)+HEADER));
    const string new_payload=string(HEADER_V2)+"01/12/2026;08:00:00;001;0.12;TEST;10/12/2026;\"nota; prova\";T\r\n";
    assert(cumulative_payload_ok(new_payload)&&!cumulative_payload_ok(string(HEADER_V2)+HEADER));
    const string schema=root+"/schema";assert(mkdir_ok(schema)&&mkdir_ok(schema+"/logger"));
    assert(save(schema+"/logger/One.csv","one"));
    assert(!strcmp(run(schema,"12345670","2026-12",new_payload,nullptr,Mode::PC_WORKFLOW),"DONE"));
    assert(cleanup_completed_pc(schema,"12345670","2026-12",new_payload,{}));
    assert(save(schema+"/logger/Two.csv","two"));
    assert(!strcmp(run(schema,"12345671","2026-12",payload,nullptr,Mode::PC_WORKFLOW),"CUMULATIVE_SCHEMA_CONFLICT"));
    assert(regular(schema+"/logger/Two.csv")&&pc_work_reconciled(schema));
    assert(!strcmp(run(schema,"12345672","2026-12",new_payload,nullptr,Mode::PC_WORKFLOW),"DONE"));
    string new_actual;assert(small(schema+"/Backup/2026/12/2026-12.csv",new_actual,10000));assert(new_actual==new_payload+new_payload.substr(sizeof(HEADER_V2)-1));
    assert(cleanup_completed_pc(schema,"12345672","2026-12",new_payload,{}));
    // Real-layout PC-only candidate, marker required, exact corrected bytes,
    // interrupted publication and retry. Never touch the FieldTest source.
    const string pc=root+"/pc";
    assert(mkdir_ok(pc)&&mkdir_ok(pc+"/logger"));
    string h="TL2310\r\nNumero di serie,TEST\r\nLocation:,TEST\r\nVersione strumento:,TEST\r\n";
    for(size_t i=0;i<34;++i){if(i)h+=',';h+=smartusb::c3::tl2310_header[i];}
    h+="\r\n";
    auto reading=[](const string &id){
        string s;
        for(size_t i=0;i<34;++i){
            if(i)s+=',';
            if(i==0)s+="2026/12/01 08:00:00";
            if(i==1)s+="Reading Log";
            if(i==2)s+="0.125";
            if(i==3)s+="NTU";
            if(i==22)s+=id;
        }
        return s+"\r\n";
    };
    assert(save(pc+"/logger/Test.csv",h+reading("old")));
    assert(save(pc+"/logger/Other.csv",h+reading("002")));
    const Corrections edits={{"Test.csv",{{1,"old","001"}}}};
    assert(absent(pc+"/C3-PC-TEST.txt")); // normal close must never need a test marker
    const string empty=root+"/empty";
    assert(mkdir_ok(empty)&&pc_work_reconciled(empty));
    assert(smartusb::c3::inspect_pc_recovery(empty).work==smartusb::c3::RecoveryWork::NO_PENDING);
    assert(!strcmp(recover_pc_work(empty),"NO_PENDING_WORK"));
    assert(absent(empty+"/logger")&&absent(empty+"/Backup")&&absent(empty+"/C3-PC-TEST.txt"));
    const string lock=pc+"/logger/.~lock.Test.csv#";
    assert(save(lock,"lock fixture"));
    vector<string> selected;
    assert(!names(pc+"/logger",selected)); // isolated workflow still fails closed
    assert(names(pc+"/logger",selected,MAX_FILES,true)&&selected.size()==2);
    assert(save(pc+"/logger/.unsupported.csv","invalid CSV"));
    assert(!names(pc+"/logger",selected,MAX_FILES,true));
    assert(unlink((pc+"/logger/.unsupported.csv").c_str())==0);
    cut=3;
    assert(!strcmp(run(pc,"12345678","2026-12",payload,interrupt,Mode::PC_WORKFLOW,edits),"INJECTED_STOP"));
    assert(!safe_to_return(work_root(pc,Mode::PC_WORKFLOW)));
    assert(regular(pc+"/logger/Test.csv"));
    assert(!strcmp(run(pc,"12345678","2026-12",payload,nullptr,Mode::PC_WORKFLOW,{}),"EDIT_MANIFEST_CONFLICT"));
    assert(!strcmp(run(pc,"12345678","2026-12",payload,nullptr,Mode::PC_WORKFLOW,edits),"DONE"));
    assert(safe_to_return(work_root(pc,Mode::PC_WORKFLOW)));
    assert(absent(pc+"/logger/Test.csv")&&absent(pc+"/logger/Other.csv"));
    assert(regular(lock)&&small(lock,actual,100)&&actual=="lock fixture");
    assert(small(pc+"/Backup/2026/12/Originali/Test.csv",actual,10000)&&actual==h+reading("001"));
    assert(small(pc+"/Backup/2026/12/Originali/Other.csv",actual,10000)&&actual==h+reading("002"));
    assert(small(pc+"/Backup/2026/12/2026-12.csv",actual,10000)&&actual==payload);
    assert(!strcmp(run(pc,"12345678","2026-12",payload,nullptr,Mode::PC_WORKFLOW,edits),"ALREADY_DONE"));
    // A cut after DONE and before cleanup marker must not silently skip
    // reconciliation. The original verified output remains unchanged.
    assert(!pc_work_reconciled(pc)); // DONE is not a clean handoff yet
    assert(smartusb::c3::inspect_pc_recovery(pc).work==smartusb::c3::RecoveryWork::DONE);
    assert(!strcmp(recover_pc_work(pc),"RECOVERED"));
    assert(pc_work_reconciled(pc));
    assert(smartusb::c3::inspect_pc_recovery(pc).work==smartusb::c3::RecoveryWork::NO_PENDING);
    assert(absent(work_root(pc,Mode::PC_WORKFLOW)+"/12345678"));
    assert(!strcmp(recover_pc_work(pc),"NO_PENDING_WORK"));
    // Recovery reconstructs the original job, month, payload and edits from
    // durable files, without browser state. Test all four cut points.
    for(int i=1;i<=4;++i){
        const string job="0000000"+std::to_string(i);
        assert(save(pc+"/logger/Test.csv",h+reading("old")));
        cut=i;
        assert(!strcmp(run(pc,job,"2026-12",payload,interrupt,Mode::PC_WORKFLOW,edits),"INJECTED_STOP"));
        assert(!strcmp(recover_pc_work(pc),"RECOVERED"));
        assert(!strcmp(recover_pc_work(pc),"NO_PENDING_WORK"));
        assert(absent(pc+"/logger/Test.csv"));
        string cumulative;assert(small(pc+"/Backup/2026/12/2026-12.csv",cumulative,10000));
        string oracle=HEADER;for(int n=0;n<=i;++n)oracle+=row;
        assert(cumulative==oracle);
    }
    assert(save(pc+"/logger/Test.csv",h+reading("old")));
    cut=1;
    assert(!strcmp(run(pc,"00000005","2026-12",payload,interrupt,Mode::PC_WORKFLOW,edits),"INJECTED_STOP"));
    assert(unlink((pc+"/logger/Test.csv").c_str())==0);
    assert(!strcmp(recover_pc_work(pc),"MISSING_SOURCE_UNVERIFIED"));
    assert(!safe_to_return(work_root(pc,Mode::PC_WORKFLOW)));
    assert(save(pc+"/logger/Test.csv",h+reading("old")));
    const string work=work_root(pc,Mode::PC_WORKFLOW)+"/00000005";
    assert(unlink((work+"/edits").c_str())==0);
    assert(save(work+"/edits","C3EDIT1\nTest.csv\t01\t6f6c64\t303031\n"));
    assert(!strcmp(recover_pc_work(pc),"RECOVERY_PLAN_INVALID"));
    assert(regular(pc+"/logger/Test.csv"));
    assert(mkdir_ok(work_root(pc,Mode::PC_WORKFLOW)+"/00000006"));
    assert(!strcmp(recover_pc_work(pc),"AMBIGUOUS_OR_UNPREPARED_WORK"));
    // Cleanup interruption at every checkpoint leaves published outputs
    // intact. Restarting cleanup is idempotent and removes only work copies.
    const string clean=root+"/clean";
    assert(mkdir_ok(clean)&&mkdir_ok(clean+"/logger"));
    assert(absent(clean+"/C3-PC-TEST.txt"));
    for(int i=1;i<=5;++i){
        const string job="0000000"+std::to_string(i);
        assert(save(clean+"/logger/Test.csv",h+reading("old")));
        assert(!strcmp(run(clean,job,"2026-12",payload,nullptr,Mode::PC_WORKFLOW,edits),"DONE"));
        cut=i;
        assert(!cleanup_completed_pc(clean,job,"2026-12",payload,edits,interrupt));
        assert(!all_work_safe(clean));
        const auto inspection=smartusb::c3::inspect_pc_recovery(clean);
        assert(inspection.work==smartusb::c3::RecoveryWork::CLEANUP&&inspection.job==job);
        assert(!strcmp(recover_pc_work(clean),"NO_PENDING_WORK"));
        assert(all_work_safe(clean));
        assert(absent(work_root(clean,Mode::PC_WORKFLOW)+"/"+job));
        assert(absent(cleanup_marker(clean)));
        string cumulative;assert(small(clean+"/Backup/2026/12/2026-12.csv",cumulative,10000));
        string oracle=HEADER;for(int n=0;n<i;++n)oracle+=row;
        assert(cumulative==oracle);
    }
    assert(save(clean+"/logger/Test.csv",h+reading("old")));
    assert(!strcmp(run(clean,"12345678","2026-12",payload,nullptr,Mode::PC_WORKFLOW,edits),"DONE"));
    const string donework=work_root(clean,Mode::PC_WORKFLOW)+"/12345678";
    assert(save(donework+"/unexpected","keep"));
    assert(!cleanup_completed_pc(clean,"12345678","2026-12",payload,edits));
    assert(regular(donework+"/unexpected")&&regular(donework+"/raw/Test.csv"));
    assert(!strcmp(recover_pc_work(clean),"ARCHIVE_DONE_CLEANUP_PENDING"));
    assert(regular(donework+"/unexpected")&&regular(donework+"/raw/Test.csv"));
    // V2 immutable date: manual acceptance, retry on different date blocked,
    // boot replay with no clock uses stored plan, without a second append.
    const string dated=root+"/dated";
    assert(mkdir_ok(dated)&&mkdir_ok(dated+"/logger"));
    assert(absent(dated+"/C3-PC-TEST.txt"));
    assert(save(dated+"/logger/Test.csv",h+reading("old")));
    smartusb::c3::ClosureDate date,other_date,read_date;
    assert(smartusb::c3::resolve_closure_date(nullptr,"2026-12-13",date));
    assert(smartusb::c3::resolve_closure_date(nullptr,"2026-12-14",other_date));
    // Failure to record durable acceptance must leave source and READY
    // intact, without publishing an archive.
    assert(!strcmp(run(dated,"a0000001","2026-12",payload,nullptr,Mode::PC_WORKFLOW,edits,nullptr,&date,
        [](void *){return false;},nullptr),"CLOSURE_ACCEPTANCE_UNCERTAIN"));
    assert(regular(dated+"/logger/Test.csv"));
    assert(absent(dated+"/Backup/2026/12/2026-12.csv"));
    assert(smartusb::c3::inspect_pc_recovery(dated).work==smartusb::c3::RecoveryWork::READY);
    assert(mkdir_ok(work_root(dated,Mode::PC_WORKFLOW)+"/bbbbbbbb"));
    assert(smartusb::c3::inspect_pc_recovery(dated).work==smartusb::c3::RecoveryWork::AMBIGUOUS);
    assert(rmdir((work_root(dated,Mode::PC_WORKFLOW)+"/bbbbbbbb").c_str())==0);
    cut=1;
    assert(!strcmp(run(dated,"a0000001","2026-12",payload,interrupt,Mode::PC_WORKFLOW,edits,nullptr,&date),"INJECTED_STOP"));
    vector<Item> date_plan;bool old_date=false;
    assert(load_plan(work_root(dated,Mode::PC_WORKFLOW)+"/a0000001","2026-12",date_plan,old_date,&read_date));
    assert(smartusb::c3::same_closure_date(date,read_date));
    assert(!strcmp(run(dated,"a0000001","2026-12",payload,nullptr,Mode::PC_WORKFLOW,edits,nullptr,&other_date),"CLOSURE_DATE_CONFLICT"));
    assert(!strcmp(run(dated,"a0000001","2027-01",payload,nullptr,Mode::PC_WORKFLOW,edits,nullptr,&date),"INVALID_CLOSURE_DATE"));
    assert(!strcmp(recover_pc_work(dated),"RECOVERED"));
    assert(!strcmp(recover_pc_work(dated),"NO_PENDING_WORK"));
    assert(small(dated+"/Backup/2026/12/2026-12.csv",actual,10000)&&actual==payload);
    const string monthly=root+"/monthly";
    assert(mkdir_ok(monthly));
    for(unsigned i=0;i<17;++i)assert(save(monthly+"/test"+std::to_string(i)+".csv","fixture"));
    vector<string> many;
    assert(!names(monthly,many)); // closure limit unchanged
    assert(names(monthly,many,MAX_MONTH_ORIGINALS)&&many.size()==17);
    std::filesystem::remove_all(root);std::cout<<"PASS real filesystem test archive, retries, collisions, zero results and interrupted stages\n";
}
