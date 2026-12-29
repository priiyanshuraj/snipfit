// SPDX-License-Identifier: Apache-2.0
#pragma once
// Included in namespace sf. Record argv, never re-evaluate a command from a log.
struct Trace {
    unsigned compile=0,link=0,direct=0;
    map<string,unsigned> cc,ld;
    bool complete() const {return compile && link;}
    static bool relevant(const string& s) {
        return s.starts_with("-fno-") || s.starts_with("-O") || s.starts_with("-flto") || s=="-fno-lto" ||
               s.ends_with("-sections") || s.starts_with("-finline") ||
               s.starts_with("-fno-inline") || s=="-mrelax" || s=="-mno-relax" ||
               s=="-mcall-prologues" || s=="-mno-call-prologues" ||
               s=="-fno-tree-loop-optimize" || s=="-fno-guess-branch-probability";
    }
    static string prepare(const fs::path& dir,const string& driver) {
        fs::remove_all(dir);fs::create_directories(dir/"calls");
        // A shell shim preserves argv including spaces. Each process has its own file.
        auto shim=[&](string tool){
        writeFile(dir/tool,"#!/bin/sh\nset -eu\n"
            "f=$(mktemp "+quote(dir/"calls"/(tool+".XXXXXXXX"))+")\n"
            "printf '%s\\0' \"$@\" >\"$f\"\n"
            "PATH=\"$SNIPFIT_ORIGINAL_PATH\"\nexport PATH\nexec "+quote(tool)+" \"$@\"\n");
        fs::permissions(dir/tool,fs::perms::owner_exec,fs::perm_options::add);
        };
        shim(driver);
        shim(driver.substr(0,driver.size()-3)+"ld");
        return "SNIPFIT_ORIGINAL_PATH=\"$PATH\" PATH="+quote(dir)+":\"$PATH\" ";
    }
    void read(const fs::path& dir) {
        size_t count=0;
        for(auto& file:fs::directory_iterator(dir/"calls")) {
            check(++count<50000,"Too many compiler calls");
            istringstream args(readFile(file.path(),4<<20));
            string arg,opt;
            bool c=false,source=false,skip=false,output=false,obj=false,isOut=false;
            set<string> flags;
            while(getline(args,arg,'\0')) {
                if(isOut){isOut=false;output=true;continue;}
                if(arg=="-o"){isOut=true;continue;}
                if(arg.starts_with("-o") && arg.size()>2){output=true;continue;}
                if(arg=="-c") c=true;
                if(arg=="-E" || arg=="-S" || arg=="-M" || arg=="-MM" || arg=="-r" || arg=="-fsyntax-only")skip=true;
                if(arg.ends_with(".c")||arg.ends_with(".cpp")||arg.ends_with(".cc")||arg.ends_with(".cxx"))source=true;
                if(arg.ends_with(".o")||arg.ends_with(".a"))obj=true;
                if(arg=="-flto" || arg.starts_with("-flto=")) { flags.erase("-fno-lto");flags.insert("-flto"); }
                else if(arg=="-fno-lto"){flags.erase("-flto");flags.insert(arg);}
                else if(arg.starts_with("-O"))opt=arg;
                else if(arg.starts_with("-Wl,")){
                    istringstream options(arg);string part;
                    while(getline(options,part,','))if(part=="--gc-sections"||part=="--no-gc-sections")flags.insert(part);
                } else if(relevant(arg) && arg.size()<96)flags.insert(arg);
            }
            if(skip)continue;
            if(!opt.empty() && opt.size()<32)flags.insert(opt);
            if(source){++compile;for(auto& f:flags)++cc[f];}
            if(!c && output && (obj||source)){
                auto tool=file.path().filename().string();
                if(tool.substr(0,tool.rfind('.')).ends_with("ld"))++direct;
                ++link;for(auto& f:flags)++ld[f];}
        }
    }
    string describe() const {
        ostringstream o;
        o<<compile<<" compile, "<<link<<" link, "<<direct<<" direct ld";
        for(auto& [k,n]:cc)o<<" "<<k<<"("<<n<<")";
        for(auto& [k,n]:ld)o<<" link:"<<k<<"("<<n<<")";
        return o.str();
    }
};
inline void addRecipes(Profile& p,const map<string,Trace>& base,const fs::path& root,
                       const map<string,map<string,U>>& sizes,vector<string>& notes,bool guided) {
    regular(root,p.makefile);
    auto seen=[&](const string& f,bool link=false){
        for(auto& [_,t]:base)if((link?t.ld:t.cc).contains(f))return true;
        return false;
    };
    auto all=[&](const string& f){
        for(auto& [_,t]:base)if(!t.cc.contains(f)||t.cc.at(f)!=t.compile)return false;
        return true;
    };
    auto recipe=[&](string id,string cc,string ld,string why){
        string text="\n# Snipfit: "+why+"\n";
        if(!cc.empty())text+="override "+p.cvar+" += "+cc+"\n";
        if(!ld.empty() && !(p.lvar==p.cvar && ld==cc))text+="override "+p.lvar+" += "+ld+"\n";
        Edit e{id,p.makefile,"",text,string::npos,0,why};
        e.compileFlag=cc;e.linkFlag=ld;
        p.edits.push_back(e);
    };
    bool avr=p.driver.starts_with("avr-");
    bool raw=any_of(base.begin(),base.end(),[](auto& v){return v.second.direct>0;});
    if(seen("-flto") || seen("-flto",true) || seen("-fno-lto",true) || all("-fno-lto"))
        notes.push_back("Skipped LTO because the build already sets an LTO policy.");
    else if(raw && p.gccLink.empty())notes.push_back("Direct ld detected. LTO requires a reviewed gcc-link replacement.");
    else if(raw){
        check(all_of(base.begin(),base.end(),[](auto& v){return v.second.direct==1 && v.second.link==1;}),
              "gcc-link requires one direct ld call on each board");
        recipe("lto","-flto","-flto","Use the approved GCC link recipe for LTO");
        p.edits.back().to="\n# Snipfit: link through the GCC plugin driver for LTO\noverride "+
            p.cvar+" += -flto\noverride LD = "+p.driver+"\noverride "+p.lvar+" = -flto "+p.gccLink+"\n";
    } else if(!seen("-fno-lto"))
        recipe("lto","-flto","-flto","Enable GCC link-time optimization at both stages");
    else notes.push_back("A compiler invocation explicitly disables LTO.");
    if(!p.nativeObject.empty())for(auto& edit:p.edits)if(edit.group=="lto")
        edit.to+=p.nativeObject+": private override "+p.cvar+" += -fno-lto\n";
    if(avr){
        if(!seen("-mcall-prologues") && !seen("-mno-call-prologues"))
            recipe("prologues","-mcall-prologues","","Share AVR function prologues");
        if(!seen("-mrelax",true)&&!seen("-mno-relax",true))
            recipe("relax","","-mrelax","Relax AVR calls at link time");
    }
    if(!all("-Os") && !seen("-Oz"))recipe("size","-Os","","Optimize for size");
    if(!avr && !all("-Oz"))
        recipe("oz","-Oz","","Try GCC aggressive size optimization");
    if(!all("-ffunction-sections") && !seen("-fno-function-sections"))
        recipe("functions","-ffunction-sections","","Split functions");
    if(!all("-fdata-sections") && !seen("-fno-data-sections"))
        recipe("data","-fdata-sections","","Split data");
    if(!raw && !seen("--gc-sections",true) && !seen("--no-gc-sections",true))
        recipe("gc","","-Wl,--gc-sections","Discard unreachable sections");
    else notes.push_back("Skipped driver GC edit due to direct ld or existing GC policy.");
    // An explicit symbol allowlist avoids editing unrelated code or macro expansions.
    for(auto& [file,name]:p.functions){
        regular(root,file);
        string data=readFile(root/file,4<<20);
        size_t at=0,pos=string::npos;
        unsigned line=0,number=0,matches=0;
        istringstream input(data);string s;
        while(getline(input,s)){
            ++number;
            auto i=s.find(name+"(");
            if(i!=string::npos && i>0 && (s[i-1]==' '||s[i-1]=='*') &&
               s.substr(0,i).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_ *")==string::npos &&
               isalpha((unsigned char)s[0]) && !s.starts_with("return ") && !s.starts_with("extern ") &&
               !s.starts_with("typedef ") && s.find("inline ")==string::npos &&
               s.find(';')==string::npos && s.find('{',i)!=string::npos && s.find(')',i)<s.find('{',i)){
                pos=at;line=number;++matches;
            }
            at+=s.size()+1;
        }
        bool live=!sizes.empty();
        for(auto& [_,symbols]:sizes)live &= symbols.contains(name) && symbols.at(name)>0;
        if(matches!=1 || !live){notes.push_back("Skipped "+name+" (need one simple definition and a sized baseline symbol).");continue;}
        auto orig=data.substr(pos,data.find('\n',pos)-pos);
        string attr="__attribute__((optimize(\"Os\",\"no-inline-small-functions\",\"no-inline-functions-called-once\"))) ";
        p.edits.push_back({"local",file,orig,attr+orig,pos,line,"Tune inlining only in "+name});
    }
    for(string option:{"-fno-inline-functions-called-once","-fno-inline-small-functions",
                       "-fno-tree-loop-optimize","-fno-guess-branch-probability"})
        if(!seen(option))recipe("pass"+to_string(p.edits.size()),option,"","Try "+option);
    if(guided) {
        for(string flag:{"-fno-inline","-fno-tree-scev-cprop","-fno-tree-switch-conversion",
                         "-fno-ipa-cp","-fno-move-loop-invariants","-fno-caller-saves",
                         "-fno-jump-tables","-fno-tree-dominator-opts","-fno-ipa-sra"}){
            if(p.edits.size()>=16)break;
            if(!seen(flag))recipe("pass"+to_string(p.edits.size()),flag,"","Try "+flag);
        }
    }
    check(p.edits.size()<=16,"Too many recipes, narrow the function list");
}
inline string rejection(const Profile& p,unsigned mask,const Trace& t,const Trace& base){
    if(!t.complete())return "Missing compiler or driver link calls. Check PATH, compiler name and verbose trace.";
    for(size_t i=0;i<p.edits.size();++i)if(mask&(1u<<i)){
        auto& e=p.edits[i];
        auto increased=[](const auto& now,const auto& before,string f){
            if(f=="-Wl,--gc-sections")f="--gc-sections";
            return f.empty() || (now.contains(f)&&(!before.contains(f)||now.at(f)>before.at(f)));
        };
        if(e.group=="lto" && (t.direct || !t.ld.contains("-flto") || t.ld.at("-flto")!=t.link))
            return "LTO did not reach all driver links.";
        if(!increased(t.cc,base.cc,e.compileFlag)||!increased(t.ld,base.ld,e.linkFlag))
            return "No new driver calls using "+e.compileFlag+" "+e.linkFlag+". Check Make variable overrides.";
    }
    return "";
}
