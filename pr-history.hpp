// SPDX-License-Identifier: Apache-2.0
// Included in sf::pr. Local append-only revision records; no account or server.
inline string html(const string& s){
    string out;for(unsigned char c:s){switch(c){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '"':out+="&quot;";break;default:out+=c<32?'?':char(c);}}
    return out;
}
inline string revision(string s){
    check(!s.empty()&&s.size()<=128&&s!="."&&s!=".."&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")==string::npos,"Invalid revision ID");
    return s;
}
inline vector<string> ledgerIndex(const fs::path& dir){
    vector<string> ids;set<string> seen;
    if(!fs::exists(dir/"index.txt"))return ids;
    check(file(dir/"index.txt"),"Invalid history index");
    istringstream in(readFile(dir/"index.txt",1<<20));string line;
    while(getline(in,line)){auto id=revision(line);check(seen.insert(id).second&&ids.size()<10000,"Invalid or full history");ids.push_back(id);}
    return ids;
}
inline void record(const fs::path& snapshot,const fs::path& dir,const string& rev,const string& stackPath=""){
    auto rows=load(snapshot);(void)rows;auto id=revision(rev);
    if(!stackPath.empty())(void)stack::loadSummary(stackPath);
    fs::create_directories(dir);
    auto lock=dir/".write-lock";
    check(fs::create_directory(lock),"History locked; wait for writer or clear a stale lock after inspection");
    struct Unlock{fs::path p;~Unlock(){error_code ec;fs::remove_all(p,ec);}} unlock{lock};
    auto ids=ledgerIndex(dir);
    auto dest=dir/(id+".tsv");auto stackDest=dir/(id+".stack.tsv");
    if(find(ids.begin(),ids.end(),id)!=ids.end()){
        check(file(dest)&&readFile(dest,64<<20)==readFile(snapshot,64<<20),"Revision already recorded with different artifact");
        check(stackPath.empty()?!fs::exists(stackDest):(file(stackDest)&&readFile(stackDest,4096)==readFile(stackPath,4096)),"Revision already recorded with different stack evidence");
        cout<<"Revision already recorded: "<<id<<'\n';return;
    }
    check(!fs::exists(dest)&&!fs::exists(stackDest),"Orphan revision record; inspect history before repairing");
    check(ids.size()<10000,"History full");
    fs::copy_file(snapshot,lock/"snapshot.tsv");
    if(!stackPath.empty())fs::copy_file(stackPath,lock/"stack.tsv");
    ofstream index(lock/"index.txt");for(auto& x:ids)index<<x<<'\n';index<<id<<'\n';index.close();check(bool(index),"Cannot write history");
    fs::rename(lock/"snapshot.tsv",dest);
    if(!stackPath.empty())fs::rename(lock/"stack.tsv",stackDest);
    fs::rename(lock/"index.txt",dir/"index.txt");
    cout<<"Recorded "<<id<<'\n';
}
inline int dashboard(const fs::path& dir,const fs::path& out){
    auto ids=ledgerIndex(dir);check(!ids.empty(),"No recorded builds");
    ostringstream o;
    o<<R"(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Snipfit · Firmware history</title><style>
:root{color-scheme:light;font:15px system-ui,sans-serif;color:#18242b;background:#f1f4f1}body{margin:0 auto;max-width:1100px;padding:38px 24px}h1{font-size:36px;letter-spacing:-2px;margin:6px 0 14px}h2{margin:30px 0 8px}p{color:#52635e}.brand{font-weight:800;letter-spacing:.04em;color:#11674b}main{background:white;border:1px solid #dce3db;border-radius:14px;padding:20px;overflow:auto}table{width:100%;border-collapse:collapse;white-space:nowrap}th,td{text-align:left;padding:12px;border-bottom:1px solid #e1e7e1}td.num{font-variant-numeric:tabular-nums;text-align:right}th{font-size:12px;color:#52635e;text-transform:uppercase}.bad{color:#ac3828;font-weight:bold}.good{color:#11674b}.muted{color:#758078}details{margin:6px 0}small{color:#65736a}svg{width:100%;height:100px;display:block}.line{fill:none;stroke:#0d7953;stroke-width:2.4;vector-effect:non-scaling-stroke}code{font-size:12px}</style>
<header><div class="brand">SNIPFIT / LOCAL</div><h1>Firmware memory history</h1><p>Recorded builds in insertion order. Image bytes depend on the measurement basis; incompatible configurations have no delta.</p></header><main>)";
    map<string,vector<pair<string,Row>>> series;
    for(auto& id:ids){check(file(dir/(id+".tsv")),"Missing history record "+id);for(auto& [key,r]:load(dir/(id+".tsv"))){
        // History stores only totals and regions in memory; the snapshots retain attribution.
        r.sections.clear();r.symbols.clear();series[key].emplace_back(id,move(r));
    }}
    for(auto& [key,builds]:series){
        o<<"<h2>"<<html(key)<<"</h2>";
        // Mark incompatible series boundaries; never draw a misleading trend between them.
        U maxBytes=1;for(auto& [_,r]:builds)maxBytes=max(maxBytes,r.flash);
        o<<"<svg viewBox=\"0 0 600 100\" role=\"img\" aria-label=\"Image byte trend\"><line x1=\"0\" x2=\"600\" y1=\"95\" y2=\"95\" stroke=\"#dce3db\"/>";
        for(size_t i=1;i<builds.size();i++){
            auto& a=builds[i-1].second;auto& b=builds[i].second;
            if(!compatible(a,b))continue;
            double denom=max<size_t>(1,builds.size()-1);
            o<<"<line class=\"line\" x1=\""<<600*(i-1)/denom<<"\" x2=\""<<600*i/denom<<"\" y1=\""<<95-85*double(a.flash)/maxBytes<<"\" y2=\""<<95-85*double(b.flash)/maxBytes<<"\"/>";
        }
        o<<"</svg><table><thead><tr><th>Revision</th><th>Platform</th><th>Image B</th><th>Delta B</th><th>Writable B</th><th>Region limits</th></tr></thead><tbody>";
        const Row* prev=nullptr;
        for(auto& [rev,r]:builds){
            string delta=prev&&compatible(*prev,r)?to_string(difference(r.flash,prev->flash)):"—";
            bool bad=r.slot&&r.flash>r.slot;
            o<<"<tr><td><code>"<<html(rev)<<"</code></td><td>"<<html(r.kind+" / "+r.target+" / "+r.basis)<<"</td><td class=\"num\">"<<r.flash<<"</td><td class=\"num\">"<<delta<<"</td><td class=\"num\">"<<r.writable<<"</td><td>";
            if(r.regions.empty())o<<"<small>No configured regions</small>";
            for(auto& [name,v]:r.regions){
                bool over=v.span>v.capacity;bad|=over;
                o<<"<div class=\""<<(over?"bad":"good")<<"\">"<<html(name)<<" "<<v.span<<"/"<<v.capacity<<"</div>";
            }
            if(r.slot)o<<"<div>App slot "<<r.flash<<"/"<<r.slot<<"</div>";
            if(bad)o<<"<span class=\"bad\">OVER</span>";
            o<<"</td></tr>";prev=&r;
        }o<<"</tbody></table>";
    }
    o<<"</main><p><small>Offline report. Static measurements are not runtime RAM, timing or functional safety evidence.</small></p></html>";
    ofstream f(out);f<<o.str();f.close();check(bool(f),"Cannot write HTML dashboard");
    cout<<"Wrote "<<out<<" from "<<ids.size()<<" builds\n";return 0;
}
