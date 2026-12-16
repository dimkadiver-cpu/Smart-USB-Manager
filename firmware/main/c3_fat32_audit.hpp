#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

// Conservative read-only FAT32 structural auditor.
// Not a filesystem repair utility or a proof of file content authenticity.
// Unsupported layout, damaged/dirty flags, allocation ambiguity, IO/resource
// limits all mean "no automatic recovery". Never format or write sectors.
namespace smartusb::c3::fat32 {
enum class Result { VERIFIED, UNSUPPORTED, INCONSISTENT, IO_ERROR, RESOURCE_LIMIT };
struct Source {
    uint64_t sectors=0; // 512-byte logical sectors only
    bool (*read)(void *,uint32_t,uint8_t *)=nullptr;
    void *context=nullptr;
};
// FAT32 cluster numbers 0x0ffffff0 and above are reserved.
constexpr uint32_t max_fat32_clusters=0x0fffffeeu;
constexpr uint32_t max_probe_reads=4096, max_reads=UINT32_MAX;
constexpr size_t audit_bitmap_bytes=32768;
constexpr uint32_t audit_window_clusters=uint32_t(audit_bitmap_bytes*8);
struct ProbeResult { Result result=Result::INCONSISTENT; bool pc_marker=false, work_pending=false; };
constexpr size_t name_slots=4096, max_names=name_slots/2, max_depth=12;
inline uint16_t le16(const uint8_t *p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
inline uint32_t le32(const uint8_t *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline bool signature(const uint8_t *p){return p[510]==0x55&&p[511]==0xaa;}
inline bool eoc(uint32_t v){return v>=0x0ffffff8u&&v<=0x0fffffffu;}
class Auditor {
public:
    explicit Auditor(Source s):source_(s){}
    // Limited clean-path inspection: actual FAT32 geometry, clean flags,
    // transaction directories; optionally inspect the legacy restricted OTA trial
    // marker. Ordinary cards never need to open that file. Not a full FAT audit.
    ProbeResult probe(bool inspect_pc_marker=true){
        read_limit_=max_probe_reads;
        if(!source_.read||!source_.sectors||source_.sectors>0xffffffffull)return {Result::UNSUPPORTED,false,false};
        if(!geometry())return {result_,false,false};
        uint32_t first=0,second=0;
        if(!fat(0,first)||!fat(1,second))return {result_,false,false};
        if(first!=(0x0fffff00u|media_)||second!=0x0fffffffu)return {Result::INCONSISTENT,false,false};
        Entry marker,work,cleanup,field;
        if(!scan(root_,0,[&](const char *a,const char *n,const Entry &e){
            return (!inspect_pc_marker||capture(a,n,e,"C3-PC-TEST.txt",marker))&&capture(a,n,e,".smartusb-work",work)&&
                capture(a,n,e,".smartusb-cleanup",cleanup)&&capture(a,n,e,"FieldTest",field);
        }))return {result_,false,false};
        bool marked=false;
        if(marker.found&&!literal(marker,"SMARTUSB-C3-PC-TEST\n",marked))return {result_,false,false};
        bool pending=cleanup.found;
        if(work.found){
            if(!work.dir)return {Result::INCONSISTENT,false,false};
            if(!scan(work.first,root_,[&](const char *,const char *,const Entry &){pending=true;return true;}))
                return {result_,false,false};
        }
        if(field.found){
            if(!field.dir)return {Result::INCONSISTENT,false,false};
            Entry fieldwork;
            if(!scan(field.first,root_,[&](const char *a,const char *n,const Entry &e){return capture(a,n,e,"work",fieldwork);}))
                return {result_,false,false};
            if(fieldwork.found){
                if(!fieldwork.dir)return {Result::INCONSISTENT,false,false};
                // Completed isolated FieldTest jobs may remain as evidence.
                // Inspect their markers; never treat an unfinished job as safe.
                std::unique_ptr<Entry[]> jobs(new(std::nothrow) Entry[256]);
                if(!jobs)return {Result::RESOURCE_LIMIT,false,false};
                size_t count=0;
                if(!scan(fieldwork.first,field.first,[&](const char *a,const char *n,const Entry &e){
                    const char *name=*n?n:a;
                    if(!e.dir||!hex_job(name)){pending=true;return true;}
                    if(count>=256)return fail(Result::RESOURCE_LIMIT);
                    jobs[count++]=e;return true;
                }))return {result_,false,false};
                for(size_t i=0;i<count;++i){
                    Entry ready,done;bool r=false,d=false;
                    if(!scan(jobs[i].first,fieldwork.first,[&](const char *a,const char *n,const Entry &e){
                        return capture(a,n,e,"ready",ready)&&capture(a,n,e,"done",done);
                    })||!literal(ready,"READY\n",r)||!literal(done,"DONE\n",d))return {result_,false,false};
                    if(!r||!d)pending=true;
                }
            }
        }
        return {Result::VERIFIED,marked,pending};
    }
    Result run(){
        if(!source_.read||!source_.sectors||source_.sectors>0xffffffffull)return Result::UNSUPPORTED;
        if(!geometry())return result_;
        // A fixed bitmap covers one allocation window at a time. Rewalk
        // directory/file chains for each window, then compare its FAT entries.
        // Exact cross-link/orphan detection without capacity-sized RAM.
        used_.reset(new(std::nothrow) uint8_t[audit_bitmap_bytes]());
        names_.reset(new(std::nothrow) uint64_t[name_slots]());
        if(!used_||!names_)return Result::RESOURCE_LIMIT;
        uint32_t first=0,second=0;
        if(!fat(0,first)||!fat(1,second))return result_;
        if(first!=(0x0fffff00u|media_)||second!=0x0fffffffu)
            return Result::INCONSISTENT; // includes FAT dirty/hard-error flags
        for(window_first_=2;window_first_<=last_;window_first_=window_end_){
            window_end_=window_first_+audit_window_clusters;
            if(window_end_>last_+1)window_end_=last_+1;
            std::memset(used_.get(),0,audit_bitmap_bytes);
            std::memset(names_.get(),0,name_slots*sizeof(uint64_t));
            names_count_=0;lfn_count_=lfn_next_=0;dir_cached_=0xffffffffu;
            if(!walk())return result_;
            // Every allocated cluster in this window must be reachable once.
            // Compare both FAT copies; no heuristic or probabilistic proof.
            for(uint32_t c=window_first_;c<window_end_;++c){
                uint32_t value=0;if(!fat(c,value))return result_;
                if(value==0){if(marked(c))return Result::INCONSISTENT;}
                else if(!(valid_cluster(value)||eoc(value))||!marked(c))return Result::INCONSISTENT;
            }
        }
        return Result::VERIFIED;
    }
private:
    struct Entry { bool found=false,dir=false;uint32_t first=0,size=0; };
    struct Frame {
        uint32_t start=0,parent=0,cluster=0,slot=0;
        bool end=false,dot=false,dotdot=false,label=false;
        uint32_t chain_steps=1,cycle_anchor=0,cycle_power=1,cycle_steps=0;
    };
    Source source_;
    Result result_=Result::INCONSISTENT;
    uint32_t base_=0,reserved_=0,fat_sectors_=0,spc_=0,clusters_=0,last_=0,root_=0,media_=0;
    uint64_t data_=0;
    uint32_t reads_=0,read_limit_=max_reads;
    uint32_t window_first_=2,window_end_=2;
    alignas(4) uint8_t sector_[512]{},mirror_[512]{},dir_[512]{},fat_[512]{};
    uint32_t fat_cached_=0xffffffffu,dir_cached_=0xffffffffu;
    std::unique_ptr<uint8_t[]> used_;
    std::unique_ptr<uint64_t[]> names_;
    size_t names_count_=0;
    std::array<Frame,max_depth> frames_{};
    std::array<uint16_t,260> lfn_{};
    unsigned lfn_count_=0,lfn_next_=0;
    uint8_t lfn_sum_=0;
    bool fail(Result r=Result::INCONSISTENT){result_=r;return false;}
    bool read(uint64_t lba,uint8_t *out){
        if(lba>=source_.sectors||lba>0xffffffffull)return fail();
        if(reads_>=read_limit_)return fail(Result::RESOURCE_LIMIT);
        ++reads_;
        return source_.read(source_.context,uint32_t(lba),out)||fail(Result::IO_ERROR);
    }
    static bool bpb_candidate(const uint8_t *p){
        return signature(p)&&(p[0]==0xe9||(p[0]==0xeb&&p[2]==0x90))&&
            le16(p+11)==512&&le16(p+17)==0&&le16(p+22)==0&&le32(p+36)!=0;
    }
    bool geometry(){
        if(!read(0,sector_))return false;
        uint64_t extent=source_.sectors;
        if(!bpb_candidate(sector_)){
            if(!signature(sector_))return fail(Result::UNSUPPORTED);
            unsigned found=0;
            for(unsigned i=0;i<4;++i){
                const auto *p=sector_+446+16*i;
                if(!p[4]){
                    for(unsigned j=0;j<16;++j)if(p[j])return fail(Result::UNSUPPORTED);
                    continue;
                }
                if(++found!=1||(p[0]!=0&&p[0]!=0x80)||(p[4]!=0x0b&&p[4]!=0x0c))
                    return fail(Result::UNSUPPORTED);
                base_=le32(p+8);extent=le32(p+12);
                if(!base_||!extent||uint64_t(base_)+extent>source_.sectors)return fail();
            }
            if(found!=1)return fail(Result::UNSUPPORTED);
            if(!read(base_,sector_))return false;
            if(!bpb_candidate(sector_))return fail(Result::UNSUPPORTED);
        }
        spc_=sector_[13];reserved_=le16(sector_+14);fat_sectors_=le32(sector_+36);
        const uint32_t total=le32(sector_+32);
        root_=le32(sector_+44);media_=sector_[21];
        const uint32_t fsinfo=le16(sector_+48),backup=le16(sector_+50);
        if(!spc_||spc_>128||(spc_&(spc_-1))||reserved_<2||sector_[16]!=2||
           le16(sector_+19)!=0||le16(sector_+40)!=0||le16(sector_+42)!=0||
           le32(sector_+28)!=base_||media_<0xf0||
           !fsinfo||fsinfo>=reserved_||!backup||backup>=reserved_||backup==fsinfo)
            return fail(Result::UNSUPPORTED);
        const uint64_t overhead=uint64_t(reserved_)+2ull*fat_sectors_;
        if(total>extent||total<=overhead)return fail();
        clusters_=uint32_t((total-overhead)/spc_);
        if(clusters_<65525)return fail(Result::UNSUPPORTED);
        if(clusters_>max_fat32_clusters)return fail(Result::UNSUPPORTED);
        last_=clusters_+1;data_=uint64_t(base_)+overhead;
        if(!valid_cluster(root_)||uint64_t(fat_sectors_)*512<4ull*(clusters_+2))return fail();
        // Backup BPB must agree. FSInfo hints are not trusted as allocation
        // evidence, but its canonical signatures must be readable.
        if(!read(uint64_t(base_)+backup,mirror_))return false;
        if(!bpb_candidate(mirror_)||std::memcmp(sector_+11,mirror_+11,79))return fail();
        if(!read(uint64_t(base_)+fsinfo,mirror_))return false;
        if(le32(mirror_)!=0x41615252u||le32(mirror_+484)!=0x61417272u||
           le32(mirror_+508)!=0xaa550000u)return fail();
        return true;
    }
    bool valid_cluster(uint32_t c)const{return c>=2&&c<=last_;}
    bool fat(uint32_t c,uint32_t &value){
        if(c>last_)return fail();
        const uint32_t i=c/128;
        if(i>=fat_sectors_)return fail();
        if(i!=fat_cached_){
            if(!read(uint64_t(base_)+reserved_+i,fat_)||
               !read(uint64_t(base_)+reserved_+fat_sectors_+i,mirror_))return false;
            if(std::memcmp(fat_,mirror_,512))return fail();
            fat_cached_=i;
        }
        value=le32(fat_+4*(c%128))&0x0fffffffu;return true;
    }
    bool marked(uint32_t c)const{
        const auto i=c-window_first_;
        return (used_[i/8]&(1u<<(i%8)))!=0;
    }
    bool mark(uint32_t c){
        if(!valid_cluster(c))return fail();
        if(c<window_first_||c>=window_end_)return true;
        if(marked(c))return fail();
        const auto i=c-window_first_;
        used_[i/8]|=uint8_t(1u<<(i%8));return true;
    }
    bool file(uint32_t c,uint32_t bytes){
        if(!bytes)return c==0||fail();
        const uint64_t cluster_bytes=uint64_t(spc_)*512;
        const uint64_t count=(uint64_t(bytes)+cluster_bytes-1)/cluster_bytes;
        if(count>clusters_)return fail();
        for(uint64_t i=0;i<count;++i){
            uint32_t next=0;if(!mark(c)||!fat(c,next))return false;
            if(i+1==count)return eoc(next)||fail();
            if(!valid_cluster(next))return fail();
            c=next;
        }
        return fail();
    }
    static char upper(char c){return c>='a'&&c<='z'?char(c-'a'+'A'):c;}
    static bool equal_fold(const char *a,const char *b){
        while(*a&&*b&&upper(*a)==upper(*b)){++a;++b;}
        return !*a&&!*b;
    }
    bool remember(uint32_t parent,const char *name){
        if(names_count_>=max_names)return fail(Result::RESOURCE_LIMIT);
        uint64_t h=14695981039346656037ull;
        for(unsigned i=0;i<4;++i){h^=uint8_t(parent>>(8*i));h*=1099511628211ull;}
        for(;*name;++name){h^=uint8_t(upper(*name));h*=1099511628211ull;}
        if(!h)h=1;
        size_t slot=size_t(h)&(name_slots-1);
        for(size_t n=0;n<name_slots;++n,slot=(slot+1)&(name_slots-1)){
            if(names_[slot]==h)return fail(); // collision is conservative
            if(!names_[slot]){names_[slot]=h;++names_count_;return true;}
        }
        return fail(Result::RESOURCE_LIMIT);
    }
    static bool short_char(uint8_t c){
        return c>=33&&c<=126&&!std::strchr("\"*+,./:;<=>?[\\]|",int(c));
    }
    bool short_name(const uint8_t *e,char (&out)[13]){
        size_t n=0;
        for(unsigned part=0;part<2;++part){
            bool padded=false;const unsigned start=part?8:0,end=part?11:8;
            size_t before=n;
            for(unsigned i=start;i<end;++i){
                if(e[i]==' '){padded=true;continue;}
                if(padded||!short_char(e[i]))return fail(Result::UNSUPPORTED);
                if(part&&n==before)out[n++]='.';
                out[n++]=char(e[i]);
            }
            if(!part&&!n)return fail();
        }
        out[n]=0;return true;
    }
    static bool dot_name(const uint8_t *e,bool two){
        if(e[0]!='.'||e[1]!=(two?'.':' '))return false;
        for(unsigned i=2;i<11;++i)if(e[i]!=' ')return false;
        return true;
    }
    bool long_entry(const uint8_t *e){
        const unsigned ordinal=e[0]&31u;const bool first=(e[0]&0x40)!=0;
        if((e[0]&0xa0)||!ordinal||ordinal>20||e[12]||le16(e+26))return fail();
        if(first){
            if(lfn_count_)return fail();
            lfn_count_=lfn_next_=ordinal;lfn_sum_=e[13];lfn_.fill(0xffff);
        }
        if(!lfn_count_||ordinal!=lfn_next_||e[13]!=lfn_sum_)return fail();
        constexpr unsigned offsets[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
        for(unsigned j=0;j<13;++j)lfn_[(ordinal-1)*13+j]=le16(e+offsets[j]);
        --lfn_next_;return true;
    }
    bool consume_long(const uint8_t *e,char (&out)[256]){
        out[0]=0;if(!lfn_count_)return true;
        uint8_t sum=0;for(unsigned i=0;i<11;++i)sum=uint8_t((sum>>1)|((sum&1u)<<7))+e[i];
        if(lfn_next_||sum!=lfn_sum_)return fail();
        size_t n=0;bool end=false;
        for(unsigned i=0;i<lfn_count_*13;++i){
            const auto c=lfn_[i];
            if(end){if(c!=0xffff)return fail();continue;}
            if(!c){end=true;continue;}
            if(c<32||c>126||std::strchr("\"*/:<>?\\|",int(c)))return fail(Result::UNSUPPORTED);
            if(n>=255)return fail(Result::UNSUPPORTED);
            out[n++]=char(c);
        }
        lfn_count_=lfn_next_=0;
        if(!n||out[n-1]==' '||out[n-1]=='.')return fail();
        out[n]=0;return true;
    }
    static bool hex_job(const char *n){
        if(std::strlen(n)!=8)return false;
        for(;*n;++n)if(!((*n>='0'&&*n<='9')||(upper(*n)>='A'&&upper(*n)<='F')))return false;
        return true;
    }
    bool capture(const char *alias,const char *name,const Entry &e,const char *target,Entry &out){
        if(!equal_fold(alias,target)&&(!*name||!equal_fold(name,target)))return true;
        if(out.found)return fail();
        out=e;return true;
    }
    bool literal(const Entry &e,const char *expected,bool &match){
        match=false;const size_t n=std::strlen(expected);
        if(!e.found||e.dir||e.size!=n)return true;
        if(!valid_cluster(e.first)||n>512)return fail();
        uint32_t next=0;if(!fat(e.first,next))return false;
        if(!eoc(next))return fail();
        if(!read(data_+uint64_t(e.first-2)*spc_,sector_))return false;
        match=std::memcmp(sector_,expected,n)==0;return true;
    }
    template<class Visitor> bool scan(uint32_t start,uint32_t parent,Visitor visit){
        if(!valid_cluster(start))return fail();
        std::array<uint32_t,128> visited{};
        size_t count=0,entries=0;
        bool end=false,dot=false,dotdot=false,label=false;
        lfn_count_=lfn_next_=0;
        uint32_t cluster=start;
        for(;;){
            if(!valid_cluster(cluster))return fail();
            for(size_t i=0;i<count;++i)if(visited[i]==cluster)return fail();
            if(count>=visited.size())return fail(Result::RESOURCE_LIMIT);
            visited[count++]=cluster;
            if(!end)for(uint32_t sector=0;sector<spc_&&!end;++sector){
                if(!read(data_+uint64_t(cluster-2)*spc_+sector,dir_))return false;
                for(unsigned slot=0;slot<16;++slot){
                    const auto *e=dir_+slot*32;
                    if(++entries>max_names)return fail(Result::RESOURCE_LIMIT);
                    if(e[0]==0){if(lfn_count_)return fail();end=true;break;}
                    if(e[0]==0xe5){if(lfn_count_)return fail();continue;}
                    const uint8_t attr=e[11];
                    if(attr==0x0f){if(!long_entry(e))return false;continue;}
                    if(attr&0xc0)return fail();
                    const uint32_t first=(uint32_t(le16(e+20))<<16)|le16(e+26),size=le32(e+28);
                    if(attr&8){
                        if(attr!=8||parent||label||first||size||lfn_count_)return fail();
                        label=true;continue;
                    }
                    const bool d=dot_name(e,false),dd=dot_name(e,true);
                    if(d||dd){
                        if(!parent||lfn_count_||attr!=0x10||size)return fail();
                        if(d){if(dot||dotdot||first!=start)return fail();dot=true;}
                        else{
                            if(!dot||dotdot||(first!=parent&&!(parent==root_&&first==0)))return fail();
                            dotdot=true;
                        }
                        continue;
                    }
                    if(parent&&(!dot||!dotdot))return fail();
                    char alias[13]{},name[256]{};
                    if(!short_name(e,alias)||!consume_long(e,name))return false;
                    const bool is_dir=(attr&0x10)!=0;
                    if(is_dir?size||!valid_cluster(first):size?!valid_cluster(first):first!=0)return fail();
                    if(!visit(alias,name,Entry{true,is_dir,first,size}))return false;
                }
            }
            uint32_t next=0;if(!fat(cluster,next))return false;
            if(eoc(next))return (!lfn_count_&&(!parent||(dot&&dotdot)))||fail();
            cluster=next;
        }
    }
    bool walk(){
        size_t depth=1;frames_[0]={root_,0,root_,0,false,false,false,false};
        if(!mark(root_))return false;
        while(depth){
            auto &f=frames_[depth-1];
            if(f.end||f.slot>=spc_*16){
                uint32_t next=0;if(!fat(f.cluster,next))return false;
                if(eoc(next)){
                    if(lfn_count_||(depth>1&&(!f.dot||!f.dotdot)))return fail();
                    --depth;continue;
                }
                // Brent cycle detection also covers chains outside the
                // current bitmap window, including cached FAT-only cycles.
                if(!f.cycle_anchor)f.cycle_anchor=f.cluster;
                if(next==f.cycle_anchor||f.chain_steps>=clusters_||!mark(next))return fail();
                if(++f.cycle_steps==f.cycle_power){
                    f.cycle_anchor=next;f.cycle_steps=0;
                    if(f.cycle_power<=max_fat32_clusters/2)f.cycle_power*=2;
                }
                ++f.chain_steps;
                f.cluster=next;f.slot=0;continue;
            }
            const uint64_t lba=data_+uint64_t(f.cluster-2)*spc_+f.slot/16;
            if(lba!=dir_cached_){
                if(!read(lba,dir_))return false;
                dir_cached_=uint32_t(lba);
            }
            const auto *e=dir_+(f.slot%16)*32;++f.slot;
            if(e[0]==0){if(lfn_count_)return fail();f.end=true;continue;}
            if(e[0]==0xe5){if(lfn_count_)return fail();continue;}
            const uint8_t attr=e[11];
            if(attr==0x0f){if(!long_entry(e))return false;continue;}
            if(attr&0xc0)return fail();
            const uint32_t first=(uint32_t(le16(e+20))<<16)|le16(e+26),size=le32(e+28);
            if(attr&8){
                if(attr!=8||depth!=1||f.label||first||size||lfn_count_)return fail();
                f.label=true;continue;
            }
            const bool dot=dot_name(e,false),dotdot=dot_name(e,true);
            if(dot||dotdot){
                if(depth==1||lfn_count_||attr!=0x10||size)return fail();
                if(dot){if(f.dot||f.dotdot||first!=f.start)return fail();f.dot=true;}
                else{
                    if(!f.dot||f.dotdot||(first!=f.parent&&!(f.parent==root_&&first==0)))return fail();
                    f.dotdot=true;
                }
                continue;
            }
            if(depth>1&&(!f.dot||!f.dotdot))return fail();
            char alias[13]{},longname[256]{};
            if(!short_name(e,alias)||!consume_long(e,longname)||!remember(f.start,alias))return false;
            if(longname[0]&&!equal_fold(alias,longname)&&!remember(f.start,longname))return false;
            if(attr&0x10){
                if(size||!mark(first))return fail();
                if(depth>=max_depth)return fail(Result::RESOURCE_LIMIT);
                frames_[depth++]={first,f.start,first,0,false,false,false,false};
            }else if(!file(first,size))return false;
        }
        return true;
    }
};
inline Result verify(Source s){Auditor auditor(s);return auditor.run();}
inline ProbeResult inspect_clean(Source s,bool inspect_pc_marker=true){Auditor auditor(s);return auditor.probe(inspect_pc_marker);}
}
