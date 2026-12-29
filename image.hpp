// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <elf.h>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sf {
namespace fs = std::filesystem;
using namespace std;
using U = uint64_t;
using Range = pair<U,U>;

inline void check(bool ok, string why) {
    if (!ok) throw runtime_error(why);
}
inline U number(string s) {
    U x=0, k=1;
    if (s.ends_with("KiB")) { k=1024; s.resize(s.size()-3); }
    else if (s.ends_with("MiB")) { k=1048576; s.resize(s.size()-3); }
    bool hex=s.starts_with("0x");
    auto [p,err]=from_chars(s.data()+(hex?2:0),s.data()+s.size(),x,hex?16:10);
    check(err==errc{} && p==s.data()+s.size() && x<=INT64_MAX/k,"Bad quantity: "+s);
    return x*k;
}
inline U add(U a,U b) {
    check(a<=INT64_MAX && b<=INT64_MAX-a,"Address overflow");
    return a+b;
}
inline string readFile(const fs::path& f, U limit=256ull<<20) {
    check(fs::is_regular_file(f) && fs::file_size(f)<=limit,"Missing or oversized file "+f.string());
    ifstream in(f,ios::binary);
    string data(fs::file_size(f),0);
    check(bool(in.read(data.data(),data.size())),"Read failed: "+f.string());
    return data;
}
inline string json(const string& v) {
    ostringstream o; o<<'"';
    for (unsigned char c:v) {
        if (c=='"' || c=='\\') o<<'\\'<<c;
        else if (c<32 || c>=127) o<<"\\u00"<<hex<<setw(2)<<setfill('0')<<int(c);
        else o<<c;
    }
    return o.str()+'"';
}
struct Area {
    vector<Range> intervals;
    void insert(U a,U n) { if(n) intervals.emplace_back(a,add(a,n)); }
    U used() const {
        auto v=intervals; sort(v.begin(),v.end());
        U last=0,total=0;
        for(auto [a,b]:v) {
            if (b>last) total+=b-max(a,last);
            last=max(last,b);
        }
        return total;
    }
    U first() const { return intervals.empty()?0:min_element(intervals.begin(),intervals.end())->first; }
    U span(U origin) const {
        U end=origin;
        for(auto [a,b]:intervals) {
            check(a>=origin,"Segment below configured origin");
            end=max(end,b);
        }
        return end-origin;
    }
};
struct Image {
    int machine=0,bits=0;
    Area flash,ram;
    map<string,U> symbols;
    vector<string> notes;
    template<class T> static T at(const string& b,U off) {
        check(off<=b.size() && sizeof(T)<=b.size()-off,"Truncated ELF");
        T v; memcpy(&v,b.data()+off,sizeof v); return v;
    }
    template<class E,class P,class S,class Y> void parse(const string& b) {
        auto h=at<E>(b,0);
        machine=h.e_machine;
        check(h.e_type==ET_EXEC && h.e_version==EV_CURRENT && h.e_ehsize==sizeof(E),
              "Expected a linked bare-metal ELF executable");
        check(h.e_phentsize==sizeof(P) && h.e_phnum<4096,"Invalid program headers");
        for (size_t i=0;i<h.e_phnum;++i) {
            P p=at<P>(b,add(h.e_phoff,i*sizeof(P)));
            check(p.p_type!=PT_INTERP && p.p_type!=PT_DYNAMIC,"Dynamic executable unsupported");
            if (p.p_type!=PT_LOAD) continue;
            check(p.p_filesz<=p.p_memsz && add(p.p_offset,p.p_filesz)<=b.size(),"Invalid load segment");
            flash.insert(p.p_paddr,p.p_filesz);
            // Initialized writable data has both a load cost and a runtime cost.
            if ((p.p_flags&PF_W) || p.p_vaddr!=p.p_paddr)
                ram.insert(p.p_vaddr,p.p_memsz);
            else if (p.p_memsz>p.p_filesz)
                ram.insert(add(p.p_vaddr,p.p_filesz),p.p_memsz-p.p_filesz);
            if ((p.p_flags&(PF_W|PF_X))==(PF_W|PF_X)) notes.push_back("Ambiguous writable executable segment");
        }
        check(!flash.intervals.empty(),"No loadable bytes");
        try {
            auto section=[&](size_t i){
                check(i<h.e_shnum && h.e_shentsize==sizeof(S),"Invalid section reference");
                return at<S>(b,add(h.e_shoff,i*sizeof(S)));
            };
            size_t count=0;
            for(size_t i=0;i<h.e_shnum;++i) {
                S tab=section(i);
                if(tab.sh_type!=SHT_SYMTAB) continue;
                auto strings=section(tab.sh_link);
                check(strings.sh_type==SHT_STRTAB && add(strings.sh_offset,strings.sh_size)<=b.size()
                      && tab.sh_entsize==sizeof(Y) && tab.sh_size%sizeof(Y)==0
                      && add(tab.sh_offset,tab.sh_size)<=b.size(),"Malformed symbol table");
                for(U j=0;j<tab.sh_size;j+=sizeof(Y)) {
                    check(++count<=1000000,"Too many symbols");
                    auto y=at<Y>(b,tab.sh_offset+j);
                    if(!y.st_name || !y.st_shndx || y.st_shndx>=h.e_shnum ||
                       !(section(y.st_shndx).sh_flags&SHF_ALLOC)) continue;
                    check(y.st_name<strings.sh_size,"Invalid symbol offset");
                    auto pos=strings.sh_offset+y.st_name;
                    auto len=strnlen(b.data()+pos,min<U>(strings.sh_size-y.st_name,4097));
                    check(len<=4096 && len<strings.sh_size-y.st_name,"Invalid symbol name");
                    auto& size=symbols[b.substr(pos,len)];
                    size=add(size,y.st_size);
                }
            }
        } catch(const runtime_error& e) { symbols.clear(); notes.push_back(e.what()); }
        if(symbols.empty()) notes.push_back("No usable symbols");
    }
    explicit Image(const fs::path& f) {
        auto b=readFile(f);
        check(b.size()>=EI_NIDENT && !memcmp(b.data(),ELFMAG,SELFMAG) &&
              b[EI_DATA]==ELFDATA2LSB,"Expected little-endian ELF");
        if(b[EI_CLASS]==ELFCLASS32) { bits=32; parse<Elf32_Ehdr,Elf32_Phdr,Elf32_Shdr,Elf32_Sym>(b); }
        else if(b[EI_CLASS]==ELFCLASS64) { bits=64; parse<Elf64_Ehdr,Elf64_Phdr,Elf64_Shdr,Elf64_Sym>(b); }
        else throw runtime_error("Unknown ELF class");
    }
    void show() const {
        cout<<"ELF"<<bits<<"  machine "<<machine<<"\nArea       Origin          Loaded/used     Span (B)\n";
        for(auto [name,a]:{pair{"FLASH",&flash},pair{"RAM",&ram}})
            cout<<left<<setw(11)<<name<<"0x"<<hex<<setw(14)<<a->first()<<dec<<setw(16)<<a->used()<<a->span(a->first())<<'\n';
        for(auto& n:notes) cout<<"Partial: "<<n<<'\n';
    }
};
inline void changes(const Image* old,const Image& now) {
    map<string,int64_t> delta;
    if(old) {
        check(now.machine==old->machine && now.bits==old->bits,"Mismatched architectures");
        cout<<showpos<<"Flash bytes "<<int64_t(now.flash.used())-int64_t(old->flash.used())
            <<"   RAM bytes "<<int64_t(now.ram.used())-int64_t(old->ram.used())<<noshowpos<<'\n';
        if(old->symbols.empty() || now.symbols.empty()){ cout<<"Partial: symbol comparison unavailable\n"; return; }
        for(auto& [s,n]:old->symbols) delta[s]-=n;
    }
    for(auto& [s,n]:now.symbols) delta[s]+=n;
    vector<pair<string,int64_t>> v(delta.begin(),delta.end());
    stable_sort(v.begin(),v.end(),[](auto& a,auto& b){return abs(a.second)>abs(b.second);});
    cout<<"Largest named symbols (bytes, aliases may overlap)\n";
    for(size_t i=0;i<min<size_t>(12,v.size()) && v[i].second;++i)
        cout<<right<<setw(10)<<v[i].second<<"  "<<v[i].first<<'\n';
}
// Keep extraction evidence separate from the cross-reference table.
inline int why(const string& file,const string& name) {
    istringstream in(readFile(file)); string line,last; bool refs=false,match=false,seen=false;
    while(getline(in,line)) {
        if(line=="Cross Reference Table") { refs=true; continue; }
        if(!refs && line.find("("+name+")")!=string::npos) {
            if(line.find(".a(")==string::npos && last.find(".a(")!=string::npos) cout<<last<<'\n';
            cout<<"Map evidence: "<<line<<'\n'; seen=true;
        }
        if(refs && !line.empty()) {
            if(!isspace((unsigned char)line[0])) {
                istringstream row(line); string key; row>>key; match=key==name;
                if(match) { cout<<"Definition: "<<line<<'\n'; seen=true; }
            } else if(match) cout<<"Reference: "<<line<<'\n';
        }
        last=line;
    }
    if(!seen) cout<<"No matching evidence. Link with -Wl,-Map=firmware.map,--cref\n";
    else cout<<"References may include discarded sections. Rebuild to measure savings.\n";
    return seen?0:2;
}
}
