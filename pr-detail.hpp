// SPDX-License-Identifier: Apache-2.0
// Included inside sf::pr. Static ELF and policy evidence, never executes code.
struct RegionSpec {
    string target,name,mode;
    U origin=0,capacity=0,growth=0;
};
struct RegionUsage {
    string mode;
    U origin=0,capacity=0,growth=0,used=0,span=0;
    bool operator==(const RegionUsage&) const=default;
};
using Metrics=map<string,U>;
inline string encode(const string& s) {
    static constexpr char hex[]="0123456789abcdef";
    string out; out.reserve(s.size()*2);
    for(unsigned char c:s){out+=hex[c>>4];out+=hex[c&15];}
    return out;
}
inline string decode(const string& s) {
    check(s.size()%2==0 && !s.empty() && s.size()<=16384,"Invalid detail key");
    auto digit=[](char c){check((c>='0'&&c<='9')||(c>='a'&&c<='f'),"Invalid hex key");return c<='9'?c-'0':c-'a'+10;};
    string out;for(size_t i=0;i<s.size();i+=2)out+=char((digit(s[i])<<4)|digit(s[i+1]));
    return out;
}
inline vector<RegionSpec> regionSpecs(const string& path) {
    vector<RegionSpec> specs;if(path.empty())return specs;
    istringstream in(readFile(path,1<<20)); string line;
    while(getline(in,line)){
        auto i=line.find_first_not_of(" \t\r");if(i==string::npos||line[i]=='#')continue;
        istringstream fields(line);RegionSpec r;string o,c,g,extra;
        check(bool(fields>>r.target>>r.name>>r.mode>>o>>c>>g)&&!(fields>>extra),"Region format: TARGET NAME load|runtime|writable ORIGIN CAPACITY MAX_GROWTH");
        check(r.mode=="load"||r.mode=="runtime"||r.mode=="writable","Unknown region mode");
        check(r.target=="*"||r.target.size()<=512,"Invalid region target");
        check(!r.name.empty()&&r.name.size()<=96&&r.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")==string::npos&&!r.name.starts_with("__"),"Invalid region name");
        r.origin=number(o);r.capacity=number(c);r.growth=number(g);
        check(r.capacity>0,"Empty memory region");add(r.origin,r.capacity);
        specs.push_back(r);check(specs.size()<=512,"Too many region definitions");
    }
    check(!specs.empty(),"Empty region policy");return specs;
}
inline map<string,RegionUsage> regionsFor(const vector<RegionSpec>& specs,const string& id,const string& target,const Area& loads,const Area& runtime,const Area& writes) {
    map<string,RegionUsage> result; map<string,Area> covered;
    map<string,vector<Range>> ranges;
    auto source=[&](const string& mode)->const Area& {return mode=="load"?loads:mode=="runtime"?runtime:writes;};
    for(auto& s:specs)if(s.target=="*"||s.target==id||s.target==target){
        U end=add(s.origin,s.capacity);
        for(auto [a,b]:ranges[s.mode])check(end<=a||b<=s.origin,"Overlapping memory regions for "+s.mode);
        ranges[s.mode].push_back({s.origin,end});
        Area inside;
        for(auto [a,b]:source(s.mode).intervals){
            U x=max(a,s.origin),y=min(b,end);if(x<y){inside.insert(x,y-x);covered[s.mode].insert(x,y-x);}
        }
        RegionUsage r{s.mode,s.origin,s.capacity,s.growth,inside.used(),inside.span(s.origin)};
        check(result.emplace(s.name,r).second,"Duplicate region name for "+id);
    }
    for(auto& [mode,_]:ranges){
        auto missing=source(mode).used()-covered[mode].used();
        result.emplace("__unmapped_"+mode,RegionUsage{mode,0,0,0,missing,missing});
    }
    check(specs.empty()||!result.empty(),"No region policy matches target "+id);
    return result;
}
inline int64_t difference(U a,U b){return int64_t(a)-int64_t(b);}
inline string markdown(const string& s){
    // Prevent generated reports from rendering untrusted markup or mentions.
    string out;for(unsigned char c:s){
        if(c=='<')out+="&lt;";else if(c=='>')out+="&gt;";else if(c=='&')out+="&amp;";
        else if(c=='|'||c=='`'||c=='*'||c=='_'||c=='['||c==']'||c=='\\'||c=='@') {out+='\\';out+=char(c);}
        else out+=c<32||c>=127?'?':char(c);
    }return out;
}
inline vector<pair<string,int64_t>> deltas(const Metrics& a,const Metrics& b){
    map<string,int64_t> m;for(auto& [k,v]:a)m[k]-=int64_t(v);for(auto& [k,v]:b)m[k]+=int64_t(v);
    vector<pair<string,int64_t>> d;for(auto& [k,v]:m)if(v)d.emplace_back(k,v);
    stable_sort(d.begin(),d.end(),[](auto& x,auto& y){return abs(x.second)>abs(y.second);});return d;
}
inline void deltaJson(ostream& j,const Metrics& a,const Metrics& b,size_t maxRows) {
    auto ds=deltas(a,b);j<<'[';size_t n=0;
    for(auto& [name,d]:ds){if(n==maxRows)break;if(n++)j<<',';j<<"{\"name\":"<<json(name)<<",\"delta\":"<<d<<",\"before\":"<<(a.contains(name)?a.at(name):0)<<",\"after\":"<<(b.contains(name)?b.at(name):0)<<'}';}
    j<<']';
}
