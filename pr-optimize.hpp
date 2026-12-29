// SPDX-License-Identifier: Apache-2.0
// Included in sf::pr; trusted project execution is explicit and isolated from the working tree.
struct NativeRecipe {string name,path,from,to;};
struct NativePlan {
    string adapter="auto",root,build,oracle,test,target,regions;
    U timeout=180,goal=1;
    vector<NativeRecipe> edits;
    explicit NativePlan(const string& profile){
        istringstream in(readFile(profile,1<<20));string line;set<string> keys;
        while(getline(in,line)){
            line=trim(line);if(line.empty()||line[0]=='#')continue;
            istringstream fields(line);string key,v;fields>>key;getline(fields,v);v=trim(v);
            check(!v.empty(),"Missing value "+key);
            if(key=="variant"){
                istringstream f(v);NativeRecipe r;string between;
                f>>r.name>>r.path;getline(f,between,'|');check(trim(between).empty(),"variant NAME PATH | FROM | TO");
                getline(f,r.from,'|');getline(f,r.to);r.from=trim(r.from);r.to=trim(r.to);
                check(safeName(r.name)&&!r.from.empty()&&!r.to.empty()&&r.from!=r.to,"Invalid variant");
                pathName(r.path);edits.push_back(move(r));check(edits.size()<=32,"Maximum 32 explicit edits");
                continue;
            }
            check(keys.insert(key).second,"Duplicate native profile key");
            if(key=="adapter")adapter=v;
            else if(key=="root")root=v=="."?v:pathName(v);
            else if(key=="build")build=v;
            else if(key=="oracle")oracle=v;
            else if(key=="test")test=v;
            else if(key=="target")target=token(v);
            else if(key=="regions")regions=pathName(v);
            else if(key=="timeout")timeout=number(v);
            else if(key=="goal")goal=number(v);
            else throw runtime_error("Unknown native profile key "+key);
        }
        check(adapter=="auto"||adapter=="zephyr"||adapter=="esp-idf"||adapter=="platformio"||adapter=="stm32cube"||adapter=="elf","Invalid adapter");
        check(!root.empty()&&!build.empty()&&!oracle.empty()&&!test.empty()&&!edits.empty()&&timeout&&timeout<=7200&&goal,"Need root, build, oracle, test, variant and positive timeout/goal");
    }
};
struct NativeTrial {
    string id,why,digest;
    vector<Row> rows;
    string output;
    bool ok=false,measured=false;
};
inline int optimizeNative(const string& profile,const fs::path& out,U maxTrials){
    check(maxTrials>=1&&maxTrials<=32,"Choose 1..32 candidate trials");
    NativePlan p(profile);
    check(!fs::exists(out),"Choose a new output directory");
    auto result=fs::absolute(out);fs::create_directories(result);
    check(run("git diff --quiet HEAD --")==0,"Commit tracked changes first");
    check(run("git rev-parse --show-prefix > "+quote(result/"prefix"))==0&&trim(readFile(result/"prefix")).empty(),"Run from Git root");
    Temp tmp;
    auto archive=tmp.root/"tree.tar";
    check(run("git archive --format=tar HEAD > "+quote(archive))==0,"Cannot archive HEAD (submodules are not included)");
    map<string,vector<NativeRecipe>> recipes;
    for(auto& e:p.edits)recipes[e.name].push_back(e);
    check(!recipes.contains("baseline")&&!recipes.contains("confirm"),"Reserved variant name");
    auto baselineDir=tmp.root/"source";
    auto setup=[&](const fs::path& dir){
        fs::create_directory(dir);
        check(run("tar -xf "+quote(archive)+" -C "+quote(dir))==0,"Cannot extract HEAD");
    };
    setup(baselineDir);
    if(!p.regions.empty())regular(baselineDir,p.regions);
    auto specs=regionSpecs(p.regions.empty()?"":(baselineDir/p.regions).string());
    auto capture=[&](const string& name,const vector<NativeRecipe>& edits,const fs::path& dir)->NativeTrial{
        NativeTrial r;r.id=name;auto log=result/(name+".log");
        try{
            if(!fs::exists(dir))setup(dir);
            set<string> paths;
            for(auto& e:edits){regular(dir,e.path);paths.insert(e.path);}
            if(!paths.empty()){
                auto index=tmp.root/(name+".git");
                check(run("git init --bare -q "+quote(index))==0,"Cannot initialize patch staging");
                string git="git -C "+quote(dir)+" --git-dir="+quote(index)+" --work-tree="+quote(dir);
                string args;for(auto& x:paths)args+=" "+quote(x);
                check(run(git+" add -f --"+args)==0,"Cannot stage originals");
                for(auto& e:edits){
                    auto path=dir/e.path;auto src=readFile(path,8<<20);auto pos=src.find(e.from);
                    check(pos!=string::npos&&src.find(e.from,pos+e.from.size())==string::npos,"Variant anchor must occur exactly once: "+e.path);
                    src.replace(pos,e.from.size(),e.to);writeFile(path,src);
                }
                check(run(git+" diff --binary --"+args+" > "+quote(result/(name+".patch")))==0,"Cannot generate patch");
            }
            auto call=[&](const string& cmd){return run("cd "+quote(dir)+" && timeout -k 3 "+to_string(p.timeout)+" sh -ec "+quote(cmd)+" >> "+quote(log)+" 2>&1");};
            // Output directory or file must not contain a carried-over linked artifact.
            if(fs::exists(dir/p.root)){try{auto stale=locate(dir/p.root,p.adapter,p.target);if(!stale.empty())throw runtime_error("STALE_ARTIFACT");}
                catch(const exception& e){if(string(e.what())!="No native build artifacts identified. Build first or choose --adapter explicitly (elf, zephyr, esp-idf, platformio, stm32cube).")throw;}}
            check(call(p.build)==0,"BUILD_FAILED");
            vector<string> hashes;auto artifacts=locate(dir/p.root,p.adapter,p.target);
            vector<pair<fs::path,string>> fingerprints;
            for(auto& a:artifacts){
                r.rows.push_back(measure(a,specs));
                auto hash=result/(name+".sha");
                check(run("sha256sum -- "+quote(a.package.empty()?a.elf:a.package)+" > "+quote(hash))==0,"Cannot hash image");
                hashes.push_back(a.id+":"+readFile(hash,8192).substr(0,64));
                for(auto& path:{a.elf,a.package})if(!path.empty()){
                    check(run("sha256sum -- "+quote(path)+" > "+quote(hash))==0,"Cannot hash artifact");
                    fingerprints.emplace_back(path,readFile(hash,8192).substr(0,64));
                }
            }
            sort(hashes.begin(),hashes.end());for(auto& h:hashes)r.digest+=h+"\n";
            auto one=result/(name+".oracle"),two=result/(name+".repeat");
            check(call(p.test)==0,"TEST_FAILED");
            check(call("("+p.oracle+"\n) > "+quote(one))==0&&call("("+p.oracle+"\n) > "+quote(two))==0,"ORACLE_FAILED");
            r.output=readFile(one,4<<20);
            check(!r.output.empty()&&r.output==readFile(two,4<<20),"ORACLE_NOT_REPEATABLE");
            for(auto& [path,before]:fingerprints){
                auto hash=result/(name+".sha");
                check(file(path)&&run("sha256sum -- "+quote(path)+" > "+quote(hash))==0&&readFile(hash,8192).substr(0,64)==before,"ARTIFACT_CHANGED_DURING_TEST");
            }
            save(result/(name+".tsv"),r.rows);r.ok=true;r.measured=true;
        }catch(const exception& e){r.why=e.what();}
        cout<<name<<": "<<(r.ok?"measured":r.why)<<'\n';
        return r;
    };
    auto base=capture("baseline",{},baselineDir);
    fs::remove_all(baselineDir);
    vector<NativeTrial> trials;const NativeTrial* winner=nullptr;string selected;
    auto qualify=[&](NativeTrial& r){
        if(!r.ok)return false;
        if(r.output!=base.output){r.why="ORACLE_CHANGED";r.ok=false;return false;}
        if(r.rows.size()!=base.rows.size()){r.why="TARGET_SET_CHANGED";r.ok=false;return false;}
        map<string,const Row*> bm;for(auto& b:base.rows)bm[b.id]=&b;
        try{
            for(auto& a:r.rows){
                check(bm.contains(a.id),"TARGET_SET_CHANGED");const auto& b=*bm.at(a.id);
                check(compatible(a,b),"INCOMPATIBLE_TARGET");
                check(a.flash<=b.flash&&b.flash-a.flash>=p.goal,"NO_REQUIRED_SAVINGS");
                check(a.writable<=b.writable,"WRITABLE_GROWTH");
                check((!a.slot||a.flash<=a.slot)&&(!b.slot||a.flash<=b.slot),"PARTITION_OVER");
                check(regionPolicy(b,a),"REGION_OVER");
            }
        }catch(const exception& e){r.why=e.what();r.ok=false;return false;}
        return true;
    };
    auto cost=[](const NativeTrial& r){U n=0;for(auto& x:r.rows)n=add(n,x.flash);return n;};
    if(base.ok){
        for(auto& [id,edits]:recipes){
            if(trials.size()>=maxTrials)break;
            auto dir=baselineDir;
            auto r=capture(id,edits,dir);qualify(r);trials.push_back(move(r));fs::remove_all(dir);
        }
        // Only compare after the vector is complete, so references remain valid.
        for(auto& r:trials)if(r.ok&&(!winner||cost(r)<cost(*winner)))winner=&r;
        if(winner){
            auto confirm=capture("confirm",recipes.at(winner->id),baselineDir);
            if(qualify(confirm)&&confirm.digest==winner->digest&&cost(confirm)==cost(*winner)){
                selected=winner->id;
                fs::copy_file(result/(selected+".patch"),result/"fit.patch");
                compare(result/"baseline.tsv",result/"confirm.tsv",0,0,0,0,(result/"summary.md").string(),(result/"comparison.json").string());
            }else if(confirm.ok){confirm.ok=false;confirm.why="CLEAN_BUILD_NOT_IDENTICAL";}
            trials.push_back(move(confirm));
        }
    }
    string status=!base.ok?"INCOMPLETE":selected.empty()?"NO_FIT_FOUND":"FIT";
    ostringstream report;report<<"{\"status\":"<<json(status)<<",\"selected\":"<<json(selected)<<",\"baseline_error\":"<<json(base.why)<<",\"trials\":[";
    bool first=true;for(auto& t:trials){if(!first)report<<',';first=false;
        report<<"{\"id\":"<<json(t.id)<<",\"accepted\":"<<(t.ok?"true":"false")<<",\"measured\":"<<(t.measured?"true":"false")<<",\"reason\":"<<json(t.why)<<",\"bytes\":"<<cost(t)<<'}';
    }report<<"]}\n";writeFile(result/"recovery.json",report.str());
    cout<<status<<" · "<<result<<'\n';return status=="FIT"?0:status=="NO_FIT_FOUND"?1:3;
}
