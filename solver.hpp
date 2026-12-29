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
};
struct Profile {
    string build,test,elf,image;
    vector<Board> boards;
    vector<Edit> edits;
    set<string> required,scan;
    string probe;
    map<string,U> limits;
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
            if(k!="board" && k!="change" && k!="require" && k!="scan" && k!="limit")
                check(unique.insert(k).second,"Duplicate key "+k);
            istringstream fields(v);
            string extra;
            if(k=="build") build=v;
            else if(k=="test") test=v;
            else if(k=="scan") scan.insert(pathName(v));
            else if(k=="probe") probe=v;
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
    string device="",digest="";
    map<string,U> metrics={};
    bool operator==(const Result& b) const {
        return device==b.device && board==b.board && status==b.status && flash==b.flash && ram==b.ram && package==b.package;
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
    map<string,U> baseline;
    bool hardware=false,automatic=false;
    string prBase;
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
            for(auto e:edits){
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
            writeFile(dir/path,data);
        }
        return dir;
    }
    Result evaluate(const Board& b,unsigned mask,size_t id) {
        auto dir=checkout(mask);
        Result r{b.name,"BUILD_ERROR",to_string(id)+"-"+b.name+".log"};
        string log=quote(out/r.log);
        auto call=[&](string cmd){
            return run("cd "+quote(dir)+" && SNIP_BOARD="+quote(b.name)+" timeout -k 3 "+
                       to_string(profile.seconds)+" sh -ec "+quote(cmd)+" >>"+log+" 2>&1");
        };
        check(!fs::exists(dir/profile.elf) && (profile.image.empty() || !fs::exists(dir/profile.image)),
              "Output artifacts must not be tracked");
        int code=call(profile.build);
        if(code) {
            string msg=readFile(out/r.log,128<<20);
            if(code==124 || code==137) r.status="TIMEOUT";
            else if(msg.find("overflowed by")!=string::npos || msg.find("will not fit in region")!=string::npos) r.status="LINK_OVERFLOW";
            return r;
        }
        try {
            regular(dir,profile.elf);
            Image a(dir/profile.elf);
            r.flash=a.flash.span(b.fo); r.ram=a.ram.span(b.ro);
            r.measured=true;
            if(!profile.image.empty()) {
                regular(dir,profile.image);
                r.package=fs::file_size(dir/profile.image);
                check(r.package>0,"Empty package");
            }
            for(auto& n:a.notes) if(n!="No usable symbols") throw runtime_error(n);
            if(id==0) baseline[b.name]=r.flash;
            for(auto& sym:profile.required) if(!a.symbols.contains(sym)) {
                r.status="MISSING_SYMBOL"; ofstream(out/r.log,ios::app)<<"\nMissing "<<sym<<"\n"; return r;
            }
            if(r.flash>b.fl) r.status="FLASH";
            else if(r.ram>b.rl) r.status="RAM";
            else if(r.package>profile.imageLimit) r.status="PACKAGE";
            else if(recover && (!baseline.contains(b.name) || add(r.flash,recover)>baseline.at(b.name))) r.status="RECOVERY";
            else {
                auto before=readFile(dir/profile.elf);
                auto package=profile.image.empty()?string{}:readFile(dir/profile.image);
                code=call(profile.test);
                r.status=code==0?"PASS":(code==124 || code==137?"TIMEOUT":"TEST_FAILED");
                regular(dir,profile.elf);
                if(!profile.image.empty()) regular(dir,profile.image);
                if(hardware && r.status=="PASS" && before==readFile(dir/profile.elf)) {
                    measure(r,dir,mask,id);
                    regular(dir,profile.elf);
                    if(!profile.image.empty()) regular(dir,profile.image);
                }
                if(before!=readFile(dir/profile.elf) || (!profile.image.empty() && package!=readFile(dir/profile.image)))
                    r.status="ARTIFACT_CHANGED";
            }
        } catch(const exception& e) {
            ofstream(out/r.log,ios::app)<<"\n"<<e.what()<<'\n'; r.status="INVALID_ARTIFACT";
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
    void report(string status,int win,size_t covered) {
        ostringstream md,j;
        md<<"# Snipfit · "<<status<<"\n\nRevision `"<<commit<<"` · "<<mode<<" search · "<<covered
          <<" of "<<(1u<<profile.edits.size())<<" configurations examined.\n\n"
          <<"| Trial | Mask | Board | Flash B | RAM B | Package B | Result | Log |\n|---|---|---|---:|---:|---:|---|---|\n";
        j<<"{\"schema\":1,\"commit\":"<<json(commit)<<",\"status\":"<<json(status)<<",\"method\":"<<json(mode)
         <<",\"examined\":"<<covered<<",\"space\":"<<(1u<<profile.edits.size())<<",\"winner\":"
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
                 <<",\"ram\":"<<ram<<",\"image\":"<<pack<<",\"log\":"<<json(r.log)
                 <<",\"device\":"<<json(r.device)<<",\"sha256\":"<<json(r.digest)<<",\"metrics\":{";
                bool sep=false;
                for(auto& [key,v]:r.metrics){
                    if(sep)j<<',';
                    j<<json(key)<<':'<<v;sep=true;
                }
                j<<"}}";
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
                 <<",\"flash_saved\":"<<df<<",\"ram_saved\":"<<dr<<'}';
                review<<"| "<<last.board<<" | "<<last.flash<<" | "<<df<<" | "<<last.ram<<" | "<<dr<<" |\n";
                cout<<last.board<<" saved "<<df<<" flash bytes and "<<dr<<" static RAM bytes\n";
            }
            review<<"\n"<<(hardware?"The configured measurement adapter returned in-limit readings. Check the lab records.":
                "No device measurements were required.")<<" Review on-target timing, stack and behavior before release.\n";
            writeFile(out/"review.md",review.str());
            md<<'\n'<<review.str();
        }
        j<<"]}\n";
        if(hardware){
            md<<"\n## Adapter readings\n\n";
            for(size_t i=0;i<trials.size();++i)for(auto& r:trials[i].rows)
                for(auto& [k,v]:r.metrics) md<<"- Trial "<<i<<" / "<<r.board<<" / "<<r.device
                    <<" / "<<k<<" = "<<v<<" (max "<<profile.limits.at(k)<<")\n";
        }
        md<<"\n## Change key\n\n";
        for(size_t i=0;i<profile.edits.size();++i) {
            auto& e=profile.edits[i];
            md<<"- Bit value "<<(1u<<i)<<", "<<e.group<<", `"<<e.path<<"`";
            if(e.line)md<<" line "<<e.line<<" · "<<e.reason;
            if(win>=0 && (win&(1u<<i))) md<<" (selected)";
            md<<'\n';
        }
        md<<"\nOnly PASS rows ran a successful test with an in-budget image. Review timing, stack, power and hardware behavior separately.\n";
        writeFile(out/"report.json",j.str()); writeFile(out/"summary.md",md.str());
    }
    int solve(bool execute,string profileFile) {
        if(automatic) {
            snapshot(false);
            const auto count=profile.edits.size();
            suggest(profile,checkout(0));
            cout<<"Discovered "<<profile.edits.size()-count<<" candidate edits on "<<commit.substr(0,10)<<"\n";
            if(profile.edits.size()==16)cout<<"Candidate limit reached. Narrow scan paths for more coverage.\n";
            for(size_t i=count;i<profile.edits.size();i++) {
                auto& e=profile.edits[i];
                cout<<e.path<<":"<<e.line<<"  "<<e.from<<" -> "<<e.to<<"  ("<<e.reason<<")\n";
            }
            if(execute && profile.edits.empty() && recover)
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
            cout<<"Masks:";
            for(size_t i=0;i<min<size_t>(plan.size(),cap);++i) cout<<" "<<plan[i];
            cout<<" + clean confirmation of a fitting choice\n"; return 0;
        }
        check(hardware==!profile.probe.empty(),"Lab profiles require explicit --hardware and a probe with limits");
        if(!automatic)snapshot();
        else createOutput();
        writeFile(out/"profile.txt",readFile(profileFile));
        int best=-1;
        for(unsigned m:plan) {
            if(trials.size()>=cap || (best==0)) break;
            attempt(m);
            if(!m && recover && baseline.size()!=profile.boards.size()) {
                report("INCOMPLETE",-1,trials.size());
                throw runtime_error("Recovery needs a measurable baseline on every board. Use absolute board limits.");
            }
            if(trials.back().passes() && (best<0 || trials.back().rank()<trials[best].rank()))
                best=int(trials.size()-1);
        }
        size_t covered=trials.size();
        if(best<0) {
            bool incomplete=false;
            for(auto& t:trials) for(auto& r:t.rows)
                if(set<string>{"TIMEOUT","ARTIFACT_CHANGED","INVALID_ARTIFACT","BUILD_ERROR","INVALID_PROBE","PROBE_FAILED"}.contains(r.status)) incomplete=true;
            string status=incomplete?"INCOMPLETE":"NO_FIT_FOUND";
            report(status,-1,covered);
            cout<<status<<" in "<<covered<<" trials\n"; return incomplete?3:1;
        }
        unsigned win=trials[best].mask;
        attempt(win,true);
        if(trials.back().rows!=trials[best].rows) {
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
