#pragma once
#include "field_archive.hpp"
#include "c3_storage_boot_policy.hpp"
namespace smartusb::c3 {
struct PcRecoveryPlan {
    RecoveryWork work=RecoveryWork::AMBIGUOUS;
    std::string job;
};
// Read-only classification before automatic replay. Manual recovery retains
// its historical explicitly inspected path. No new mutation of FieldTest.
inline PcRecoveryPlan inspect_pc_recovery(const std::string &root){
    using namespace smartusb::archive_test;
    if(pc_work_reconciled(root))return {RecoveryWork::NO_PENDING,{}};
    if(!test_marker(root,Mode::PC_WORKFLOW)||!safe_to_return(root+"/FieldTest/work"))return {};
    const auto jobs=work_root(root,Mode::PC_WORKFLOW);
    const auto marker=cleanup_marker(root);
    if(!absent(marker)){
        std::string value;
        if(!small(marker,value,32)||value.size()!=18||value.compare(0,9,"C3CLEAN1\t")||
           value.back()!='\n')return {};
        const auto job=value.substr(9,8);
        if(!valid_job(job)||value!="C3CLEAN1\t"+job+"\n")return {};
        DIR *d=opendir(jobs.c_str());
        if(!d&&errno!=ENOENT)return {};
        bool good=true;
        if(d){
            for(;;){
                errno=0;dirent *e=readdir(d);
                if(!e){if(errno)good=false;break;}
                const std::string name=e->d_name;
                if(name=="."||name=="..")continue;
                if(name!=job){good=false;break;}
            }
            if(closedir(d)!=0)good=false;
        }
        if(!good)return {};
        const auto work=jobs+"/"+job;
        if(!absent(work)){
            std::vector<std::string> files,dirs;
            if(!directory(work)||!cleanup_entries(work,files,dirs))return {};
            if(absent(work+"/done")&&(!files.empty()||!dirs.empty()||!absent(work+"/ready")))return {};
        }
        // Caller must independently verify a durable local receipt and outputs.
        return {RecoveryWork::CLEANUP,job};
    }
    std::vector<PendingJob> pending;
    if(!find_pending(root,Mode::PC_WORKFLOW,pending))return {};
    if(pending.empty())return pc_work_reconciled(root)?PcRecoveryPlan{RecoveryWork::NO_PENDING,{}}:PcRecoveryPlan{};
    if(pending.size()!=1)return {};
    const auto job=pending.front().job;
    return {absent(jobs+"/"+job+"/done")?RecoveryWork::READY:RecoveryWork::DONE,job};
}
}
