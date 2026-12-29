// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "image.hpp"
#include <cstdlib>
#include <regex>
namespace sf {
namespace pr {
struct Artifact {
    string id,kind,target,basis;
    fs::path elf,package,partitions;
};
#include "pr-detail.hpp"
struct Row {
    string id,kind,target,basis;
    U machine=0,bits=0,flags=0,flash=0,writable=0,slot=0;
    bool details=false;
    Metrics sections,symbols;
    map<string,RegionUsage> regions;
};
inline string token(string s) {
    check(!s.empty() && s.size()<=512 && all_of(s.begin(),s.end(),[](unsigned char c){
        return isalnum(c)||c=='/'||c=='_'||c=='-'||c=='.'||c==':'||c=='+'||c=='@';
    }),"Invalid identifier: use letters, digits and /_.-:+@");
    return s;
}
inline bool file(const fs::path& p){return fs::is_regular_file(p) && !fs::is_symlink(p);}
inline string readMeta(const fs::path& p,const string& key) {
    // SDK metadata uses simple string values for these fixed ASCII fields.
    auto s=readFile(p,4<<20); regex r("\""+key+"\"[[:space:]]*:[[:space:]]*\"([^\"\\\\]*)\"");
    smatch m; return regex_search(s,m,r)?m[1].str():"";
}
inline string configValue(const fs::path& p,const string& key) {
    if(!file(p))return "";
    istringstream in(readFile(p,4<<20)); string l;
    while(getline(in,l))if(l.starts_with(key+"=")){
        l=l.substr(key.size()+1);
        if(l.size()>=2&&l.front()=='"'&&l.back()=='"')l=l.substr(1,l.size()-2);
        return l;
    }
    return "";
}
inline fs::path companion(fs::path p,string ext){return p.replace_extension(ext);}
inline string relativeId(const fs::path& p,const fs::path& root){
    auto rel=p.lexically_relative(root).generic_string();
    return token(rel.empty()||rel=="."?"app":rel);
}
inline vector<Artifact> locate(fs::path root,string adapter,string target) {
    if(file(root)){
        check(adapter=="auto"||adapter=="elf","Single-file mode uses the generic ELF adapter");
        auto b=companion(root,".bin");return {{token(root.filename().string()),"elf",token(target.empty()?root.stem().string():target),file(b)?"bin":"load",root,file(b)?b:fs::path{},{}}};
    }
    check(fs::is_directory(root),"Pass a built project or output directory");
    root=fs::absolute(root).lexically_normal();
    vector<Artifact> a; vector<fs::path> elfs,descs; size_t count=0;
    for(fs::recursive_directory_iterator it(root),end;it!=end;++it) {
        check(++count<=150000,"Tree too large; pass the build directory");
        auto p=it->path();auto name=p.filename().string();
        if(it->is_symlink()||name==".git"||name==".snipfit"||name=="node_modules"||name=="CMakeFiles"||name==".venv"||name=="_deps"||name=="libdeps"||it.depth()>=10) {
            it.disable_recursion_pending();continue;
        }
        if(file(p)&&(p.extension()==".elf"||(adapter=="elf"&&(p.extension()==".axf"||p.extension()==".out"))))elfs.push_back(p);
        if(file(p)&&name=="project_description.json")descs.push_back(p);
    }
    sort(elfs.begin(),elfs.end());sort(descs.begin(),descs.end());
    auto allow=[&](string kind){return adapter=="auto"||adapter==kind;};
    if(allow("esp-idf"))for(auto& d:descs){
        string elf=readMeta(d,"app_elf"),bin=readMeta(d,"app_bin");
        // Exclude bootloader component metadata. Only application images.
        auto dir=d.parent_path(); if(dir.filename()=="bootloader")continue;
        check(!elf.empty()&&!bin.empty(),"Incomplete ESP-IDF application metadata: "+d.string());
        auto e=dir/fs::path(elf).filename(),b=dir/fs::path(bin).filename();
        check(file(e)&&file(b),"ESP-IDF application artifacts missing: "+dir.string());
        auto t=readMeta(d,"target");check(!t.empty()||!target.empty(),"Unknown ESP-IDF target");
        a.push_back({relativeId(dir,root),"esp-idf",token(target.empty()?t:target),"bin",e,b,dir/"partition_table/partition-table.bin"});
    }
    if(allow("zephyr"))for(auto& e:elfs)if(e.filename()=="zephyr.elf"&&e.parent_path().filename()=="zephyr"){
        auto dir=e.parent_path(),b=dir/"zephyr.bin";
        auto t=configValue(dir/".config","CONFIG_BOARD_TARGET");
        if(t.empty())t=configValue(dir/".config","CONFIG_BOARD");
        if(t.empty())t=configValue(dir/".config","CONFIG_SOC");
        check(!t.empty()||!target.empty(),"Zephyr target missing; supply --target");
        a.push_back({relativeId(dir.parent_path(),root),"zephyr",token(target.empty()?t:target),file(b)?"bin":"load",e,file(b)?b:fs::path{} ,{}});
    }
    if(allow("platformio"))for(auto& e:elfs)if(e.filename()=="firmware.elf"){
        auto dir=e.parent_path();bool pio=adapter=="platformio";
        for(auto p=dir;p.has_parent_path()&&p!=p.parent_path();p=p.parent_path())if(p.filename()==".pio")pio=true;
        if(!pio)continue;
        auto b=dir/"firmware.bin";
        a.push_back({relativeId(dir,root),"platformio",token(target.empty()?dir.filename().string():target),file(b)?"bin":"load",e,file(b)?b:fs::path{},{}});
    }
    if(allow("stm32cube") && a.empty()){
        bool cube=adapter=="stm32cube";
        if(!cube)for(auto& e:fs::directory_iterator(root))if(e.path().extension()==".ioc"||e.path().filename()==".cproject")cube=true;
        if(cube)for(auto& e:elfs){
            auto b=companion(e,".bin");
            a.push_back({relativeId(e,root),"stm32cube",token(target.empty()?e.stem().string():target),file(b)?"bin":"load",e,file(b)?b:fs::path{},{}});
        }
    }
    if(adapter=="elf")for(auto& e:elfs)a.push_back({relativeId(e,root),"elf",token(target.empty()?e.stem().string():target),"load",e,{},{}});
    check(!a.empty(),"No native build artifacts identified. Build first or choose --adapter explicitly (elf, zephyr, esp-idf, platformio, stm32cube).");
    check(a.size()<=100,"Too many targets; narrow the build root");
    set<string> ids;
    for(auto& v:a)check(ids.insert(v.id).second,"Ambiguous target ID "+v.id+"; use a narrower build root");
    return a;
}
template<class E,class P,class S,class Y> inline Row measure(const Artifact& a,const string& b,const vector<RegionSpec>& specs){
    auto h=Image::at<E>(b,0);
    check(h.e_type==ET_EXEC&&h.e_ehsize==sizeof(E)&&h.e_phentsize==sizeof(P)&&h.e_phnum<4096&&h.e_shentsize==sizeof(S)&&h.e_shnum>0,"Expected linked static ELF with section table");
    Area loads,writes,runtime;
    auto section=[&](size_t i){check(i<h.e_shnum,"Invalid section index");return Image::at<S>(b,add(h.e_shoff,i*sizeof(S)));};
    auto name=[&](const S& table,U offset){
        check(table.sh_type==SHT_STRTAB&&add(table.sh_offset,table.sh_size)<=b.size()&&offset<table.sh_size,"Invalid string table");
        U start=add(table.sh_offset,offset);size_t n=strnlen(b.data()+start,min<U>(table.sh_size-offset,4097));
        check(n<=4096&&n<table.sh_size-offset,"Invalid ELF name");return b.substr(start,n);
    };
    auto strings=section(h.e_shstrndx); Metrics sections,symbols;
    map<string,Area> symbolAreas;
    for(size_t i=0;i<h.e_phnum;i++){
        auto p=Image::at<P>(b,add(h.e_phoff,i*sizeof(P)));
        check(p.p_type!=PT_DYNAMIC&&p.p_type!=PT_INTERP,"Dynamic ELF unsupported");
        if(p.p_type!=PT_LOAD)continue;
        check(p.p_filesz<=p.p_memsz&&add(p.p_offset,p.p_filesz)<=b.size(),"Invalid load segment");
        loads.insert(p.p_paddr,p.p_filesz);
    }
    for(size_t i=0;i<h.e_shnum;i++){
        auto s=section(i);
        if(s.sh_flags&SHF_ALLOC){
            runtime.insert(s.sh_addr,s.sh_size);
            if(s.sh_flags&SHF_WRITE)writes.insert(s.sh_addr,s.sh_size);
            if(s.sh_size){auto n=name(strings,s.sh_name);if(!n.empty())sections[n]=add(sections[n],s.sh_size);}
        }
        if(s.sh_type!=SHT_SYMTAB)continue;
        auto str=section(s.sh_link);
        check(s.sh_entsize==sizeof(Y)&&s.sh_size%sizeof(Y)==0&&add(s.sh_offset,s.sh_size)<=b.size()&&s.sh_size/sizeof(Y)<=1000000,"Invalid ELF symbols");
        for(U k=0;k<s.sh_size;k+=sizeof(Y)){
            auto y=Image::at<Y>(b,add(s.sh_offset,k));
            auto typ=ELF64_ST_TYPE(y.st_info);
            if(!y.st_name||!y.st_size||!y.st_shndx||y.st_shndx>=h.e_shnum||(typ!=STT_FUNC&&typ!=STT_OBJECT))continue;
            auto sec=section(y.st_shndx);if(!(sec.sh_flags&SHF_ALLOC))continue;
            auto sym=name(str,y.st_name);if(sym.empty())continue;
            auto key=name(strings,sec.sh_name)+":"+sym;
            check(key.size()<=8192,"Oversized symbol name");
            symbolAreas[key].insert(y.st_value,y.st_size);
            check(symbolAreas.size()<=250000,"Too many named symbols");
        }
    }
    check(!loads.intervals.empty(),"Empty ELF image");
    U flash=a.package.empty()?loads.used():fs::file_size(a.package);
    check(flash>0&&flash<=INT64_MAX,"Empty or oversized application binary");
    U slot=0;
    if(!a.partitions.empty()&&file(a.partitions)){
        auto bytes=readFile(a.partitions,4096);
        check(bytes.size()>=32&&bytes.size()%32==0,"Invalid ESP-IDF partition size");
        for(size_t i=0;i+32<=bytes.size();i+=32){
            auto u=[&](size_t n){return U((unsigned char)bytes[i+n]);};
            U magic=u(0)|(u(1)<<8);
            if(magic==0xffff||magic==0xebeb)break;
            check(magic==0x50aa,"Invalid ESP-IDF partition entry");
            if(u(2)==0){
                U size=u(8)|(u(9)<<8)|(u(10)<<16)|(u(11)<<24);
                check(size>0,"Empty application partition");
                slot=slot?min(slot,size):size;
            }
        }
        check(slot>0,"No ESP-IDF application partitions");
    }
    for(auto& [k,v]:symbolAreas)symbols.emplace(k,v.used());
    return {a.id,a.kind,a.target,a.basis,h.e_machine,b[EI_CLASS]==ELFCLASS32?32ull:64ull,h.e_flags,flash,writes.used(),slot,true,move(sections),move(symbols),regionsFor(specs,a.id,a.target,loads,runtime,writes)};
}
inline Row measure(const Artifact& a,const vector<RegionSpec>& specs={}){
    auto b=readFile(a.elf);
    check(b.size()>=EI_NIDENT&&!memcmp(b.data(),ELFMAG,SELFMAG)&&b[EI_DATA]==ELFDATA2LSB,"Expected little-endian ELF: "+a.elf.string());
    if(b[EI_CLASS]==ELFCLASS32)return measure<Elf32_Ehdr,Elf32_Phdr,Elf32_Shdr,Elf32_Sym>(a,b,specs);
    if(b[EI_CLASS]==ELFCLASS64)return measure<Elf64_Ehdr,Elf64_Phdr,Elf64_Shdr,Elf64_Sym>(a,b,specs);
    throw runtime_error("Unknown ELF class");
}
inline void save(const fs::path& p,const vector<Row>& rows) {
    ofstream o(p);check(bool(o),"Cannot create snapshot");
    o<<"SNIPFIT_PR_2\n";
    for(auto& r:rows){
        o<<"T\t"<<r.id<<'\t'<<r.kind<<'\t'<<r.target<<'\t'<<r.basis<<'\t'<<r.machine<<'\t'<<r.bits<<'\t'<<r.flags<<'\t'<<r.flash<<'\t'<<r.writable<<'\t'<<r.slot<<'\t'<<r.details<<'\n';
        for(auto& [k,v]:r.sections)o<<"C\t"<<r.id<<'\t'<<encode(k)<<'\t'<<v<<'\n';
        for(auto& [k,v]:r.symbols)o<<"S\t"<<r.id<<'\t'<<encode(k)<<'\t'<<v<<'\n';
        for(auto& [k,v]:r.regions)o<<"R\t"<<r.id<<'\t'<<k<<'\t'<<v.mode<<'\t'<<v.origin<<'\t'<<v.capacity<<'\t'<<v.growth<<'\t'<<v.used<<'\t'<<v.span<<'\n';
    }
    o.close();check(bool(o),"Snapshot write failed");
}
inline map<string,Row> load(const fs::path& p){
    istringstream in(readFile(p,64<<20));string l;
    check(bool(getline(in,l))&&(l=="SNIPFIT_PR_1"||l=="SNIPFIT_PR_2"),"Unsupported snapshot: "+p.string());
    bool v2=l=="SNIPFIT_PR_2";map<string,Row> rows;size_t count=0;
    while(getline(in,l)){
        check(++count<=1000000,"Snapshot too many records");istringstream s(l);Row r;string m,b,f,x,y,z,extra,type="T";
        if(v2)check(bool(s>>type),"Malformed record");
        if(type=="C"||type=="S"){
            string id,key,value;check(bool(s>>id>>key>>value)&&!(s>>extra)&&rows.contains(id)&&rows.at(id).details,"Malformed detail");
            auto& t=rows.at(id);auto& dest=type=="C"?t.sections:t.symbols;
            check(dest.emplace(decode(key),number(value)).second,"Duplicate detail");continue;
        }
        if(type=="R"){
            string id,key,mode,o,c,g,u,sp;
            check(bool(s>>id>>key>>mode>>o>>c>>g>>u>>sp)&&!(s>>extra)&&rows.contains(id),"Malformed region");
            token(key);check(mode=="load"||mode=="runtime"||mode=="writable","Invalid region mode");
            RegionUsage v{mode,number(o),number(c),number(g),number(u),number(sp)};
            check(v.used<=v.span&&rows.at(id).regions.emplace(key,v).second,"Invalid or duplicate region");continue;
        }
        check(type=="T"&&bool(s>>r.id>>r.kind>>r.target>>r.basis>>m>>b>>f>>x>>y>>z),"Malformed snapshot");
        if(v2){string d;check(bool(s>>d)&&(d=="0"||d=="1"),"Invalid detail flag");r.details=d=="1";}
        check(!(s>>extra),"Extra snapshot columns");
        token(r.id);token(r.kind);token(r.target);token(r.basis);
        r.machine=number(m);r.bits=number(b);r.flags=number(f);r.flash=number(x);r.writable=number(y);r.slot=number(z);
        check(r.flash>0&&rows.size()<100&&rows.emplace(r.id,move(r)).second,"Duplicate/invalid snapshot target");
    }
    check(!rows.empty(),"Empty snapshot");return rows;
}
inline bool compatible(const Row& a,const Row& b){
    // AVR EF_AVR_LINKRELAX_PREPARED (0x80) describes build relaxation,
    // not the CPU/ABI. Preserve every other flag and require the same machine.
    U mask=a.machine==EM_AVR?~U(0x80):~U(0);
    return a.kind==b.kind&&a.target==b.target&&a.basis==b.basis&&a.machine==b.machine&&a.bits==b.bits&&(a.flags&mask)==(b.flags&mask);
}
inline bool regionPolicy(const Row& a,const Row& b){
    check(a.regions.size()==b.regions.size(),"Region policy changed; use the same trusted region file");
    bool ok=true;for(auto& [name,r]:b.regions){
        check(a.regions.contains(name),"Region policy changed: "+name);auto p=a.regions.at(name);
        check(r.mode==p.mode&&r.origin==p.origin&&r.capacity==p.capacity&&r.growth==p.growth,"Region definition changed: "+name);
        ok&=r.span<=r.capacity&&difference(r.span,p.span)<=int64_t(r.growth)&&difference(r.used,p.used)<=int64_t(r.growth);
    }return ok;
}
inline int compare(const fs::path& before,const fs::path& after,U growth,U writeGrowth,U limit,U writableLimit,string summary,string output){
    auto a=load(before),b=load(after);
    check(a.size()==b.size(),"Target set changed; compare consistent builds");
    ostringstream md,j,detail; bool pass=true,first=true;
    md<<"## Snipfit firmware budget\n\n| Target | Image bytes before → after | Δ bytes | Writable allocated bytes before → after | App limit | Status |\n|---|---:|---:|---:|---:|---|\n";
    j<<"{\"targets\":[";
    for(auto&[id,r]:b){
        check(a.contains(id),"Target set changed: "+id);const auto& p=a.at(id);
        check(compatible(p,r),"Incompatible targets/build formats: "+id+" (machine "+to_string(p.machine)+" -> "+to_string(r.machine)+", flags "+to_string(p.flags)+" -> "+to_string(r.flags)+", basis "+p.basis+" -> "+r.basis+")");
        auto delta=int64_t(r.flash)-int64_t(p.flash),wd=int64_t(r.writable)-int64_t(p.writable);
        U cap=limit;
        for(U v:{p.slot,r.slot})if(v)cap=cap?min(cap,v):v;
        bool ok=delta<=int64_t(growth)&&wd<=int64_t(writeGrowth)&&(!cap||r.flash<=cap)&&(!writableLimit||r.writable<=writableLimit);
        ok &= regionPolicy(p,r);
        pass&=ok;
        md<<"| "<<id<<" ("<<r.kind<<", "<<r.target<<", "<<r.basis<<") | "<<p.flash<<" → "<<r.flash<<" | "<<showpos<<delta<<noshowpos<<" | "<<p.writable<<" → "<<r.writable<<" | "<<(cap?to_string(cap):"—")<<" | "<<(ok?"PASS":"OVER")<<" |\n";
        if(!first)j<<',';
        first=false;
        j<<"{\"id\":"<<json(id)<<",\"adapter\":"<<json(r.kind)<<",\"target\":"<<json(r.target)<<",\"basis\":"<<json(r.basis)<<",\"elf_flags_before\":"<<p.flags<<",\"elf_flags_after\":"<<r.flags<<",\"before\":"<<p.flash<<",\"after\":"<<r.flash<<",\"delta\":"<<delta<<",\"writable_before\":"<<p.writable<<",\"writable_after\":"<<r.writable<<",\"limit\":"<<cap<<",\"pass\":"<<(ok?"true":"false");
        j<<",\"regions\":[";
        if(!r.regions.empty()){
            detail<<"\n### "<<markdown(id)<<" region budgets\n\n| Region | Occupied span before → after | Capacity | Used bytes before → after | Status |\n|---|---:|---:|---:|---|\n";
            bool firstRegion=true;for(auto& [name,v]:r.regions){const auto& old=p.regions.at(name);
                bool fits=v.span<=v.capacity&&difference(v.span,old.span)<=int64_t(v.growth)&&difference(v.used,old.used)<=int64_t(v.growth);
                detail<<"| "<<markdown(name)<<" ("<<v.mode<<") | "<<old.span<<" → "<<v.span<<" | "<<v.capacity<<" | "<<old.used<<" → "<<v.used<<" | "<<(fits?"PASS":"OVER")<<" |\n";
                if(!firstRegion)j<<',';
                firstRegion=false;
                j<<"{\"name\":"<<json(name)<<",\"mode\":"<<json(v.mode)<<",\"origin\":"<<v.origin<<",\"capacity\":"<<v.capacity<<",\"growth_limit\":"<<v.growth<<",\"before_span\":"<<old.span<<",\"after_span\":"<<v.span<<",\"before_used\":"<<old.used<<",\"after_used\":"<<v.used<<",\"pass\":"<<(fits?"true":"false")<<'}';
            }
        }
        j<<"],\"symbol_detail\":"<<(p.details&&r.details&&!p.symbols.empty()&&!r.symbols.empty()?"true":"false")<<",\"section_deltas\":";
        if(p.details&&r.details)deltaJson(j,p.sections,r.sections,200);else j<<"[]";
        j<<",\"symbol_deltas\":";
        if(p.details&&r.details&&!p.symbols.empty()&&!r.symbols.empty()){
            deltaJson(j,p.symbols,r.symbols,200);
            auto ds=deltas(p.symbols,r.symbols);
            if(!ds.empty()){
                detail<<"\n### "<<markdown(id)<<" largest symbol changes\n\n| Section:symbol | Δ bytes |\n|---|---:|\n";
                for(size_t i=0;i<min<size_t>(12,ds.size());i++)detail<<"| "<<markdown(ds[i].first)<<" | "<<showpos<<ds[i].second<<noshowpos<<" |\n";
            }
        }else j<<"[]";
        j<<'}';
    }
    md<<detail.str()<<"\n"<<(pass?"**PASS**":"**OVER: firmware size policy failed**")<<" · Allowed image growth "<<growth<<" B, writable growth "<<writeGrowth<<" B per target.\n\n"
      <<"Image basis is packaged binary length (bin) or union of ELF load bytes (load). Writable allocated sections are a static footprint indicator, not total physical RAM. Neither proves behavior, timing, stack peaks, or fit in every memory region. Symbol bytes are attribution clues (aliases can overlap), not additive image totals. Region entries compare occupied address span and union bytes; uncovered bytes in a mapped mode fail. Build both revisions with the same toolchain, board and configuration.\n";
    j<<"],\"status\":"<<json(pass?"PASS":"OVER")<<"}\n";
    cout<<md.str();
    if(!summary.empty()){ofstream o(summary,ios::app);check(bool(o<<md.str()),"Summary write failed");}
    if(!output.empty()){ofstream o(output);check(bool(o<<j.str()),"JSON write failed");}
    return pass?0:1;
}
#include "pr-history.hpp"
#include "pr-fleet.hpp"
#include "pr-optimize.hpp"
inline int command(const vector<string>& args){
    if(args.size()==5&&args[1]=="fleet"&&args[3]=="--out")return fleetDashboard(args[2],args[4]);
    if(args.size()==7&&args[1]=="record"&&args[5]=="--stack"){record(args[2],args[3],args[4],args[6]);return 0;}
    if(args.size()==7&&args[1]=="optimize"&&args[3]=="--out"&&args[5]=="--max-trials")return optimizeNative(args[2],args[4],number(args[6]));
    if(args.size()==5&&args[1]=="optimize"&&args[3]=="--out")return optimizeNative(args[2],args[4],16);
    if(args.size()==5&&args[1]=="record"){record(args[2],args[3],args[4]);return 0;}
    if(args.size()==5&&args[1]=="history"&&args[3]=="--out")return dashboard(args[2],args[4]);
    check(args.size()>=3,"Use pr snapshot ROOT or pr compare BASE HEAD");
    auto mode=args[1];size_t pos=mode=="compare"?4:3;
    check((mode=="snapshot"||mode=="compare")&&args.size()>=pos,"Invalid pr command");
    map<string,string> opts;
    for(size_t i=pos;i<args.size();i+=2){check(i+1<args.size(),"Missing option value");check(opts.emplace(args[i],args[i+1]).second,"Duplicate option");}
    auto get=[&](string key,string fallback){auto i=opts.find(key);if(i==opts.end())return fallback;auto s=i->second;opts.erase(i);return s;};
    if(mode=="snapshot"){
        auto adapter=get("--adapter","auto"),target=get("--target",""),out=get("--out","snipfit-pr.tsv");
        auto specs=regionSpecs(get("--regions",""));
        check(adapter=="auto"||adapter=="esp-idf"||adapter=="zephyr"||adapter=="platformio"||adapter=="stm32cube"||adapter=="elf","Unknown adapter");
        check(opts.empty(),"Unknown snapshot option");
        vector<Row> rows;
        for(auto& a:locate(args[2],adapter,target)){
            auto r=measure(a,specs);
            cout<<r.id<<" "<<r.kind<<" "<<r.target<<" "<<r.flash<<" image bytes ("<<r.basis<<"), "<<r.writable<<" writable bytes\n";
            rows.push_back(move(r));
        }
        save(out,rows);return 0;
    }
    U growth=number(get("--max-growth","0")),wg=number(get("--max-writable-growth","0")),limit=number(get("--flash-limit","0")),wl=number(get("--writable-limit","0"));
    string summary=get("--summary",""),output=get("--json","");
    check(opts.empty(),"Unknown compare option");
    return compare(args[2],args[3],growth,wg,limit,wl,summary,output);
}
}
}
