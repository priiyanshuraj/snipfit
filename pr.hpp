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
struct Row {
    string id,kind,target,basis;
    U machine=0,bits=0,flags=0,flash=0,writable=0,slot=0;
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
    check(fs::is_directory(root),"Pass a built project or output directory");
    root=fs::absolute(root).lexically_normal();
    vector<Artifact> a; vector<fs::path> elfs,descs; size_t count=0;
    for(fs::recursive_directory_iterator it(root),end;it!=end;++it) {
        check(++count<=150000,"Tree too large; pass the build directory");
        auto p=it->path();auto name=p.filename().string();
        if(it->is_symlink()||name==".git"||name==".snipfit"||name=="node_modules"||name=="CMakeFiles"||name==".venv"||name=="_deps"||name=="libdeps"||it.depth()>=10) {
            it.disable_recursion_pending();continue;
        }
        if(file(p)&&p.extension()==".elf")elfs.push_back(p);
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
template<class E,class P,class S> inline Row measure(const Artifact& a,const string& b){
    auto h=Image::at<E>(b,0);
    check(h.e_type==ET_EXEC&&h.e_ehsize==sizeof(E)&&h.e_phentsize==sizeof(P)&&h.e_phnum<4096&&h.e_shentsize==sizeof(S)&&h.e_shnum>0,"Expected linked static ELF with section table");
    Area loads,writes;
    for(size_t i=0;i<h.e_phnum;i++){
        auto p=Image::at<P>(b,add(h.e_phoff,i*sizeof(P)));
        check(p.p_type!=PT_DYNAMIC&&p.p_type!=PT_INTERP,"Dynamic ELF unsupported");
        if(p.p_type!=PT_LOAD)continue;
        check(p.p_filesz<=p.p_memsz&&add(p.p_offset,p.p_filesz)<=b.size(),"Invalid load segment");
        loads.insert(p.p_paddr,p.p_filesz);
    }
    for(size_t i=0;i<h.e_shnum;i++){
        auto s=Image::at<S>(b,add(h.e_shoff,i*sizeof(S)));
        if((s.sh_flags&(SHF_ALLOC|SHF_WRITE))==(SHF_ALLOC|SHF_WRITE))writes.insert(s.sh_addr,s.sh_size);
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
    return {a.id,a.kind,a.target,a.basis,h.e_machine,b[EI_CLASS]==ELFCLASS32?32ull:64ull,h.e_flags,flash,writes.used(),slot};
}
inline Row measure(const Artifact& a){
    auto b=readFile(a.elf);
    check(b.size()>=EI_NIDENT&&!memcmp(b.data(),ELFMAG,SELFMAG)&&b[EI_DATA]==ELFDATA2LSB,"Expected little-endian ELF: "+a.elf.string());
    if(b[EI_CLASS]==ELFCLASS32)return measure<Elf32_Ehdr,Elf32_Phdr,Elf32_Shdr>(a,b);
    if(b[EI_CLASS]==ELFCLASS64)return measure<Elf64_Ehdr,Elf64_Phdr,Elf64_Shdr>(a,b);
    throw runtime_error("Unknown ELF class");
}
inline void save(const fs::path& p,const vector<Row>& rows) {
    ofstream o(p);check(bool(o),"Cannot create snapshot");
    o<<"SNIPFIT_PR_1\n";
    for(auto& r:rows)o<<r.id<<'\t'<<r.kind<<'\t'<<r.target<<'\t'<<r.basis<<'\t'<<r.machine<<'\t'<<r.bits<<'\t'<<r.flags<<'\t'<<r.flash<<'\t'<<r.writable<<'\t'<<r.slot<<'\n';
    o.close();check(bool(o),"Snapshot write failed");
}
inline map<string,Row> load(const fs::path& p){
    istringstream in(readFile(p,1<<20));string l;
    check(bool(getline(in,l))&&l=="SNIPFIT_PR_1","Unsupported snapshot: "+p.string());
    map<string,Row> rows;
    while(getline(in,l)){
        istringstream s(l);Row r;string m,b,f,x,y,z,extra;
        check(bool(s>>r.id>>r.kind>>r.target>>r.basis>>m>>b>>f>>x>>y>>z)&&!(s>>extra),"Malformed snapshot");
        token(r.id);token(r.kind);token(r.target);token(r.basis);
        r.machine=number(m);r.bits=number(b);r.flags=number(f);r.flash=number(x);r.writable=number(y);r.slot=number(z);
        check(r.flash>0&&rows.size()<100&&rows.emplace(r.id,r).second,"Duplicate/invalid snapshot target");
    }
    check(!rows.empty(),"Empty snapshot");return rows;
}
inline int compare(const fs::path& before,const fs::path& after,U growth,U writeGrowth,U limit,U writableLimit,string summary,string output){
    auto a=load(before),b=load(after);
    check(a.size()==b.size(),"Target set changed; compare consistent builds");
    ostringstream md,j; bool pass=true,first=true;
    md<<"## Snipfit firmware budget\n\n| Target | Image bytes before → after | Δ bytes | Writable allocated bytes before → after | App limit | Status |\n|---|---:|---:|---:|---:|---|\n";
    j<<"{\"targets\":[";
    for(auto&[id,r]:b){
        check(a.contains(id),"Target set changed: "+id);auto p=a.at(id);
        check(p.kind==r.kind&&p.target==r.target&&p.basis==r.basis&&p.machine==r.machine&&p.bits==r.bits&&p.flags==r.flags,"Incompatible targets/build formats: "+id);
        auto delta=int64_t(r.flash)-int64_t(p.flash),wd=int64_t(r.writable)-int64_t(p.writable);
        U cap=limit;
        for(U v:{p.slot,r.slot})if(v)cap=cap?min(cap,v):v;
        bool ok=delta<=int64_t(growth)&&wd<=int64_t(writeGrowth)&&(!cap||r.flash<=cap)&&(!writableLimit||r.writable<=writableLimit);
        pass&=ok;
        md<<"| "<<id<<" ("<<r.kind<<", "<<r.target<<", "<<r.basis<<") | "<<p.flash<<" → "<<r.flash<<" | "<<showpos<<delta<<noshowpos<<" | "<<p.writable<<" → "<<r.writable<<" | "<<(cap?to_string(cap):"—")<<" | "<<(ok?"PASS":"OVER")<<" |\n";
        if(!first)j<<',';
        first=false;
        j<<"{\"id\":"<<json(id)<<",\"adapter\":"<<json(r.kind)<<",\"target\":"<<json(r.target)<<",\"basis\":"<<json(r.basis)<<",\"before\":"<<p.flash<<",\"after\":"<<r.flash<<",\"delta\":"<<delta<<",\"writable_before\":"<<p.writable<<",\"writable_after\":"<<r.writable<<",\"limit\":"<<cap<<",\"pass\":"<<(ok?"true":"false")<<'}';
    }
    md<<"\n"<<(pass?"**PASS**":"**OVER: firmware size policy failed**")<<" · Allowed image growth "<<growth<<" B, writable growth "<<writeGrowth<<" B per target.\n\n"
      <<"Image basis is packaged binary length (bin) or union of ELF load bytes (load). Writable allocated sections are a static footprint indicator, not total physical RAM. Neither proves behavior, timing, stack peaks, or fit in every memory region. Build both revisions with the same toolchain, board and configuration.\n";
    j<<"],\"status\":"<<json(pass?"PASS":"OVER")<<"}\n";
    cout<<md.str();
    if(!summary.empty()){ofstream o(summary,ios::app);check(bool(o<<md.str()),"Summary write failed");}
    if(!output.empty()){ofstream o(output);check(bool(o<<j.str()),"JSON write failed");}
    return pass?0:1;
}
inline int command(const vector<string>& args){
    check(args.size()>=3,"Use pr snapshot ROOT or pr compare BASE HEAD");
    auto mode=args[1];size_t pos=mode=="compare"?4:3;
    check((mode=="snapshot"||mode=="compare")&&args.size()>=pos,"Invalid pr command");
    map<string,string> opts;
    for(size_t i=pos;i<args.size();i+=2){check(i+1<args.size(),"Missing option value");check(opts.emplace(args[i],args[i+1]).second,"Duplicate option");}
    auto get=[&](string key,string fallback){auto i=opts.find(key);if(i==opts.end())return fallback;auto s=i->second;opts.erase(i);return s;};
    if(mode=="snapshot"){
        auto adapter=get("--adapter","auto"),target=get("--target",""),out=get("--out","snipfit-pr.tsv");
        check(adapter=="auto"||adapter=="esp-idf"||adapter=="zephyr"||adapter=="platformio"||adapter=="stm32cube"||adapter=="elf","Unknown adapter");
        check(opts.empty(),"Unknown snapshot option");
        vector<Row> rows;
        for(auto& a:locate(args[2],adapter,target)){
            auto r=measure(a);rows.push_back(r);
            cout<<r.id<<" "<<r.kind<<" "<<r.target<<" "<<r.flash<<" image bytes ("<<r.basis<<"), "<<r.writable<<" writable bytes\n";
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
