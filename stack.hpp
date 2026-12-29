// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "image.hpp"
#include <functional>
#include <regex>
namespace sf::stack {
struct Frame { string name,location,qualifier; U bytes=0; bool bounded=false; };
struct Node { U bytes=0; bool known=false,external=false,conflict=false,defined=false; set<string> calls; };
struct Root { string name; U limit=0,bytes=0; bool known=false; vector<string> path; string reason; };
struct Summary { string status; U frames=0,unbounded=0,maxFrame=0,roots=0,unresolved=0,worst=0; };
inline bool bounded(const string& q){return q=="static"||q=="dynamic,bounded"||q=="dynamic, bounded";}
inline bool validQualifier(const string& q){return bounded(q)||q=="dynamic";}
inline string unquote(const string& s){
    string t;for(size_t i=0;i<s.size();i++){if(s[i]=='\\'&&i+1<s.size()){char c=s[++i];t+=c=='n'?'\n':c=='t'?'\t':c;}else t+=s[i];}return t;
}
inline vector<string> split(const string& s,char sep){vector<string> out;istringstream in(s);string x;while(getline(in,x,sep))out.push_back(x);return out;}
inline void writeSummary(const fs::path& path,const Summary& s){
    ofstream f(path);check(bool(f<<"SNIPFIT_STACK_V1\n"<<s.status<<'\t'<<s.frames<<'\t'<<s.unbounded<<'\t'<<s.maxFrame<<'\t'<<s.roots<<'\t'<<s.unresolved<<'\t'<<s.worst<<'\n'),"Cannot write stack snapshot");
}
inline Summary loadSummary(const fs::path& path){
    check(!fs::is_symlink(path),"Stack snapshot must not be a symlink");
    istringstream in(readFile(path,4096));string header,line,extra;Summary s;
    check(bool(getline(in,header))&&header=="SNIPFIT_STACK_V1"&&bool(getline(in,line))&&!getline(in,extra),"Invalid stack snapshot");
    auto v=split(line,'\t');check(v.size()==7&&(v[0]=="PASS"||v[0]=="OVER"||v[0]=="INCOMPLETE"),"Invalid stack snapshot status");
    s={v[0],number(v[1]),number(v[2]),number(v[3]),number(v[4]),number(v[5]),number(v[6])};
    check(s.frames>0&&s.unbounded<=s.frames&&s.unresolved<=s.roots,"Invalid stack snapshot counts");return s;
}
inline void scan(const fs::path& root,vector<Frame>& frames,map<string,Node>& nodes,bool graph){
    check(fs::is_directory(root)&&!fs::is_symlink(root),"Pass a clean build directory with compiler stack artifacts");
    const regex suLocation(R"re(^(.*):(\d+):(\d+):(.*)$)re");
    const regex nodeRe(R"re(^\s*node:\s*\{\s*title:\s*"((?:[^"\\]|\\.)*)"\s+label:\s*"((?:[^"\\]|\\.)*)")re");
    const regex edgeRe(R"re(^\s*edge:\s*\{\s*sourcename:\s*"((?:[^"\\]|\\.)*)"\s+targetname:\s*"((?:[^"\\]|\\.)*)")re");
    const regex usage(R"re((\d+) bytes \((static|dynamic,? ?bounded|dynamic)\)$)re");
    size_t visited=0,files=0,ci=0,edges=0;
    for(fs::recursive_directory_iterator it(root),end;it!=end;++it){
        check(++visited<=250000,"Too many entries; narrow build root");
        auto p=it->path();if(it->is_symlink()||it.depth()>30||p.filename()==".git"){it.disable_recursion_pending();continue;}
        if(!it->is_regular_file()||(p.extension()!=".su"&&(!graph||p.extension()!=".ci")))continue;
        check(++files<=25000,"Too many compiler evidence files");
        istringstream in(readFile(p,16<<20));string l;
        if(p.extension()==".su"){
            while(getline(in,l)){
                if(!l.empty()&&l.back()=='\r')l.pop_back();
                if(l.empty())continue;
                auto v=split(l,'\t');smatch m;
                check(v.size()==3&&validQualifier(v[2])&&v[0].size()<=8192,"Unsupported GCC/Clang .su row in "+p.string());
                string name=v[0],location=p.lexically_relative(root).generic_string();
                if(regex_match(v[0],m,suLocation)){name=m[4].str();location=m[1].str()+":"+m[2].str()+":"+m[3].str();}
                // Clang can emit source:line:function (without a column).
                else {auto i=v[0].find_last_of(':');if(i!=string::npos)name=v[0].substr(i+1);}
                frames.push_back({name,location,v[2],number(v[1]),bounded(v[2])});
                check(frames.size()<=250000,"Too many stack frames");
            }
        }else if(graph){
            ++ci;while(getline(in,l)){
                smatch m;
                if(regex_search(l,m,nodeRe)){
                    auto name=unquote(m[1]),label=unquote(m[2]);check(name.size()<=8192,"Oversized call graph node");
                    auto& n=nodes[name];smatch u;
                    if(regex_search(label,u,usage)){
                        U bytes=number(u[1]);bool known=bounded(u[2]);
                        // Duplicate graph definitions can mean ambiguous static symbols.
                        if(n.defined){n.conflict=true;n.known=false;}
                        else{n.bytes=bytes;n.known=known;n.defined=true;}
                    }
                }else if(regex_search(l,m,edgeRe)){
                    auto from=unquote(m[1]),to=unquote(m[2]);
                    check(++edges<=500000,"Too many call graph edges");
                    nodes[from].calls.insert(to);nodes.try_emplace(to);
                }else{
                    auto trimmed=l.substr(min(l.find_first_not_of(" \t"),l.size()));
                    check(!trimmed.starts_with("node:")&&!trimmed.starts_with("edge:"),"Unsupported GCC graph record in "+p.string());
                }
                check(nodes.size()<=250000,"Too many call graph nodes");
            }
        }
    }
    check(!frames.empty(),"No .su evidence; rebuild with -fstack-usage (check LTO/assembly coverage)");
    if(graph)check(ci>0&&!nodes.empty(),"No GCC .ci graph; rebuild with -fcallgraph-info=su; inspect LTO output");
    sort(frames.begin(),frames.end(),[](auto& a,auto& b){if(a.bytes!=b.bytes)return a.bytes>b.bytes;return tie(a.name,a.location)<tie(b.name,b.location);});
}
inline int command(const vector<string>& a){
    check(a.size()>=2,"Usage: snipfit stack BUILD [--frame-limit BYTES] [--policy FILE] [--json FILE] [--snapshot FILE] [--summary FILE]");
    map<string,string> options;
    for(size_t i=2;i<a.size();i+=2){check(i+1<a.size()&&options.emplace(a[i],a[i+1]).second,"Missing or duplicate stack option");}
    auto get=[&](const string& key,string fallback=""){auto i=options.find(key);if(i==options.end())return fallback;auto s=i->second;options.erase(i);return s;};
    U limit=number(get("--frame-limit","0"));string policy=get("--policy"),output=get("--json"),snapshot=get("--snapshot"),summary=get("--summary");
    check(options.empty(),"Unknown stack option");
    vector<Frame> frames;map<string,Node> nodes;
    scan(a[1],frames,nodes,!policy.empty());vector<Root> roots;bool reviewed=false;
    if(!policy.empty()){
        istringstream in(readFile(policy,1<<20));string l;set<string> names;
        while(getline(in,l)){
            if(l.empty()||l[0]=='#')continue;
            auto v=split(l,'\t');
            if(v.size()==1&&v[0]=="reviewed"){check(!reviewed,"Duplicate reviewed marker");reviewed=true;continue;}
            check(v.size()==3&&!v[1].empty()&&!v[2].empty(),"Policy uses tabs: root NAME LIMIT, edge FROM TO, external NAME BYTES");
            if(v[0]=="root"){check(names.insert(v[1]).second&&roots.size()<1000,"Duplicate or excessive roots");Root r;r.name=v[1];r.limit=number(v[2]);check(r.limit>0,"Root limit must be positive");roots.push_back(r);}
            else if(v[0]=="edge"){nodes[v[1]].calls.insert(v[2]);nodes.try_emplace(v[2]);}
            else if(v[0]=="external"){auto& n=nodes[v[1]];check(!n.defined&&!n.known&&!n.conflict&&!n.external&&n.calls.empty(),"External override only for an unresolved leaf");n.bytes=number(v[2]);n.known=true;n.external=true;}
            else throw runtime_error("Unknown stack policy record");
        }
        check(!roots.empty(),"Stack policy needs at least one root");
    }
    struct Result { bool known=false;U bytes=0;vector<string> path;string reason;};
    map<string,Result> memo;set<string> active;
    function<Result(const string&,size_t)> visit=[&](const string& name,size_t depth)->Result{
        if(depth>512)return {false,0,{},"Call depth exceeds analysis bound"};
        if(active.contains(name))return {false,0,{},"Recursion/cycle at "+name};
        if(memo.contains(name))return memo.at(name);
        auto it=nodes.find(name);
        if(it==nodes.end()||!it->second.known)return {false,0,{},"Missing, ambiguous or unbounded frame: "+name};
        const auto& n=it->second;active.insert(name);
        Result r{true,n.bytes,{name},{}};
        for(auto& child:n.calls){
            auto c=visit(child,depth+1);
            if(!c.known){r=c;break;}
            U b=add(n.bytes,c.bytes);
            if(b>r.bytes){r.bytes=b;r.path={name};r.path.insert(r.path.end(),c.path.begin(),c.path.end());}
        }
        active.erase(name);
        // Do not memoize unknown paths (recursion depends on current ancestry).
        if(r.known)memo.emplace(name,r);
        return r;
    };
    Summary report;report.frames=frames.size();
    bool over=false;
    for(auto& f:frames){if(!f.bounded)++report.unbounded;report.maxFrame=max(report.maxFrame,f.bytes);if(limit&&f.bytes>limit)over=true;}
    for(auto& r:roots){
        auto found=visit(r.name,0);r.known=found.known;r.bytes=found.bytes;r.path=move(found.path);r.reason=move(found.reason);
        if(!reviewed){r.known=false;r.reason="Graph not reviewed for indirect calls, assembly, IRQs and missing objects";}
        if(!r.known)++report.unresolved;
        else{report.worst=max(report.worst,r.bytes);if(r.bytes>r.limit)over=true;}
    }
    report.roots=roots.size();report.status=over?"OVER":(report.unbounded||report.unresolved)?"INCOMPLETE":"PASS";
    ostringstream j,m;
    j<<"{\"status\":"<<json(report.status)<<",\"mode\":"<<json(policy.empty()?"frames":"reviewed-call-graph")<<",\"frame_count\":"<<report.frames<<",\"unbounded_frames\":"<<report.unbounded<<",\"max_frame_bytes\":"<<report.maxFrame<<",\"frame_limit\":"<<limit<<",\"graph_reviewed\":"<<(reviewed?"true":"false")<<",\"frames\":[";
    size_t i=0;
    for(auto& f:frames){if(i++)j<<',';j<<"{\"name\":"<<json(f.name)<<",\"location\":"<<json(f.location)<<",\"bytes\":"<<f.bytes<<",\"qualifier\":"<<json(f.qualifier)<<",\"bounded\":"<<(f.bounded?"true":"false")<<'}';}
    j<<"],\"roots\":[";
    i=0;for(auto& r:roots){if(i++)j<<',';j<<"{\"name\":"<<json(r.name)<<",\"limit\":"<<r.limit<<",\"known\":"<<(r.known?"true":"false")<<",\"bytes\":"<<(r.known?to_string(r.bytes):"null")<<",\"reason\":"<<json(r.reason)<<",\"path\":[";size_t n=0;for(auto& p:r.path){if(n++)j<<',';j<<json(p);}j<<"]}";}
    j<<"]}\n";
    m<<"## Snipfit stack evidence · "<<report.status<<"\n\n"<<report.frames<<" compiler frame records; "<<report.unbounded<<" unbounded; largest reported frame "<<report.maxFrame<<" B. "<<report.roots<<" configured roots, "<<report.unresolved<<" unresolved.\n\n";
    for(auto& r:roots)m<<"- "<<(r.known?(to_string(r.bytes)+" / "+to_string(r.limit)+" B"):"UNRESOLVED")<<" (configured root)\n";
    m<<"\nStatic compiler evidence only. Frame sizes are not peak stack use. Call-chain bounds assume reviewed graph coverage; interrupt nesting, assembly, library code, indirect dispatch and runtime behavior require independent review and measurement.\n";
    cout<<m.str();for(size_t n=0;n<min<size_t>(15,frames.size());n++)cout<<frames[n].bytes<<" B  "<<frames[n].name<<"  ["<<frames[n].qualifier<<"]\n";
    if(!output.empty()){ofstream f(output);check(bool(f<<j.str()),"Cannot write stack JSON");}
    if(!summary.empty()){ofstream f(summary,ios::app);check(bool(f<<m.str()),"Cannot write stack summary");}
    if(!snapshot.empty())writeSummary(snapshot,report);
    return report.status=="OVER"?1:report.status=="INCOMPLETE"?2:0;
}
} // namespace sf::stack
