#include "c3_fat32_audit.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace smartusb::c3::fat32;
static void w16(uint8_t *p,uint16_t v){p[0]=uint8_t(v);p[1]=uint8_t(v>>8);}
static void w32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
struct Image {
    static constexpr uint32_t reserved=32,fatsz=512,clusters=65525,total=reserved+2*fatsz+clusters;
    uint32_t base;
    std::vector<uint8_t> bytes;
    uint32_t broken=UINT32_MAX;
    explicit Image(uint32_t offset=0):base(offset),bytes(size_t(offset+total)*512){
        auto *b=at(base);b[0]=0xeb;b[2]=0x90;w16(b+11,512);b[13]=1;w16(b+14,reserved);b[16]=2;b[21]=0xf8;
        w32(b+28,base);w32(b+32,total);w32(b+36,fatsz);w32(b+44,2);w16(b+48,1);w16(b+50,6);
        b[510]=0x55;b[511]=0xaa;std::memcpy(at(base+6),b,512);
        auto *info=at(base+1);w32(info,0x41615252);w32(info+484,0x61417272);w32(info+508,0xaa550000);
        if(base){auto *m=at(0);m[510]=0x55;m[511]=0xaa;m[450]=0x0c;w32(m+454,base);w32(m+458,total);}
        fat(0,0x0ffffff8);fat(1,0x0fffffff);fat(2,0x0fffffff);fat(3,0x0fffffff);fat(4,0x0fffffff);fat(5,0x0fffffff);
        entry(cluster(2),"ONE     CSV",0x20,3,17);
        entry(cluster(2)+32,"LOGGER     ",0x10,4,0);
        entry(cluster(4),".          ",0x10,4,0);
        entry(cluster(4)+32,"..         ",0x10,0,0);
        entry(cluster(4)+64,"TWO     CSV",0x20,5,512);
    }
    uint8_t *at(uint32_t n){return bytes.data()+size_t(n)*512;}
    uint8_t *cluster(uint32_t c){return at(base+reserved+2*fatsz+c-2);}
    void fat(uint32_t c,uint32_t value){for(unsigned i=0;i<2;++i)w32(at(base+reserved+i*fatsz+c/128)+4*(c%128),value);}
    static void entry(uint8_t *e,const char *name,uint8_t attr,uint32_t first,uint32_t size){
        std::memset(e,0,32);std::memcpy(e,name,11);e[11]=attr;w16(e+20,uint16_t(first>>16));w16(e+26,uint16_t(first));w32(e+28,size);
    }
    static bool reader(void *ctx,uint32_t n,uint8_t *out){
        auto &im=*static_cast<Image *>(ctx);
        if(n==im.broken||uint64_t(n)*512+512>im.bytes.size())return false;
        std::memcpy(out,im.at(n),512);return true;
    }
    Result check(){return verify({bytes.size()/512,reader,this});}
    ProbeResult probe(bool marker=true){return inspect_clean({bytes.size()/512,reader,this},marker);}
    static void lfn(uint8_t *e,const char *name,const uint8_t *alias){
        const size_t n=std::strlen(name);const unsigned parts=unsigned((n+12)/13);
        uint8_t checksum=0;for(unsigned i=0;i<11;++i)checksum=uint8_t((checksum>>1)|((checksum&1u)<<7))+alias[i];
        constexpr unsigned offsets[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
        for(unsigned k=0;k<parts;++k){
            const unsigned ordinal=parts-k;auto *p=e+32*k;std::memset(p,0,32);
            p[0]=uint8_t(ordinal|(k?0:0x40));p[11]=0x0f;p[13]=checksum;
            for(unsigned i=0;i<13;++i){const size_t at=(ordinal-1)*13+i;w16(p+offsets[i],at<n?uint16_t(name[at]):at==n?0:0xffff);}
        }
    }
};
// Sparse logical volume: exercise real FAT32 geometry without allocating
// a multi-GB image. FAT copies and directory entries are synthesized.
struct Sparse {
    uint32_t base=2048,spc=64,clusters,fatsz,total;
    uint32_t orphan=0,crosslink=0;
    bool mirror_bad=false,cycle=false;
    explicit Sparse(uint32_t c):clusters(c),fatsz((c+2+127)/128),total(32+2*fatsz+c*spc){}
    static bool reader(void *ctx,uint32_t n,uint8_t *o){
        auto &s=*static_cast<Sparse*>(ctx);std::memset(o,0,512);
        if(n==0){o[510]=0x55;o[511]=0xaa;o[450]=0x0c;w32(o+454,s.base);w32(o+458,s.total);return true;}
        if(n<s.base||n>=uint64_t(s.base)+s.total)return false;
        const auto i=n-s.base;
        if(i==0||i==6){o[0]=0xeb;o[2]=0x90;w16(o+11,512);o[13]=uint8_t(s.spc);w16(o+14,32);o[16]=2;o[21]=0xf8;
            w32(o+28,s.base);w32(o+32,s.total);w32(o+36,s.fatsz);w32(o+44,2);w16(o+48,1);w16(o+50,6);o[510]=0x55;o[511]=0xaa;return true;}
        if(i==1){w32(o,0x41615252);w32(o+484,0x61417272);w32(o+508,0xaa550000);return true;}
        if(i>=32&&i<32+2*s.fatsz){
            const auto start=((i-32)%s.fatsz)*128;
            const auto put=[&](uint32_t c,uint32_t v){if(c>=start&&c<start+128)w32(o+4*(c-start),v);};
            put(0,0x0ffffff8);put(1,0x0fffffff);put(2,s.cycle?s.clusters:0x0fffffff);
            if(s.cycle)put(s.clusters,s.clusters);
            put(s.clusters+1,0x0fffffff);
            if(s.orphan)put(s.orphan,0x0fffffff);
            if(s.mirror_bad&&i>=32+s.fatsz)put(s.clusters+1,0);
            return true;
        }
        if(i==32+2*s.fatsz){
            Image::entry(o,"LAST    CSV",0x20,s.clusters+1,17);
            if(s.crosslink)Image::entry(o+32,"CROSS   CSV",0x20,s.clusters+1,17);
        }
        return true;
    }
    Source source(){return {uint64_t(base)+total,reader,this};}
};
int main(){
    for(uint32_t gib:{32u,64u,128u,256u}){
        Sparse large(gib*32768u-32768u);
        assert(inspect_clean(large.source()).result==Result::VERIFIED);
        assert(verify(large.source())==Result::VERIFIED);
    }
    Sparse distant(audit_window_clusters*2+17);
    assert(verify(distant.source())==Result::VERIFIED);
    distant.orphan=audit_window_clusters+7;assert(verify(distant.source())==Result::INCONSISTENT);distant.orphan=0;
    distant.crosslink=1;assert(verify(distant.source())==Result::INCONSISTENT);distant.crosslink=0;
    distant.mirror_bad=true;assert(verify(distant.source())==Result::INCONSISTENT);distant.mirror_bad=false;
    distant.cycle=true;assert(verify(distant.source())==Result::INCONSISTENT);
    Image im;
    assert(im.check()==Result::VERIFIED);
    im.broken=Image::reserved+Image::fatsz;assert(im.check()==Result::IO_ERROR);im.broken=UINT32_MAX;
    w32(im.at(Image::reserved+Image::fatsz)+12,0);assert(im.check()==Result::INCONSISTENT);im.fat(3,0x0fffffff);
    im.fat(6,0x0fffffff);assert(im.check()==Result::INCONSISTENT);im.fat(6,0);
    Image::entry(im.cluster(2),"ONE     CSV",0x20,5,17);assert(im.check()==Result::INCONSISTENT);
    Image::entry(im.cluster(2),"ONE     CSV",0x20,3,17);
    im.fat(3,3);assert(im.check()==Result::INCONSISTENT);im.fat(3,0x0fffffff);
    w32(im.cluster(2)+28,513);assert(im.check()==Result::INCONSISTENT);w32(im.cluster(2)+28,17);
    w16(im.cluster(4)+32+26,5);assert(im.check()==Result::INCONSISTENT);w16(im.cluster(4)+32+26,0);
    Image::entry(im.cluster(2)+64,"ONE     CSV",0x20,0,0);assert(im.check()==Result::INCONSISTENT);
    std::memset(im.cluster(2)+64,0,32);
    im.fat(1,0x07ffffff);assert(im.check()==Result::INCONSISTENT);im.fat(1,0x0fffffff);
    im.at(6)[13]=2;assert(im.check()==Result::INCONSISTENT);im.at(6)[13]=1;
    // One valid ASCII LFN entry followed by its 8.3 alias.
    auto *longentry=im.cluster(2)+64,*alias=im.cluster(2)+96;
    Image::entry(alias,"LONGNA~1TXT",0x20,0,0);
    std::memset(longentry,0,32);longentry[0]=0x41;longentry[11]=0x0f;
    uint8_t checksum=0;for(unsigned i=0;i<11;++i)checksum=uint8_t((checksum>>1)|((checksum&1u)<<7))+alias[i];
    longentry[13]=checksum;
    constexpr unsigned offsets[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
    const char name[]="Long name.txt";
    static_assert(sizeof(name)-1==13);
    for(unsigned i=0;i<13;++i)w16(longentry+offsets[i],uint16_t(name[i]));
    assert(im.check()==Result::VERIFIED);
    longentry[13]^=1;assert(im.check()==Result::INCONSISTENT);longentry[13]^=1;
    w16(longentry+1,0x00e9);assert(im.check()==Result::UNSUPPORTED);
    Image partitioned(2048);assert(partitioned.check()==Result::VERIFIED);
    partitioned.at(0)[466]=0x0c;assert(partitioned.check()==Result::UNSUPPORTED);
    Image blank;
    std::memset(blank.cluster(2),0,512);
    for(uint32_t c=3;c<=5;++c)blank.fat(c,0);
    const auto blank_probe=blank.probe(false);
    assert(blank_probe.result==Result::VERIFIED&&!blank_probe.pc_marker&&!blank_probe.work_pending);
    assert(blank.check()==Result::VERIFIED);
    Image clean;
    auto p=clean.probe();assert(p.result==Result::VERIFIED&&!p.pc_marker&&!p.work_pending);
    clean.fat(1,0x07ffffff);assert(clean.probe().result==Result::INCONSISTENT);clean.fat(1,0x0fffffff);
    auto *root=clean.cluster(2);
    Image::entry(root+128,"C3-PC-~1TXT",0x20,6,20);
    Image::lfn(root+64,"C3-PC-TEST.txt",root+128);
    clean.fat(6,0x0fffffff);
    std::memcpy(clean.cluster(6),"SMARTUSB-C3-PC-TEST\n",20);
    p=clean.probe();assert(p.result==Result::VERIFIED&&p.pc_marker&&!p.work_pending);
    // A normal probe neither qualifies the card nor needs to read this file's
    // contents; the restricted trial probe still requires its readback.
    clean.broken=clean.base+Image::reserved+2*Image::fatsz+6-2;
    auto normal=clean.probe(false);
    assert(normal.result==Result::VERIFIED&&!normal.pc_marker&&!normal.work_pending);
    assert(clean.probe(true).result==Result::IO_ERROR);
    clean.broken=UINT32_MAX;
    clean.cluster(6)[0]='X';p=clean.probe();assert(p.result==Result::VERIFIED&&!p.pc_marker);
    clean.cluster(6)[0]='S';
    Image::entry(root+224,"SMARTU~1   ",0x10,7,0);
    Image::lfn(root+160,".smartusb-work",root+224);
    clean.fat(7,0x0fffffff);
    Image::entry(clean.cluster(7),".          ",0x10,7,0);
    Image::entry(clean.cluster(7)+32,"..         ",0x10,0,0);
    p=clean.probe();assert(p.result==Result::VERIFIED&&p.pc_marker&&!p.work_pending);
    Image::entry(clean.cluster(7)+64,"ABCDEF01   ",0x10,8,0);
    clean.fat(8,0x0fffffff);
    p=clean.probe();assert(p.result==Result::VERIFIED&&p.work_pending);
    clean.fat(7,7);assert(clean.probe().result==Result::INCONSISTENT);
    std::puts("PASS read-only bounded FAT32 audit and clean-path inspection: mirrored allocation, tree, names, marker and pending work");
}
