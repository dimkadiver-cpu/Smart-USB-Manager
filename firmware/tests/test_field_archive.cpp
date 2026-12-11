#include "field_archive.hpp"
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
    std::filesystem::remove_all(root);std::cout<<"PASS real filesystem test archive, retries, collisions, zero results and interrupted stages\n";
}
