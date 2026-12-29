// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "solver.hpp"
#include <fcntl.h>

namespace sf {
inline vector<string> discover(const fs::path& base) {
    vector<string> paths;
    error_code ec;
    fs::recursive_directory_iterator it(base,fs::directory_options::skip_permission_denied,ec);
    size_t walked=0;
    while(!ec && it!=fs::recursive_directory_iterator()) {
        check(++walked<=50000,"Large tree. Pass a build directory or an ELF explicitly.");
        auto p=it->path();
        auto leaf=p.filename().string();
        if(it.depth()>=6 || leaf.starts_with(".") || leaf=="node_modules" || leaf=="vendor")
            it.disable_recursion_pending();
        if(!it->is_symlink(ec) && it->is_regular_file(ec) && p.extension()==".elf")
            paths.push_back(p.lexically_normal().string());
        it.increment(ec);
    }
    check(!ec,"Can't scan "+base.string());
    sort(paths.begin(),paths.end());
    return paths;
}
inline string selectElf(const fs::path& path) {
    auto files=discover(path);
    if(files.size()==1) return files.front();
    if(files.empty()) throw runtime_error("No .elf found. Build first, pass a file, or try 'snipfit demo'.");
    cerr<<"Choose a build:\n";
    for(size_t i=0;i<min<size_t>(files.size(),12);++i) cerr<<"  snipfit "<<quote(files[i])<<'\n';
    throw runtime_error("Multiple firmware images found.");
}
inline string chooseProfile() {
    if(fs::is_regular_file("snipfit.fit")) return "snipfit.fit";
    vector<string> v;
    for(auto& e:fs::directory_iterator("."))
        if(e.path().extension()==".fit" && e.is_regular_file()) v.push_back(e.path().filename().string());
    if(v.empty()) throw runtime_error("Use 'snipfit init' to create a profile.");
    check(v.size()==1,"Multiple profiles. Select one with 'snipfit fit FILE.fit' or name the default snipfit.fit.");
    return v[0];
}
inline string prompt(string title,string suggest="") {
    cout<<title;
    if(!suggest.empty()) cout<<" ["<<suggest<<"]";
    cout<<"> "<<flush;
    string line;
    check(bool(getline(cin,line)),"Setup cancelled");
    line=trim(line);
    return line.empty()?suggest:line;
}
inline string addr(U n) {
    ostringstream ss; ss<<"0x"<<hex<<n; return ss.str();
}
inline int initProfile() {
    check(!fs::exists("snipfit.fit"),"snipfit.fit exists. Run 'snipfit fit' for a preview.");
    auto v=discover(".");
    string file=pathName(prompt("Built ELF path",v.size()==1?v[0]:""));
    Image img(file);
    img.show();
    cout<<"Confirm link origins and enter product limits, e.g. 256KiB. Observed spans are not limits.\n";
    auto fo=prompt("Flash origin",addr(img.flash.first()));
    auto fl=prompt("Flash budget");
    auto ro=prompt("RAM origin",img.ram.intervals.empty()?"":addr(img.ram.first()));
    auto rl=prompt("RAM budget");
    auto build=prompt("Clean build command",fs::exists("Makefile")?"make":fs::exists("CMakeLists.txt")?
                      "cmake -S . -B build && cmake --build build":"");
    auto test=prompt("Test command");
    check(!test.empty() && !build.empty(),"Build and test commands are required.");
    ostringstream content;
    content<<"board default "<<fo<<" "<<fl<<" "<<ro<<" "<<rl<<"\nelf "<<file
           <<"\nbuild "<<build<<"\ntest "<<test<<"\n";
    for(unsigned i=0;i<16;++i) {
        string p=prompt("File to change (Enter to finish)");
        if(p.empty()) break;
        pathName(p);
        string group=prompt("Group shared edits by name","edit"+to_string(i+1));
        auto from=prompt("Exact original text");
        auto to=prompt("Allowed alternative");
        auto data=readFile(p,16<<20);
        auto match=data.find(from);
        check(!from.empty() && from.find('|')==string::npos && match!=string::npos &&
              data.find(from,match+1)==string::npos,"Original must match exactly once and contain no |");
        content<<"change "<<group<<" "<<p<<" | "<<from<<" | "<<to<<"\n";
    }
    Temp temp;
    auto candidate=temp.root/"draft.fit";
    writeFile(candidate,content.str());
    Profile verified(candidate);
    int fd=open("snipfit.fit",O_WRONLY|O_CREAT|O_EXCL,0644);
    check(fd>=0,"Cannot create snipfit.fit");
    auto data=content.str();
    auto bytes=write(fd,data.data(),data.size());
    int rc=close(fd);
    check(bytes==ssize_t(data.size()) && rc==0,"Write failed. Check snipfit.fit before use.");
    cout<<"Created snipfit.fit for "<<verified.edits.size()<<" permitted edits.\n"
        <<"Review with snipfit fit. Run with snipfit run from your clean Git root.\n";
    return 0;
}

inline int demo() {
    Temp tmp;
    auto before=fs::current_path();
    auto dir=tmp.root/"fixture";
    fs::create_directory(dir);
    // These files are bundled at build time. Never execute a local project as a demo.
    const pair<const char*,const char*> inputs[]={
#include "fixture.inc"
    };
    for(auto& [name,data]:inputs) writeFile(dir/name,data);
    fs::current_path(dir);
    struct Restore {fs::path p; ~Restore(){error_code e; fs::current_path(p,e);}} restore{before};
    for(auto name:{"GIT_DIR","GIT_WORK_TREE","GIT_INDEX_FILE","GIT_COMMON_DIR","GIT_OBJECT_DIRECTORY"})
        unsetenv(name);
    check(run("git -c init.templateDir= init -q && git add . && git -c core.hooksPath=/dev/null -c user.name=Snipfit -c user.email=demo@example.invalid -c commit.gpgsign=false commit -qm fixture")==0,"Demo needs Git.");
    cout<<"Building two bundled virtual boards in a disposable Git repository.\n";
    Solver solver(Profile("demo.fit"),"group",8,0);
    int status=solver.solve(true,"demo.fit");
    if(status==0) {
        for(auto& r:solver.trials.back().rows) {
            cout<<r.board<<"  flash "<<solver.baseline.at(r.board)<<" -> "<<r.flash
                <<" B, RAM "<<r.ram<<" B\n";
        }
        cout<<"Both checksum callers must switch to drop the table. Only a smaller queue also fits Plus.\n"
            <<"Host tests passed. Demo files are temporary. Try 'snipfit build/' on your own firmware.\n";
    } else {
        cout<<"Demo needs x86-64 Linux with GNU g++, binutils and coreutils.\n";
        for(auto& r:solver.trials.front().rows) cout<<readFile(solver.out/r.log).substr(0,1000);
    }
    return status;
}
inline void simplify(vector<string>& a) {
    if(a.empty()) {
        if(fs::exists("snipfit.fit")) a={"fit"};
        else a={"inspect","."};
    }
    if(a[0]=="run") { a[0]="fit"; a.push_back("--run"); }
    if(a[0]=="fit" && (a.size()==1 || a[1].starts_with("-"))) a.insert(a.begin()+1,chooseProfile());
    if(a[0]=="check" && a.size()==6) a.push_back("--text");
    if(a[0]=="inspect" && a.size()==1) a.push_back(".");
    if(a.size()==1 && (a[0].ends_with(".elf") || fs::is_directory(a[0]))) a.insert(a.begin(),"inspect");
    if(a.size()==2 && a[0]=="inspect" && fs::is_directory(a[1])) a[1]=selectElf(a[1]);
    if(a.size()==2 && a[0].ends_with(".elf") && a[1].ends_with(".elf")) a.insert(a.begin(),"diff");
}
}
