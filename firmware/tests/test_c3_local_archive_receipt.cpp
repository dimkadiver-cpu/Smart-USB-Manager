#include "c3_local_archive_receipt.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <cstdio>
using namespace smartusb::archive_test;
namespace lr=smartusb::archive_test::local_receipt;
// Deterministic host fixture for the injected digest interface, not SHA-256.
// ESP builds parse the separate mbedtls provider; test real digests on device.
static bool fixture_stamp(const string &path,lr::Stamp &out){
    string bytes;if(!small(path,bytes,MAX_FILE))return false;
    uint64_t h=14695981039346656037ULL;
    for(unsigned char c:bytes){h^=c;h*=1099511628211ULL;}
    char hex[17]{};snprintf(hex,sizeof(hex),"%016llx",static_cast<unsigned long long>(h));
    out={bytes.size(),string(hex)+hex+hex+hex};return true;
}
int main(){
    char path[]="/tmp/smartusb-receipt-XXXXXX";assert(mkdtemp(path));
    const string root=path,job="abcdef01",month="2026-12",payload=HEADER;
    assert(mkdir_ok(root+"/logger"));
    // Ordinary C3 receipt persistence and recovery must work on a blank FAT32 layout without a test marker.
    assert(absent(root+"/C3-PC-TEST.txt"));
    assert(save(root+"/logger/Test.csv","original"));
    lr::Receipt r,check;
    assert(lr::load(root,job,r)==lr::Load::ABSENT);
    assert(!lr::make_verified(root,job,month,payload,{},fixture_stamp,r));
    smartusb::c3::ClosureDate date;
    std::memcpy(date.date,"2026-12-14",10);date.source=smartusb::c3::ClosureDateSource::MANUAL;
    assert(!strcmp(run(root,job,month,payload,nullptr,Mode::PC_WORKFLOW,{},nullptr,&date),"DONE"));
    assert(lr::make_verified(root,job,month,payload,{},fixture_stamp,r));
    assert(r.origin=='M'&&r.date=="2026-12-14"&&r.originals.size()==1&&r.originals[0].before.bytes==8);
    string bytes;assert(lr::encode(r,bytes)&&lr::decode(bytes,check));
    assert(!lr::decode(bytes.substr(0,bytes.size()-1),check));
    assert(!lr::decode(bytes+"X\n",check));
    assert(lr::persist(root,r)&&lr::persist(root,r));
    assert(lr::load(root,job,check)==lr::Load::VALID&&lr::verify_outputs(root,check,fixture_stamp));
    auto conflict=r;conflict.origin='D';assert(!lr::persist(root,conflict));
    assert(lr::load(root,job,check)==lr::Load::VALID&&check.origin=='M');
    auto bad=r;bad.originals.push_back(bad.originals.front());assert(!lr::encode(bad,bytes));
    const auto original=lr::month_dir(root,month)+"/Originali/Test.csv";
    assert(unlink(original.c_str())==0&&save(original,"tampered"));
    assert(!lr::verify_outputs(root,r,fixture_stamp));
    assert(regular(work_root(root,Mode::PC_WORKFLOW)+"/"+job+"/raw/Test.csv"));
    assert(!lr::make_verified(root,job,month,payload,{},fixture_stamp,check));
    const string other="abcdef02";
    assert(save(lr::receipt_path(root,other),"partial"));
    assert(lr::load(root,other,check)==lr::Load::INVALID);
    conflict=r;conflict.job=other;assert(!lr::persist(root,conflict));
    assert(unlink(original.c_str())==0&&save(original,"original"));
    assert(lr::cleanup_verified(root,job,fixture_stamp));
    assert(cleanup_completed_pc(root,job,month,payload,{},[](int cut){return cut==2;})==false);
    assert(lr::cleanup_verified(root,job,fixture_stamp));
    assert(unlink(original.c_str())==0&&save(original,"tampered"));
    assert(!lr::cleanup_verified(root,job,fixture_stamp));
    assert(unlink(original.c_str())==0&&save(original,"original"));
    assert(lr::cleanup_verified(root,job,fixture_stamp)&&finish_pc_cleanup(root));
    assert(lr::load(root,job,check)==lr::Load::VALID&&pc_work_reconciled(root));
    // Reproduce a DONE transaction with no receipt (interruption before receipt write).
    const string recovery_job="abcdef03";
    assert(save(root+"/logger/Recovery.csv","recovery original"));
    assert(!strcmp(run(root,recovery_job,month,payload,nullptr,Mode::PC_WORKFLOW,{},nullptr,&date),"DONE"));
    assert(lr::load(root,recovery_job,check)==lr::Load::ABSENT&&!pc_work_reconciled(root));
    assert(lr::persist_verified(root,recovery_job,month,payload,{},fixture_stamp));
    assert(lr::cleanup_verified(root,recovery_job,fixture_stamp));
    assert(cleanup_completed_pc(root,recovery_job,month,payload,{}));
    assert(pc_work_reconciled(root)&&absent(root+"/C3-PC-TEST.txt"));
    std::filesystem::remove_all(root);
    std::puts("PASS local archive receipt codec, immutable persistence, readback and output verification (fixture digest)");
}
