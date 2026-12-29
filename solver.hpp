// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "image.hpp"
#include <bit>
#include <chrono>
#include <sys/wait.h>
#include <unistd.h>

namespace sf {
inline string trim(string s) {
    auto i=s.find_first_not_of(" \t\r\n");
    return i==string::npos?"":s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
}
inline void writeFile(const fs::path& p,const string& s) {
    ofstream out(p,ios::binary);
    out<<s; out.close(); check(bool(out),"Cannot write "+p.string());
}
inline string quote(const string& s) {
    string q="'";
    for(char c:s) { if(c=='\'') q+="'\\''"; else q+=c; }
    return q+"'";
}
inline int run(const string& command) {
    int code=system(command.c_str());
    return code>=0 && WIFEXITED(code)?WEXITSTATUS(code):255;
}
inline bool safeName(const string& s) {
    return !s.empty() && s.size()<=128 && s[0]!='-' &&
           s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.-")==string::npos
           && s!="." && s!=".." && s!=".git";
}
inline string pathName(string s) {
    check(!s.empty() && !fs::path(s).is_absolute(),"Relative path required");
    for(auto& part:fs::path(s)) check(safeName(part.string()),"Unsafe path "+s);
    return s;
}
inline void regular(const fs::path& dir,const string& rel) {
    auto p=dir/rel;
    check(fs::is_regular_file(p) && fs::canonical(p)==p,"Missing file or symlink: "+rel);
}
struct Board {
    string name;
    U fo,fl,ro,rl;
};
struct Edit {
    string group,path,from,to;
    size_t offset=string::npos;
    unsigned line=0;
    string reason="Declared in profile";
    string compileFlag="",linkFlag="";
};
struct Profile {
    string build,test,elf,image;
    vector<Board> boards;
    vector<Edit> edits;
    set<string> required,scan;
    string probe,oracle,makefile,driver,cvar,lvar,gccLink,nativeObject;
    vector<pair<string,string>> functions;
    map<string,U> limits,growth;
    unsigned samples=1;
    U seconds=120, imageLimit=0;
    Profile()=default;
    explicit Profile(string path) {
        istringstream data(readFile(path,1<<20)); string line;
        set<string> names,unique;
        while(getline(data,line)) {
            line=trim(line);
            if(line.empty() || line[0]=='#') continue;
            istringstream row(line);
            string k,v; row>>k; getline(row,v); v=trim(v);
            check(!v.empty(),"Missing value for "+k);
            if(k!="board" && k!="change" && k!="require" && k!="scan" && k!="limit" && k!="function" && k!="growth")
                check(unique.insert(k).second,"Duplicate key "+k);
            istringstream fields(v);
            string extra;
            if(k=="build") build=v;
            else if(k=="test") test=v;
            else if(k=="tune"){
                fields>>makefile>>driver>>cvar>>lvar;
                pathName(makefile);
                check(safeName(driver) && (driver=="gcc" || driver.ends_with("-gcc") || driver=="g++" || driver.ends_with("-g++"))
                      && safeName(cvar) && safeName(lvar) && !(fields>>extra),"tune MAKEFILE GCC_DRIVER COMPILE_VAR LINK_VAR");
            }
            else if(k=="oracle")oracle=v;
            else if(k=="gcc-link")gccLink=v;
            else if(k=="native-object"){
                nativeObject=pathName(v);
                check(nativeObject.ends_with(".o"),"native-object needs an object path");
            }
            else if(k=="function"){
                string file,name;fields>>file>>name;
                check(file.ends_with(".c") && safeName(name) && !(fields>>extra) &&
                    find(functions.begin(),functions.end(),pair{file,name})==functions.end(),"function FILE.c SYMBOL");
                functions.emplace_back(pathName(file),name);
            }
            else if(k=="scan") scan.insert(pathName(v));
            else if(k=="probe") probe=v;
            else if(k=="samples"){
                auto n=number(v);check(n>0 && n<=20,"samples must be 1..20");samples=n;
            }
            else if(k=="growth"){
                string key,n;fields>>key>>n;
                check(safeName(key) && !(fields>>extra) && !n.empty() &&
                      n.find_first_not_of("0123456789")==string::npos && number(n)<=100 &&
                      growth.emplace(key,number(n)).second,"Expected growth METRIC PERCENT (0..100)");
            }
            else if(k=="limit") {
                string key,n;fields>>key>>n;
                check(safeName(key) && key!="device" && key!="nonce" && key!="sha256" &&
                      key!="board" && number(n)>0 && !(fields>>extra) && limits.emplace(key,number(n)).second,
                      "Expected unique limit METRIC MAXIMUM");
            }
            else if(k=="elf") elf=pathName(v);
            else if(k=="timeout") { seconds=number(v); check(seconds && seconds<=7200,"Bad timeout"); }
            else if(k=="image") {
                string n; fields>>image>>n; pathName(image); imageLimit=number(n);
                check(imageLimit && !(fields>>extra),"image PATH LIMIT");
            } else if(k=="require") required.insert(v);
            else if(k=="board") {
                string name,a,b,c,d; fields>>name>>a>>b>>c>>d;
                check(safeName(name) && names.insert(name).second && !(fields>>extra),"Invalid board "+name);
                Board board{name,number(a),number(b),number(c),number(d)};
                check(board.fl && board.rl && (add(board.fo,board.fl)<=board.ro ||
                     add(board.ro,board.rl)<=board.fo),"Invalid or overlapping budgets");
                boards.push_back(board);
            } else if(k=="change") {
                string g,p,f,t;
                fields>>g>>p; getline(fields,f,'|'); check(trim(f).empty(),"Use change GROUP FILE | FROM | TO");
                getline(fields,f,'|'); getline(fields,t);
                f=trim(f); t=trim(t);
                check(safeName(g) && !f.empty() && !t.empty() && f!=t,"Invalid change");
                edits.push_back({g,pathName(p),f,t});
            } else throw runtime_error("Unknown setting "+k);
        }
        check(!build.empty() && !test.empty() && !elf.empty() && !boards.empty(),"Need build, test, elf and board");
        check(nativeObject.empty() || !driver.empty(),"native-object requires tune");
        check(gccLink.empty() || (!driver.empty() && cvar!=lvar),"gcc-link requires tune with distinct compile and link variables");
        check(functions.size()<=4 && (functions.empty() || !driver.empty()),"Up to four function selectors with tune");
        check(driver.empty() || (edits.empty() && scan.empty()),"Use tune separately from scan/change");
        check(samples==1 || !probe.empty(),"samples requires a probe");
        for(auto& [key,_]:growth)check(limits.contains(key),"Add an absolute limit for "+key);
        check(probe.empty()==limits.empty(),"Pair probe with at least one limit");
        check(edits.size()<=16 && boards.size()<=64,"Maximum 16 changes and 64 boards");
    }
    vector<unsigned> plan(string mode) const {
        vector<unsigned> order;
        map<string,unsigned> groups;
        for(size_t i=0;i<edits.size();++i) groups[edits[i].group]|=1u<<i;
        set<unsigned> preferred;
        for(auto& [g,m]:groups) preferred.insert(m);
        for(unsigned m=0;m<(1u<<edits.size());++m)
            if(mode!="single" || popcount(m)<=1) order.push_back(m);
        auto rank=[&](unsigned m){
            if(!m) return 0;
            if(mode=="group") {
                if(preferred.contains(m) && popcount(m)>1) return 1;
                if(popcount(m)==1) return 2;
                // Test combinations of complete groups before partial replacements.
                int whole=0;
                for(auto g:preferred) {
                    if((g&m)==g) ++whole;
                    else if(g&m) return 20+popcount(m);
                }
                return 2+whole;
            }
            return popcount(m)+1;
        };
        stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b){return rank(a)<rank(b);});
        return order;
    }
};
#include "discovery.hpp"
#include "tuning.hpp"
struct Temp {
    fs::path root;
    Temp() {
        string p="/tmp/snipfit-XXXXXX";
        check(mkdtemp(p.data())!=nullptr,"Cannot create workspace");
        root=p;
    }
    ~Temp(){error_code ec; fs::remove_all(root,ec);}
};
struct Result {
    string board,status,log;
    U flash=0,ram=0,package=0;
    bool measured=false;
    string device="",digest="",packageDigest="",reason="",behavior="not run",trace="";
    vector<pair<string,int64_t>> deltas={};
    map<string,U> metrics={};
    bool operator==(const Result& b) const {
        return packageDigest==b.packageDigest && behavior==b.behavior && trace==b.trace && device==b.device && board==b.board && status==b.status && flash==b.flash && ram==b.ram && package==b.package;
    }
};
struct Trial {
    unsigned mask;
    bool confirm;
    vector<Result> rows;
    bool passes() const {
        return !rows.empty() && all_of(rows.begin(),rows.end(),[](auto& r){return r.status=="PASS";});
    }
    auto rank() const {
        U bytes=0;
        for(auto& r:rows) bytes=add(bytes,r.flash);
        return pair{popcount(mask),bytes};
    }
};
struct Solver {
    Profile profile;
    Temp tmp;
    fs::path out;
    vector<Trial> trials;
    string commit,mode;
    unsigned cap;
    U recover;
    map<string,U> baseline,baselineRam;
    bool hardware=false,automatic=false,smallest=false,strict=false;
    U percent=0;
    U goal(const string& board) const {
        if(!percent || !baseline.contains(board))return recover;
        auto bytes=baseline.at(board);
        return bytes/100*percent + (bytes%100*percent+99)/100;
    }
    string prBase;
    map<string,Trace> traces;
    map<string,map<string,U>> symbols;
    map<string,string> reference;
    vector<string> notes;
    map<string,Result> labBaseline;
    #include "evidence.hpp"
    Solver(Profile p,string m,unsigned maxTrials,U target):profile(move(p)),mode(m),cap(maxTrials),recover(target) {}
    void snapshot(bool output=true) {
        check(run("git rev-parse --verify HEAD >"+quote(tmp.root/"revision"))==0,"Run inside a Git repository with a commit");
        commit=trim(readFile(tmp.root/"revision"));
        check(safeName(commit) && run("git rev-parse --show-prefix >"+quote(tmp.root/"prefix"))==0 &&
              trim(readFile(tmp.root/"prefix")).empty(),"Start in the repository root");
        check(run("git diff --quiet HEAD --")==0,"Commit tracked changes first. Only HEAD is tested.");
        check(run("git archive --format=tar "+commit+" >"+quote(tmp.root/"tree.tar"))==0,"Cannot snapshot HEAD");
        if(output)createOutput();
    }
    void createOutput(){
        fs::path dir=".snipfit";
        check(!fs::is_symlink(dir),"Refusing symlink output");
        fs::create_directories(dir);
        out=fs::absolute(dir/tmp.root.filename());
        check(fs::create_directory(out),"Cannot create unique results directory");
        cout<<"Commit "<<commit<<"\nReport "<<out.string()<<'\n';
    }
    fs::path checkout(unsigned mask) {
        auto dir=tmp.root/"src";
        fs::remove_all(dir); fs::create_directory(dir);
        check(!run("tar -xf "+quote(tmp.root/"tree.tar")+" -C "+quote(dir)),"Cannot unpack snapshot");
        map<string,vector<const Edit*>> batches;
        for(size_t i=0;i<profile.edits.size();++i)
            if(mask&(1u<<i)) batches[profile.edits[i].path].push_back(&profile.edits[i]);
        for(auto& [path,edits]:batches){
            regular(dir,path);
            string data=readFile(dir/path,16<<20);
            map<size_t,const Edit*,greater<size_t>> sorted;
            string tail;
            for(auto e:edits){
                if(e->from.empty()){tail+=e->to;continue;}
                auto pos=e->offset;
                if(pos==string::npos) {
                    pos=data.find(e->from);
                    check(pos!=string::npos && data.find(e->from,pos+1)==string::npos,
                          "Expected one match in "+path+" for "+e->from);
                }
                check(sorted.emplace(pos,e).second,"Overlapping edits in "+path);
            }
            size_t end=data.size();
            for(auto& [pos,e]:sorted){
                check(pos+e->from.size()<=end && data.compare(pos,e->from.size(),e->from)==0,
                      "Overlapping or stale edit in "+path);
                data.replace(pos,e->from.size(),e->to);end=pos;
            }
            writeFile(dir/path,data+tail);
        }
        return dir;
    }
    Result evaluate(const Board& b,unsigned mask,size_t id) {
        auto dir=checkout(mask);
        Result r{b.name,"BUILD_ERROR",to_string(id)+"-"+b.name+".log"};
        string log=quote(out/r.log);
        auto call=[&](string cmd,string env=""){
            return run("cd "+quote(dir)+" && SNIP_BOARD="+quote(b.name)+" "+env+"timeout -k 3 "+
                       to_string(profile.seconds)+" sh -ec "+quote(cmd)+" >>"+log+" 2>&1");
        };
        check(!fs::exists(dir/profile.elf) && (profile.image.empty() || !fs::exists(dir/profile.image)),
              "Output artifacts must not be tracked");
        auto capture=tmp.root/"trace";
        int code=call(profile.build,profile.driver.empty()?"":Trace::prepare(capture,profile.driver));
        if(code) {
            string msg=readFile(out/r.log,128<<20);
            if(code==124 || code==137) r.status="TIMEOUT";
            else if(msg.find("overflowed by")!=string::npos || msg.find("will not fit in region")!=string::npos) r.status="LINK_OVERFLOW";
            return r;
        }
        try {
            if(!profile.driver.empty()){
                Trace t;t.read(capture);
                r.trace=t.describe();
                if(!id){traces[b.name]=t;cout<<"\n"<<r.trace<<"\n";}
                r.reason=rejection(profile,mask,t,traces[b.name]);
                if(!r.reason.empty()){
                    r.status=t.complete()?"INEFFECTIVE_FLAGS":"TRACE_INCOMPLETE";
                    ofstream(out/r.log,ios::app)<<"\n"<<r.reason<<"\n";
                    return r;
                }
            }
            regular(dir,profile.elf);
            Image a(dir/profile.elf);
            r.flash=a.flash.span(b.fo); r.ram=a.ram.span(b.ro);
            r.measured=true;
            if(!profile.image.empty()) {
                regular(dir,profile.image);
                r.package=fs::file_size(dir/profile.image);
                check(r.package>0,"Empty package");
                if(strict){
                    auto sum=tmp.root/"package.sha256";
                    check(!run("sha256sum "+quote(dir/profile.image)+" >"+quote(sum)),"Cannot hash packaged image");
                    r.packageDigest=readFile(sum).substr(0,64);
                    check(r.packageDigest.size()==64,"Missing package digest");
                }
            }
            for(auto& n:a.notes) if(n!="No usable symbols") throw runtime_error(n);
            if(id==0){
                baseline[b.name]=r.flash;baselineRam[b.name]=r.ram;
                symbols[b.name]=a.symbols;
            }
            if(!a.symbols.empty() && !symbols[b.name].empty()){
                map<string,int64_t> delta;
                if(id)for(auto& [name,size]:symbols[b.name])delta[name]-=size;
                for(auto& [name,size]:a.symbols)delta[name]+=size;
                for(auto& d:delta)if(d.second)r.deltas.push_back(d);
                stable_sort(r.deltas.begin(),r.deltas.end(),[](auto& x,auto& y){return abs(x.second)>abs(y.second);});
                if(r.deltas.size()>12)r.deltas.resize(12);
            }
            if(!profile.oracle.empty()){
                auto before=readFile(dir/profile.elf);
                auto package=profile.image.empty()?string{}:readFile(dir/profile.image);
                auto result=out/(to_string(id)+"-"+b.name+".stdout");
                code=call("("+profile.oracle+"\n) >"+quote(result));
                regular(dir,profile.elf);
                if(!profile.image.empty())regular(dir,profile.image);
                if(before!=readFile(dir/profile.elf) || (!profile.image.empty() && package!=readFile(dir/profile.image))){
                    r.status="ARTIFACT_CHANGED";return r;
                }
                if(code || !fs::is_regular_file(result) || fs::file_size(result)==0 || fs::file_size(result)>(1<<20)){
                    r.status="ORACLE_ERROR";r.behavior="error";return r;
                }
                auto value=readFile(result,1<<20);
                if(id==0){
                    if(strict){
                        auto repeat=out/(b.name+"-reference-repeat.stdout");
                        code=call("("+profile.oracle+"\n) >"+quote(repeat));
                        regular(dir,profile.elf);
                        if(!profile.image.empty())regular(dir,profile.image);
                        if(before!=readFile(dir/profile.elf) || (!profile.image.empty() && package!=readFile(dir/profile.image))){
                            r.status="ARTIFACT_CHANGED";return r;
                        }
                        if(code || !fs::is_regular_file(repeat) || fs::file_size(repeat)!=value.size() ||
                           readFile(repeat,1<<20)!=value){
                            r.status="UNSTABLE_REFERENCE";r.behavior="unstable";return r;
                        }
                    }
                    reference[b.name]=value;r.behavior="reference";
                }
                else if(reference.at(b.name)!=value){r.status="BEHAVIOR_CHANGED";r.behavior="mismatch";return r;}
                else r.behavior=mask?"matched":"reference";
            }
            for(auto& sym:profile.required) if(!a.symbols.contains(sym)) {
                r.status="MISSING_SYMBOL"; ofstream(out/r.log,ios::app)<<"\nMissing "<<sym<<"\n"; return r;
            }
            if(!id && hardware && !profile.growth.empty()){
                if(r.flash>b.fl || r.ram>b.rl || r.package>profile.imageLimit){
                    r.status="INVALID_PROBE";r.reason="Relative checks need an in-budget baseline";return r;
                }
                auto before=readFile(dir/profile.elf);
                auto pack=profile.image.empty()?string{}:readFile(dir/profile.image);
                auto intact=[&](){
                    regular(dir,profile.elf);
                    if(!profile.image.empty())regular(dir,profile.image);
                    return before==readFile(dir/profile.elf) && (profile.image.empty() || pack==readFile(dir/profile.image));
                };
                if(call(profile.test)){r.status="TEST_FAILED";return r;}
                if(!intact()){r.status="ARTIFACT_CHANGED";return r;}
                r.status="PASS";measure(r,dir,mask,id);
                if(!intact())r.status="ARTIFACT_CHANGED";
                if(r.status!="PASS")return r;
            }
            if(r.flash>b.fl) r.status="FLASH";
            else if(r.ram>b.rl) r.status="RAM";
            else if(r.package>profile.imageLimit) r.status="PACKAGE";
            else if(strict && id && baselineRam.contains(b.name) && r.ram>baselineRam.at(b.name)){
                r.status="RAM_GROWTH";r.reason="Static RAM increased relative to the baseline";
            }
            else if((recover || percent) && (!baseline.contains(b.name) || r.flash>baseline.at(b.name) ||
                    baseline.at(b.name)-r.flash<goal(b.name))) {
                r.status="RECOVERY";
                r.reason=!id?"Reference measurement":r.flash==baseline.at(b.name)?
                    "Flash span unchanged":r.flash>baseline.at(b.name)?"Flash grew":"Savings below target";
            }
            else {
                auto before=readFile(dir/profile.elf);
                auto package=profile.image.empty()?string{}:readFile(dir/profile.image);
                code=call(profile.test);
                r.status=code==0?"PASS":(code==124 || code==137?"TIMEOUT":"TEST_FAILED");
                regular(dir,profile.elf);
                if(!profile.image.empty()) regular(dir,profile.image);
                if(hardware && r.status=="PASS" && before==readFile(dir/profile.elf) &&
                   (profile.image.empty() || package==readFile(dir/profile.image))) {
                    measure(r,dir,mask,id);
                    regular(dir,profile.elf);
                    if(!profile.image.empty()) regular(dir,profile.image);
                }
                if(before!=readFile(dir/profile.elf) || (!profile.image.empty() && package!=readFile(dir/profile.image)))
                    r.status="ARTIFACT_CHANGED";
            }
        } catch(const exception& e) {
            ofstream(out/r.log,ios::app)<<"\n"<<e.what()<<'\n'; r.status="INVALID_ARTIFACT";r.reason=e.what();
        }
        return r;
    }
    void attempt(unsigned mask,bool confirm=false) {
        Trial t{mask,confirm,{}};
        cout<<(confirm?"confirm ":"trial   ")<<setw(5)<<mask;
        for(auto& b:profile.boards) {
            auto r=evaluate(b,mask,trials.size());
            cout<<"   "<<r.board<<" "<<r.status;
            for(auto& [k,v]:r.metrics)cout<<" "<<k<<"="<<v;
            if(r.behavior!="not run")cout<<" oracle="<<r.behavior;
            if(r.measured) cout<<" "<<r.flash<<"F/"<<r.ram<<"R";
            t.rows.push_back(r);
        }
        cout<<endl;
        trials.push_back(move(t));
    }
    void patch(unsigned mask) {
        auto dir=checkout(mask);
        set<string> paths;
        for(size_t i=0;i<profile.edits.size();++i) if(mask&(1u<<i)) paths.insert(profile.edits[i].path);
        for(auto& p:paths) {
            check(run("git show "+commit+":"+quote(p)+" >"+quote(tmp.root/"before"))==0,"Missing original");
            check(run("diff -u --label a/"+quote(p)+" --label b/"+quote(p)+" "+quote(tmp.root/"before")+" "+
                  quote(dir/p)+" >>"+quote(out/"fit.patch"))==1,"Patch creation failed");
        }
    }
    static string explain(const Result& r){
        if(!r.reason.empty())return r.reason;
        static const map<string,string> reasons={
            {"FLASH","Flash span exceeds budget"},{"RAM","Static RAM span exceeds budget"},
            {"PACKAGE","Packaged image exceeds limit"},{"BUILD_ERROR","Build command failed, see log"},
            {"LINK_OVERFLOW","Linker reported a region overflow"},{"TEST_FAILED","Configured test failed"},
            {"BEHAVIOR_CHANGED","Output differs from baseline"},{"ORACLE_ERROR","Oracle failed or returned empty or oversized output"},
            {"MISSING_SYMBOL","Required symbol missing, see log"},{"TIMEOUT","Command exceeded deadline"},
            {"ARTIFACT_CHANGED","Test or probe modified the measured image"},
            {"INVALID_ARTIFACT","Cannot validate artifact, see log"},{"PASS","Budget and configured checks passed"}};
        return reasons.contains(r.status)?reasons.at(r.status):r.status;
    }
    void report(string status,int win,size_t covered) {
        ostringstream md,j;
        md<<"# Snipfit · "<<status<<"\n\nRevision `"<<commit<<"` · "<<mode<<" search · "<<covered
          <<" of "<<(1u<<profile.edits.size())<<" configurations examined.\n\n"
          <<"| Trial | Mask | Board | Flash B | RAM B | Package B | Result | Log |\n|---|---|---|---:|---:|---:|---|---|\n";
        j<<"{\"schema\":1,\"commit\":"<<json(commit)<<",\"status\":"<<json(status)<<",\"method\":"<<json(mode)
         <<",\"strict\":"<<(strict?"true":"false")<<",\"recover_percent\":"<<percent
         <<",\"smallest\":"<<(smallest?"true":"false")<<",\"examined\":"<<covered<<",\"space\":"<<(1u<<profile.edits.size())<<",\"winner\":"
         <<(win<0?"null":to_string(win))<<",\"recover\":"<<recover<<",\"results\":[";
        bool first=true;
        for(size_t i=0;i<trials.size();++i) {
            auto& t=trials[i];
            for(auto& r:t.rows) {
                string flash=r.measured?to_string(r.flash):"null",ram=r.measured?to_string(r.ram):"null";
                string pack=r.package?to_string(r.package):"null";
                md<<"| "<<i<<(t.confirm?" repeat":"")<<" | "<<t.mask<<" | "<<r.board<<" | "<<flash<<" | "<<ram
                  <<" | "<<pack<<" | "<<r.status<<" | "<<r.log<<" |\n";
                if(!first) j<<',';
                first=false;
                j<<"{\"trial\":"<<i<<",\"mask\":"<<t.mask<<",\"confirm\":"<<(t.confirm?"true":"false")
                 <<",\"board\":"<<json(r.board)<<",\"status\":"<<json(r.status)<<",\"flash\":"<<flash
                 <<",\"ram\":"<<ram<<",\"image\":"<<pack<<",\"image_sha256\":"<<json(r.packageDigest)<<",\"log\":"<<json(r.log)
                 <<",\"device\":"<<json(r.device)<<",\"sha256\":"<<json(r.digest)<<",\"metrics\":{";
                bool sep=false;
                for(auto& [key,v]:r.metrics){
                    if(sep)j<<',';
                    j<<json(key)<<':'<<v;sep=true;
                }
                j<<"},\"trace\":"<<json(r.trace)<<",\"behavior\":"<<json(r.behavior)
                 <<",\"reason\":"<<json(explain(r))<<",\"symbols\":[";
                bool comma=false;
                for(auto& [key,v]:r.deltas){
                    if(comma)j<<',';
                    comma=true;
                    j<<"{\"name\":"<<json(key)<<",\"bytes\":"<<v<<"}";
                }
                j<<"]}";
            }
        }
        j<<"],\"hardware_requested\":"<<(hardware?"true":"false")
          <<",\"automatic\":"<<(automatic?"true":"false")<<",\"candidates\":[";
        for(size_t i=0;i<profile.edits.size();i++){
            auto& e=profile.edits[i];
            if(i)j<<',';
            j<<"{\"bit\":"<<(1u<<i)<<",\"file\":"<<json(e.path)<<",\"line\":"<<e.line
             <<",\"group\":"<<json(e.group)<<",\"reason\":"<<json(e.reason)
             <<",\"selected\":"<<(win>=0&&(win&(1u<<i))?"true":"false")<<"}";
        }
        j<<"],\"complete\":"<<(covered==(1u<<profile.edits.size())?"true":"false")
         <<",\"limits\":{";
        first=true;
        for(auto& [name,v]:profile.limits){
            if(!first)j<<',';
            first=false;j<<json(name)<<':'<<v;
        }
        j<<"},\"samples\":"<<profile.samples<<",\"growth_percent\":{";
        first=true;
        for(auto& [k,v]:profile.growth){if(!first)j<<',';first=false;j<<json(k)<<':'<<v;}
        j<<"},\"confirmed\":[";
        ostringstream review;
        if(win>=0) {
            review<<"Built from "<<commit<<". Checked "<<covered<<" configurations. "
                  <<"The selected build passed the configured tests twice.\n\n"
                  <<"| Board | Flash B | Flash saved B | RAM B | RAM saved B |\n|---|---:|---:|---:|---:|\n";
            for(size_t i=0;i<profile.boards.size();i++) {
                auto& base=trials.front().rows[i];auto& last=trials.back().rows[i];
                auto delta=[&](U a,U b){return base.measured?to_string(int64_t(a)-int64_t(b)):"null";};
                auto df=delta(base.flash,last.flash),dr=delta(base.ram,last.ram);
                if(i)j<<',';
                j<<"{\"board\":"<<json(last.board)<<",\"flash\":"<<last.flash<<",\"ram\":"<<last.ram
                 <<",\"target_bytes\":"<<goal(last.board)<<",\"flash_saved\":"<<df<<",\"ram_saved\":"<<dr<<'}';
                review<<"| "<<last.board<<" | "<<last.flash<<" | "<<df<<" | "<<last.ram<<" | "<<dr<<" |\n";
                cout<<last.board<<" saved "<<df<<" flash bytes and "<<dr<<" static RAM bytes\n";
            }
            review<<"\n"<<(hardware?"The configured measurement adapter returned in-limit readings. Check the lab records.":
                "No device measurements were required.")<<" Review on-target timing, stack and behavior before release.\n";
            writeFile(out/"review.md",review.str());
            md<<'\n'<<review.str();
        }
        j<<"],\"notes\":[";
        first=true;
        md<<"\n## Diagnosis\n\n";
        for(auto& n:notes){
            if(!first)j<<',';
            first=false;j<<json(n);md<<"- "<<n<<'\n';
        }
        j<<"]}\n";
        if(strict)md<<"- Strict mode required repeated baseline output and no static RAM growth.\n";
        for(auto& b:profile.boards)if(percent && baseline.contains(b.name))
            md<<"- "<<b.name<<" target: "<<percent<<"% ("<<goal(b.name)<<" bytes minimum).\n";
        if(covered<(1u<<profile.edits.size()))md<<"- Search stopped before all combinations were tried.\n";
        for(auto& r:trials.front().rows)if(!r.trace.empty())md<<"- "<<r.board<<" baseline: `"<<r.trace<<"`\n";
        map<string,int> counts;
        for(auto& t:trials)for(auto& r:t.rows)++counts[explain(r)+" (oracle "+r.behavior+")"];
        for(auto& [k,n]:counts)md<<"- "<<n<<" × "<<k<<"\n";
        md<<"\n### Largest baseline symbols and confirmed changes (bytes)\n\n"
          <<"Aliases may overlap. Missing or renamed symbols do not prove savings.\n\n";
        for(auto& t:trials)if(!t.mask || t.confirm)for(auto& r:t.rows){
            md<<"- "<<r.board<<(t.confirm?" changes":" baseline");
            if(r.deltas.empty())md<<" · no sized symbols or no changes";
            for(auto& [k,v]:r.deltas)md<<" · `"<<(safeName(k)?k:"(see JSON)")<<"` "<<v;
            md<<'\n';
        }
        if(hardware){
            md<<"\n## Adapter readings\n\nMaximum over "<<profile.samples<<" sample(s) per passing measurement.\n\n";
            for(size_t i=0;i<trials.size();++i)for(auto& r:trials[i].rows)
                for(auto& [k,v]:r.metrics) md<<"- Trial "<<i<<" / "<<r.board<<" / "<<r.device
                    <<" / "<<k<<" = "<<v<<" (max "<<profile.limits.at(k)<<")\n";
        }
        md<<"\n## Change key\n\n";
        for(size_t i=0;i<profile.edits.size();++i) {
            auto& e=profile.edits[i];
            md<<"- Bit value "<<(1u<<i)<<", "<<e.group<<", `"<<e.path<<"`";
            if(e.line)md<<" line "<<e.line;
            md<<" · "<<e.reason;
            if(win>=0 && (win&(1u<<i))) md<<" (selected)";
            md<<'\n';
        }
        md<<"\nOnly PASS rows ran a successful test with an in-budget image. Review timing, stack, power and hardware behavior separately.\n";
        writeFile(out/"report.json",j.str()); writeFile(out/"summary.md",md.str());
    }
    // First try architecture and size options together, then measure each knob.
    // Explore one-bit neighbours of the best viable masks, including removals.
    unsigned guidedNext(const set<unsigned>& tried) const {
        const unsigned end=1u<<profile.edits.size();
        auto allowed=[&](unsigned m){return m && !tried.contains(m);};
        unsigned seed=0,size=0,oz=0;
        for(size_t i=0;i<profile.edits.size();++i){
            auto& g=profile.edits[i].group;
            if(g=="size")size=1u<<i;
            if(g=="oz")oz=1u<<i;
            if(g=="size"||g=="prologues"||g=="relax"||g=="lto")seed|=1u<<i;
        }
        if(allowed(seed))return seed;
        for(unsigned i=1;i<end;i<<=1)if(allowed(i))return i;
        vector<pair<U,unsigned>> ranked;
        unsigned helpful=0;
        for(auto& t:trials){
            if(!all_of(t.rows.begin(),t.rows.end(),[](auto& r){return r.status=="PASS" || r.status=="RECOVERY";}))continue;
            auto bytes=t.rank().second;
            if(popcount(t.mask)==1 && bytes<trials.front().rank().second)helpful|=t.mask;
            ranked.emplace_back(bytes,t.mask);
        }
        auto compatible=[&](unsigned m){return allowed(m) && !((m&size)&&(m&oz));};
        if(compatible(helpful))return helpful;
        sort(ranked.begin(),ranked.end());
        for(auto [_,m]:ranked)for(unsigned bit=1;bit<end;bit<<=1)
            if(compatible(m^bit))return m^bit;
        for(unsigned m=1;m<end;++m)if(compatible(m))return m;
        return 0;
    }
    int solve(bool execute,string profileFile) {
        bool tune=!profile.driver.empty();
        check(profile.growth.empty() || recover || percent,"Relative probe checks require a recovery goal");
        check(!strict || (!profile.oracle.empty() && (recover || percent)),"Strict recovery needs an oracle and a recovery goal");
        check(mode!="guided" || (tune && (recover || percent)),"Guided search needs tune and a recovery goal");
        if(tune)cout<<"Trace "<<profile.driver<<" on a clean build. Recipes are generated after measurement.\n";
        if(automatic && !tune) {
            snapshot(false);
            const auto count=profile.edits.size();
            suggest(profile,checkout(0));
            cout<<"Discovered "<<profile.edits.size()-count<<" candidate edits on "<<commit.substr(0,10)<<"\n";
            if(profile.edits.size()==16)cout<<"Candidate limit reached. Narrow scan paths for more coverage.\n";
            for(size_t i=count;i<profile.edits.size();i++) {
                auto& e=profile.edits[i];
                cout<<e.path<<":"<<e.line<<"  "<<e.from<<" -> "<<e.to<<"  ("<<e.reason<<")\n";
            }
            if(execute && profile.edits.empty() && (recover || percent))
                throw runtime_error("No candidates. Add scan FILE or declare approved changes in your profile.");
        }
        if(profile.boards.empty()){
            check(automatic && !execute,"A profile is required for builds");
            cout<<"Scan only. Create a board profile with snipfit init.\n";
            return 0;
        }
        auto plan=profile.plan(mode);
        check(profile.boards.size()*cap<=65536, "Reduce the per-board search cap");
        if(!prBase.empty())check(execute && safeName(prBase),"--draft-pr BASE requires execution and a simple base branch");
        if(!profile.probe.empty())cout<<"Lab adapter: "<<profile.probe<<" (requires --hardware)\n";
        if(!execute) {
            cout<<"Preview only. Trust the profile and HEAD before using --run.\n"
                <<"Build: "<<profile.build<<"\nTest: "<<profile.test<<"\n";
            for(auto& b:profile.boards) cout<<b.name<<" FLASH "<<b.fl<<" RAM "<<b.rl<<'\n';
            for(size_t i=0;i<profile.edits.size();++i) {
                auto& e=profile.edits[i]; if(e.line)continue; cout<<(1u<<i)<<" "<<e.group<<" "<<e.path<<"  "<<e.from<<" -> "<<e.to<<'\n';
            }
            if(!profile.oracle.empty())cout<<"Oracle: "<<profile.oracle<<'\n';
            if(tune){cout<<"No compiler or oracle runs during preview. Run recover to measure active flags.\n";return 0;}
            cout<<"Masks:";
            for(size_t i=0;i<min<size_t>(plan.size(),cap);++i) cout<<" "<<plan[i];
            cout<<" + clean confirmation of a fitting choice\n"; return 0;
        }
        check(hardware==!profile.probe.empty(),"Lab profiles require explicit --hardware and a probe with limits");
        if(!automatic || tune)snapshot();
        else createOutput();
        writeFile(out/"profile.txt",readFile(profileFile));
        int best=-1;
        if(tune){
            attempt(0);
            if(traces.size()!=profile.boards.size() || baseline.size()!=profile.boards.size() ||
               any_of(trials.front().rows.begin(),trials.front().rows.end(),[](auto& r){
                   return r.status!="RECOVERY" && r.status!="PASS" && r.status!="FLASH" && r.status!="RAM" && r.status!="PACKAGE";
               })){
                report("INCOMPLETE",-1,1);throw runtime_error("Tuning requires a clean, traced baseline and valid reference.");
            }
            addRecipes(profile,traces,checkout(0),symbols,notes,mode=="guided");
            plan=profile.plan(mode);
            if(trials.front().passes())best=0;
            for(size_t i=0;i<profile.edits.size();++i)cout<<"Bit "<<(1u<<i)<<" "<<profile.edits[i].reason<<'\n';
        }
        set<unsigned> tried;
        for(unsigned m:plan) {
            if(!m && tune)continue;
            if(trials.size()>=cap || (best==0 && !smallest)) break;
            if(mode=="guided"){
                m=guidedNext(tried);
                if(!m)break;
                tried.insert(m);
            }
            attempt(m);
            if(!m && !profile.growth.empty() && (labBaseline.size()!=profile.boards.size() ||
                any_of(trials.front().rows.begin(),trials.front().rows.end(),[](auto& r){return r.status!="RECOVERY";}))){
                report("INCOMPLETE",-1,1);throw runtime_error("No valid hardware reference.");
            }
            if(!m && !profile.oracle.empty() && reference.size()!=profile.boards.size()){
                report("INCOMPLETE",-1,1);throw runtime_error("No valid baseline oracle output.");
            }
            if(!m && (recover || percent) && baseline.size()!=profile.boards.size()) {
                report("INCOMPLETE",-1,trials.size());
                throw runtime_error("Recovery needs a measurable baseline on every board. Use absolute board limits.");
            }
            auto rank=[&](const Trial& t){
                auto [count,bytes]=t.rank();
                return smallest?pair<U,U>{bytes,U(count)}:pair<U,U>{U(count),bytes};
            };
            if(trials.back().passes() && (best<0 || rank(trials.back())<rank(trials[best])))
                best=int(trials.size()-1);
        }
        size_t covered=trials.size();
        if(best<0) {
            bool incomplete=false;
            for(auto& t:trials) for(auto& r:t.rows)
                if(set<string>{"TIMEOUT","TRACE_INCOMPLETE","ORACLE_ERROR","ARTIFACT_CHANGED","INVALID_ARTIFACT","BUILD_ERROR","INVALID_PROBE","PROBE_FAILED"}.contains(r.status)) incomplete=true;
            string status=incomplete?"INCOMPLETE":"NO_FIT_FOUND";
            report(status,-1,covered);
            cout<<status<<" in "<<covered<<" trials\n"; return incomplete?3:1;
        }
        unsigned win=trials[best].mask;
        attempt(win,true);
        if(trials.back().rows!=trials[best].rows) {
            notes.push_back("Clean repeat differed in size, status, driver flags, device, behavior, or packaged image digest. Check build timestamps and generated metadata.");
            report("UNSTABLE",-1,covered); cout<<"UNSTABLE\n"; return 3;
        }
        if(win){
            patch(win);
            check(run("git apply --check "+quote(out/"fit.patch"))==0,
                  "Patch does not apply to this checkout. Check Git export attributes.");
        }
        report("FIT",int(win),covered);
        if(win && !prBase.empty()) draftPR();
        cout<<"FIT  mask "<<win<<(win?"  Review fit.patch":"  No changes required")<<"\n";
        return 0;
    }
};
}
