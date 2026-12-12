#pragma once
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

// Streaming byte-preserving TL2310 Commento patch contract. No analysis,
// filesystem ownership, publishing or source removal in this module.
namespace smartusb::c3 {
struct RawEdit {
    size_t record_index=0; // 1-based data row, including non-reading records
    std::string expected,new_comment;
};
inline constexpr size_t raw_field_limit=4096,raw_edit_limit=64,raw_comment_limit=256;
inline constexpr size_t raw_file_limit=1024*1024;
inline bool valid_utf8(const std::string &s){
    for(size_t i=0;i<s.size();){
        const auto first=static_cast<uint8_t>(s[i++]);
        if(first==0)return false;
        if(first<0x80)continue;
        unsigned n=0;uint32_t v=0,minimum=0;
        if(first>=0xc2&&first<=0xdf){n=1;v=first&31;minimum=0x80;}
        else if(first>=0xe0&&first<=0xef){n=2;v=first&15;minimum=0x800;}
        else if(first>=0xf0&&first<=0xf4){n=3;v=first&7;minimum=0x10000;}
        else return false;
        if(n>s.size()-i)return false;
        for(unsigned j=0;j<n;++j){
            const auto next=static_cast<uint8_t>(s[i++]);
            if((next&0xc0)!=0x80)return false;
            v=(v<<6)|(next&63);
        }
        if(v<minimum||v>0x10ffff||(v>=0xd800&&v<=0xdfff)||v==0xfffd)return false;
    }
    return true;
}
inline bool valid_edits(const std::vector<RawEdit> &edits){
    if(edits.size()>raw_edit_limit)return false;
    size_t prior=0;
    for(const auto &e:edits){
        if(!e.record_index||e.record_index<=prior||
           e.expected.size()>raw_field_limit||e.new_comment.size()>raw_comment_limit||
           !valid_utf8(e.expected)||!valid_utf8(e.new_comment))return false;
        prior=e.record_index;
    }
    return true;
}
struct RawField {
    std::string raw,value,delimiter;
    bool quoted=false;
};
enum class RawRead { FIELD, END, ERROR };
class RawReader {
public:
    explicit RawReader(FILE *source):source_(source){}
    bool begin(std::string &bom){
        if(!source_)return false;
        int c=get();
        if(c==0xef){
            if(get()!=0xbb||get()!=0xbf)return false;
            bom="\xef\xbb\xbf";
        }else pending_=c;
        return !bad_;
    }
    RawRead field(RawField &out){
        out={};
        int c=take();
        if(c==EOF){
            if(bad_||ferror(source_))return RawRead::ERROR;
            if(!after_comma_)return RawRead::END;
        }
        after_comma_=false;
        auto raw=[&](int ch){
            if(ch==EOF||out.raw.size()>=raw_field_limit)return false;
            out.raw.push_back(static_cast<char>(ch));return true;
        };
        if(c=='"'){
            out.quoted=true;if(!raw(c))return RawRead::ERROR;
            for(;;){
                c=take();if(!raw(c))return RawRead::ERROR;
                if(c=='"'){
                    c=take();
                    if(c=='"'){if(!raw(c))return RawRead::ERROR;out.value+='"';continue;}
                    break;
                }
                out.value+=static_cast<char>(c);
            }
            if(c!=EOF&&c!=','&&c!='\r'&&c!='\n')return RawRead::ERROR;
        }else{
            while(c!=EOF&&c!=','&&c!='\r'&&c!='\n'){
                if(c=='"'||!raw(c))return RawRead::ERROR;
                out.value+=static_cast<char>(c);c=take();
            }
        }
        if(!valid_utf8(out.value)||bad_||ferror(source_))return RawRead::ERROR;
        if(c==','){out.delimiter=",";after_comma_=true;}
        else if(c=='\r'){
            out.delimiter="\r";c=take();
            if(c=='\n')out.delimiter+='\n';else pending_=c;
        }else if(c=='\n')out.delimiter="\n";
        if(bad_||ferror(source_))return RawRead::ERROR;
        return RawRead::FIELD;
    }
private:
    // -2 means no pending byte, EOF is a valid lookahead.
    int get(){
        int c=fgetc(source_);
        if(c!=EOF&&++bytes_>raw_file_limit){bad_=true;return EOF;}
        return c;
    }
    int take(){if(pending_!=-2){const int c=pending_;pending_=-2;return c;}return get();}
    FILE *source_;int pending_=-2;size_t bytes_=0;
    bool after_comma_=false,bad_=false;
};
inline constexpr const char *tl2310_header[]={
    "Data:","Log:","Risultato","Unità","Evaluation:","Media","Ratio","Bubble Reject",
    "Modalità lettura","Errore","ID operatore:","ID campione:","Numero campione",
    "Data prelievo:","Operatori prelievo:","Adattatore","Secondary Standard 1:",
    "Secondary Standard 2:","Secondary Standard 3:","Secondary Standard 4:",
    "Secondary Standard 5:","Unità","Commento:","Curvacal","Tempocal","Statocal",
    "Standard 1:","Standard 2:","Standard 3:","Standard 4:","Standard 5:","Standard 6:",
    "Unità",""
};
static_assert(sizeof(tl2310_header)/sizeof(*tl2310_header)==34);
inline std::string encode_comment(const std::string &s,bool quoted){
    if(!quoted&&s.find_first_of(",\"\r\n")==std::string::npos)return s;
    std::string out="\"";
    for(char c:s){out+=c;if(c=='"')out+='"';}
    return out+'"';
}
template<typename Sink>
bool patch_tl2310(FILE *source,const std::vector<RawEdit> &edits,Sink sink){
    if(!valid_edits(edits))return false;
    RawReader reader(source);std::string bom;
    if(!reader.begin(bom)||!sink(bom))return false;
    size_t row=0,col=0,next=0;bool reading=false;
    RawField f;
    for(;;){
        auto result=reader.field(f);
        if(result==RawRead::END)break;
        if(result==RawRead::ERROR)return false;
        const size_t width=row==0?1:row<4?2:34;
        if(col>=width)return false;
        if(row==0&&f.value!="TL2310")return false;
        if(row>=1&&row<=3&&col==0){
            constexpr const char *labels[]={"Numero di serie","Location:","Versione strumento:"};
            if(f.value!=labels[row-1])return false;
        }
        if(row==4&&f.value!=tl2310_header[col])return false;
        if(row>=5&&col==1)reading=f.value=="Reading Log";
        if(row>=5&&col==22&&next<edits.size()&&edits[next].record_index==row-4){
            const auto &e=edits[next++];
            if(!reading||e.expected!=f.value)return false;
            if(e.new_comment!=e.expected)f.raw=encode_comment(e.new_comment,f.quoted);
        }
        if(!sink(f.raw)||!sink(f.delimiter))return false;
        if(f.delimiter==","){
            if(++col>=width)return false;
        }else{
            if(col+1!=width)return false;
            ++row;col=0;reading=false;
            if(f.delimiter.empty())break;
        }
    }
    return row>=5&&col==0&&next==edits.size();
}
inline bool write_patched(FILE *source,FILE *out,const std::vector<RawEdit> &edits){
    if(!source||!out)return false;
    size_t total=0;
    return patch_tl2310(source,edits,[&](const std::string &part){
        if(part.size()>raw_file_limit-total)return false;
        total+=part.size();return fwrite(part.data(),1,part.size(),out)==part.size();
    });
}
inline bool verify_patched(FILE *source,FILE *candidate,const std::vector<RawEdit> &edits){
    if(!source||!candidate)return false;
    size_t total=0;
    const bool match=patch_tl2310(source,edits,[&](const std::string &part){
        if(part.size()>raw_file_limit-total)return false;
        total+=part.size();
        for(unsigned char c:part)if(fgetc(candidate)!=c)return false;
        return !ferror(candidate);
    });
    return match&&fgetc(candidate)==EOF&&!ferror(candidate);
}
}
