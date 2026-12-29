// SPDX-License-Identifier: Apache-2.0
#pragma once
// Included in namespace sf after Profile. Matches tracked text, never runs a
// compiler to decide which edits to propose. Only explicit scans inspect code.
inline bool flagFile(const fs::path& p) {
    auto f=p.filename().string();
    return f=="Makefile" || f=="GNUmakefile" || f=="CMakeLists.txt" ||
        f=="platformio.ini" || f=="prj.conf" || f=="sdkconfig.defaults" ||
        p.extension()==".mk" || p.extension()==".cmake";
}
inline void suggest(Profile& profile,const fs::path& root) {
    vector<string> files(profile.scan.begin(),profile.scan.end());
    if(files.empty()) {
        for(auto it=fs::recursive_directory_iterator(root);it!=fs::recursive_directory_iterator();++it) {
            auto p=it->path(); auto leaf=p.filename().string();
            if(leaf.starts_with(".") || leaf=="vendor" || leaf=="third_party" || leaf=="node_modules"
               || leaf=="build" || leaf=="external" || it.depth()>10) {
                it.disable_recursion_pending(); continue;
            }
            if(it->is_symlink() || !it->is_regular_file() || !flagFile(p)) continue;
            auto rel=p.lexically_relative(root).string();
            try { pathName(rel); } catch(const runtime_error&) { continue; }
            files.push_back(rel);
        }
        sort(files.begin(),files.end(),[](auto& a,auto& b){return pair{count(a.begin(),a.end(),'/'),a} <
                                                                   pair{count(b.begin(),b.end(),'/'),b};});
    }
    U total=0;
    for(auto& file:files) {
        if(profile.edits.size()>=16) break;
        regular(root,file);
        auto len=fs::file_size(root/file);
        check(len<=(2u<<20) && (total+=len)<=(32u<<20),"Discovery limit. Narrow the scan with scan FILE.");
        auto raw=readFile(root/file,2u<<20);
        check(raw.find('\0')==string::npos,"Expected text in "+file);
        bool code=!flagFile(file) && !file.ends_with(".sh") && !file.ends_with(".conf");
        if(code) check(file.ends_with(".h") || file.ends_with(".c") || file.ends_with(".cpp") ||
                       file.ends_with(".hpp"),"Unsupported scan file "+file);
        size_t offset=0; unsigned lineNo=0;
        istringstream lines(raw); string line;
        while(getline(lines,line)) {
            size_t start=offset; offset+=line.size()+1; ++lineNo;
            auto s=trim(line);
            if(s.empty() || s.size()>4096 || s.starts_with("//")) continue;
            auto offer=[&](string from,string to,string group,string why){
                if(profile.edits.size()>=16) return;
                auto pos=line.find(from);
                if(pos==string::npos || line.find(from,pos+1)!=string::npos) return;
                size_t index=start+pos;
                for(auto& e:profile.edits) if(e.path==file) {
                    auto previous=e.offset==string::npos?raw.find(e.from):e.offset;
                    if(previous!=string::npos && index<previous+e.from.size() && previous<index+from.size()) return;
                }
                profile.edits.push_back({group,file,from,to,index,lineNo,why});
            };
            if(code) {
                // Activate already-present alternatives only in explicitly listed files.
                istringstream tokens(s); string directive,symbol,value,tail;
                tokens>>directive>>symbol>>value;
                if(directive=="#define" && value=="0" && !(tokens>>tail) &&
                   safeName(symbol) && (symbol.ends_with("_TINY") || symbol.ends_with("_COMPACT")) &&
                   symbol.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==string::npos)
                    offer(s,s.substr(0,s.size()-1)+"1","compact","Try the existing compact implementation");
                continue;
            }
            if(s[0]=='#' || s[0]==';') continue;
            if(file.ends_with(".conf") || file.ends_with("sdkconfig.defaults")) {
                if(s=="CONFIG_SPEED_OPTIMIZATIONS=y" && raw.find("CONFIG_SIZE_OPTIMIZATIONS=")==string::npos)
                    offer(s,"CONFIG_SIZE_OPTIMIZATIONS=y","size","Ask Zephyr to optimize for size");
                if(s=="CONFIG_LTO=n") offer(s,"CONFIG_LTO=y","lto","Try link-time optimization");
                if(s=="CONFIG_COMPILER_OPTIMIZATION_PERF=y" && raw.find("CONFIG_COMPILER_OPTIMIZATION_SIZE=")==string::npos)
                    offer(s,"CONFIG_COMPILER_OPTIMIZATION_SIZE=y","size","Select ESP-IDF size optimization");
                continue;
            }
            auto comment=s.find('#');
            if(comment!=string::npos)s.resize(comment);
            auto has=[&](string key){return s.find(key)!=string::npos;};
            // Use driver-level options only in explicit, simple assignments.
            if(has("LDFLAGS") && !has("gc-sections") && !has(" -r ") &&
               (s.starts_with("LDFLAGS = ") || s.starts_with("LDFLAGS += ")) && has("-Wl,")) {
                string prefix=s.substr(0,s.find('=')+1);
                offer(prefix,prefix+" -Wl,--gc-sections","size","Try dropping unreferenced input sections");
                continue;
            }
            if(file.ends_with("CMakeLists.txt") || file.ends_with(".cmake")){
                auto release=string("set(CMAKE_BUILD_TYPE Release)");
                if(s==release)offer(release,"set(CMAKE_BUILD_TYPE MinSizeRel)","size","Try CMake MinSizeRel");
            }
            bool flags=has("CFLAGS") || has("CXXFLAGS") || has("COPT") || has("COMPILE") || has("FLAGS") ||
                has("flags=") || has("gcc ") || has("g++ ") || has("clang ") || has("clang++ ") ||
                has("build_flags") || has("compile_options(");
            if(!flags || has("LDFLAGS") || has("echo "))continue;
            string opt;
            for(auto key:{"-O0","-O1","-O2","-O3","-Og","-Os","-Oz","-Ofast"}) {
                auto at=s.find(key);
                if(at==string::npos)continue;
                auto after=at+strlen(key);
                if((at && string(" \t=\"'(").find(s[at-1])==string::npos) ||
                   (after<s.size() && string(" \t\"')").find(s[after])==string::npos))continue;
                if(!opt.empty()){opt.clear();break;}
                opt=key;
            }
            if(opt.empty())continue;
            // Combine size mode and section splitting as a single compiler recipe.
            string next=(opt=="-Oz"?"-Oz":"-Os");
            if(!has("-ffunction-sections") && !has("-fno-function-sections"))next+=" -ffunction-sections";
            if(!has("-fdata-sections") && !has("-fno-data-sections"))next+=" -fdata-sections";
            if(next!=opt)offer(opt,next,"size","Try a size-oriented compiler configuration");
            auto avr=s.find("avr-gcc ");
            if(avr!=string::npos && (avr==0 || s[avr-1]==' ' || s[avr-1]=='=')
               && !has("-mcall-prologues") && !has("-mno-call-prologues"))
                offer("avr-gcc ","avr-gcc -mcall-prologues ","avr","Share AVR function prologues");
            if(has("-ffunction-sections") && !has("-flto") && !has("-fno-lto"))
                offer("-ffunction-sections","-ffunction-sections -flto","lto","Try link-time optimization");
            if((has("-flto ") || s.ends_with("-flto")) && has("avr-gcc ") && !has("-mrelax") && !has("-mno-relax") && !has("-flto="))
                offer("-flto","-flto -mrelax","relax","Allow short AVR calls at link time");
        }
    }
}
