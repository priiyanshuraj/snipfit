// SPDX-License-Identifier: Apache-2.0
// Included in sf::pr. Read-only multi-project report generated from trusted ledgers.
inline string fleetHealth(const Row& r,const Row* prev){
    bool configured=r.slot>0||!r.regions.empty(),over=r.slot&&r.flash>r.slot;
    for(auto& [name,v]:r.regions){
        over|=v.span>v.capacity;
        if(prev&&compatible(*prev,r)&&!prev->regions.contains(name))return "POLICY CHANGED";
        if(prev&&compatible(*prev,r)&&prev->regions.contains(name)){
            auto& old=prev->regions.at(name);
            if(old.mode!=v.mode||old.origin!=v.origin||old.capacity!=v.capacity||old.growth!=v.growth)return "POLICY CHANGED";
            over|=difference(v.span,old.span)>int64_t(v.growth)||difference(v.used,old.used)>int64_t(v.growth);
        }
    }
    if(over)return "OVER";
    if(prev&&!compatible(*prev,r))return "CONFIG CHANGED";
    if(prev&&prev->regions.size()!=r.regions.size())return "POLICY CHANGED";
    return configured?"WITHIN LIMITS":"NO REGION LIMIT";
}
inline int fleetDashboard(const fs::path& root,const fs::path& out){
    check(fs::is_directory(root)&&!fs::is_symlink(root),"Fleet root must be a directory");
    vector<fs::path> dirs;
    for(auto& e:fs::directory_iterator(root)){
        if(!e.is_symlink()&&e.is_directory()&&file(e.path()/"index.txt"))dirs.push_back(e.path());
        check(dirs.size()<=200,"Fleet currently supports up to 200 project ledgers");
    }
    sort(dirs.begin(),dirs.end());check(!dirs.empty(),"No project ledgers; record snapshots under FLEET/PROJECT");
    U projects=0,targets=0,builds=0,warnings=0,stackMeasured=0;ostringstream body;U loadedTargets=0;
    for(auto& dir:dirs){
        string project=revision(dir.filename().string());auto ids=ledgerIndex(dir);if(ids.empty())continue;++projects;builds+=ids.size();
        // Bounded trend window; the immutable ledger remains the full source of history.
        size_t start=ids.size()>60?ids.size()-60:0;
        map<string,vector<pair<string,Row>>> series;
        for(size_t n=start;n<ids.size();n++){
            auto& id=ids[n];auto path=dir/(id+".tsv");
            check(file(path),"Missing fleet record "+id);
            auto rs=load(path);for(auto& [key,r]:rs){
                check(++loadedTargets<=12000,"Fleet report too large; split project ledgers");
                // Retain symbols only for newest two snapshots, for largest delta attribution.
                if(n+2<ids.size()){r.sections.clear();r.symbols.clear();}
                series[key].emplace_back(id,move(r));
            }
        }
        auto latestStack=dir/(ids.back()+".stack.tsv");string sstatus="NOT MEASURED",stackCopy="No stack snapshot attached to latest revision.";
        if(fs::exists(latestStack)){
            auto s=stack::loadSummary(latestStack);sstatus=s.status;++stackMeasured;
            stackCopy=to_string(s.frames)+" frames · largest "+to_string(s.maxFrame)+" B · "+to_string(s.roots)+" roots · "+to_string(s.unresolved)+" unresolved";
            if(s.roots)stackCopy+=" · largest known root "+to_string(s.worst)+" B";
        }
        body<<"<section class='project' data-project=\""<<html(project)<<"\"><div class='project-head'><div><h2>"<<html(project)<<"</h2><p>"<<ids.size()<<" revisions · latest <code>"<<html(ids.back())<<"</code></p></div><div class='stack'><strong class='pill "<<(sstatus=="OVER"?"over":sstatus=="PASS"?"ok":"unknown")<<"'>Stack: "<<html(sstatus)<<"</strong><small>"<<html(stackCopy)<<"</small></div></div>";
        for(auto& [key,vec]:series){
            // A target absent from the latest record must not be presented as current.
            bool stale=vec.back().first!=ids.back();if(!stale)++targets;
            const auto& r=vec.back().second;const Row* prev=vec.size()>1?&vec[vec.size()-2].second:nullptr;
            string health=stale?"NOT IN LATEST":fleetHealth(r,prev);if(health!="WITHIN LIMITS")++warnings;
            string delta=prev&&compatible(*prev,r)?to_string(difference(r.flash,prev->flash)):"—";
            body<<"<article class='target' data-health=\""<<html(health)<<"\"><div class='target-head'><div><h3>"<<html(key)<<"</h3><small>"<<html(r.kind+" / "+r.target+" / "+r.basis)<<"</small></div><span class='pill "<<(health=="OVER"?"over":health=="WITHIN LIMITS"?"ok":"unknown")<<"'>"<<html(health)<<"</span></div><div class='metrics'><div><small>Image</small><b>"<<r.flash<<" B</b></div><div><small>Change vs prior comparable</small><b>"<<delta<<" B</b></div><div><small>Writable allocation</small><b>"<<r.writable<<" B</b></div></div>";
            U maximum=1;for(auto& [_,v]:vec)maximum=max(maximum,v.flash);
            body<<"<div class='trend' aria-label='Image size history; gaps mean incompatible or missing data'>";
            for(size_t n=0;n<vec.size();n++){auto& [id,v]=vec[n];bool disconnected=n>0&&!compatible(vec[n-1].second,v);
                body<<"<span class='bar "<<(disconnected?"gap":"")<<"' title=\""<<html(id+": "+to_string(v.flash)+" B")<<"\" style='height:"<<max(3.,100.*double(v.flash)/double(maximum))<<"%'></span>";
            }
            body<<"</div><small>Last "<<vec.size()<<" recorded builds for this target</small>";
            if(r.slot||!r.regions.empty()){
                body<<"<div class='regions'>";
                if(r.slot)body<<"<div><span>Application partition</span><strong>"<<r.flash<<" / "<<r.slot<<" B</strong></div>";
                for(auto& [name,v]:r.regions)body<<"<div><span>"<<html(name+" · "+v.mode)<<"</span><strong class='"<<(v.span>v.capacity?"danger":"")<<"'>"<<v.span<<" / "<<v.capacity<<" B</strong></div>";
                body<<"</div>";
            }
            body<<"<details><summary>Revision history and largest symbol changes</summary><div class='scroll'><table><thead><tr><th>Revision</th><th>Image B</th><th>Writable B</th></tr></thead><tbody>";
            for(auto it=vec.rbegin();it!=vec.rend();++it)body<<"<tr><td>"<<html(it->first)<<"</td><td>"<<it->second.flash<<"</td><td>"<<it->second.writable<<"</td></tr>";
            body<<"</tbody></table></div>";
            if(prev&&compatible(*prev,r)&&!prev->symbols.empty()&&!r.symbols.empty()){
                auto d=deltas(prev->symbols,r.symbols);body<<"<ul>";
                for(size_t n=0;n<min<size_t>(8,d.size());n++)body<<"<li>"<<html(d[n].first)<<" <b>"<<showpos<<d[n].second<<noshowpos<<" B</b></li>";
                body<<"</ul>";
            }else body<<"<p>Comparable symbol evidence unavailable.</p>";
            body<<"</details></article>";
        }body<<"</section>";
    }
    check(projects>0,"No recorded fleet builds");
    ostringstream o;
    o<<R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="referrer" content="no-referrer"><meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; base-uri 'none'; form-action 'none'"><title>Snipfit Fleet · Firmware governance</title><style>
:root{font:14px/1.55 system-ui,sans-serif;color:#e7ece8;background:#101412;color-scheme:dark}*{box-sizing:border-box}body{margin:0 auto;max-width:1250px;padding:36px 24px}h1{font-size:clamp(2rem,4vw,3.4rem);letter-spacing:-.055em;line-height:1.1;margin:10px 0}h2,h3,p{margin:0}h2{font-size:24px;letter-spacing:-.04em}h3{font-size:17px;overflow-wrap:anywhere}p,small{color:#9aa9a0}header{border-bottom:1px solid #34403a;padding-bottom:24px}.brand{color:#b2ef75;font-weight:750;letter-spacing:.05em}.kpis{display:grid;grid-template-columns:repeat(4,1fr);gap:12px;margin:24px 0}.kpi,.target{background:#19211d;border:1px solid #34403a;border-radius:12px;padding:16px}.kpi b{display:block;font-size:32px;letter-spacing:-.05em;font-variant-numeric:tabular-nums}.toolbar,.project-head,.target-head{display:flex;justify-content:space-between;gap:12px;align-items:center}.toolbar{margin:24px 0;flex-wrap:wrap}input,select{background:#19211d;color:inherit;border:1px solid #405047;border-radius:8px;padding:10px 12px;font:inherit}input{flex:1;min-width:160px}.project{margin:30px 0;border-top:1px solid #34403a;padding-top:22px}.project-head{margin-bottom:16px;align-items:flex-start}.stack{text-align:right;max-width:48%}.stack small{display:block;margin-top:5px}.target{margin:10px 0}.pill{border-radius:30px;display:inline-block;padding:4px 10px;font-size:11px;font-weight:700;white-space:nowrap}.ok{color:#b2ef75;background:#253622}.over{color:#ffb0a1;background:#462824}.unknown{color:#ffdca1;background:#463b27}.metrics{display:grid;grid-template-columns:repeat(3,1fr);gap:12px;margin:24px 0 12px}.metrics b{display:block;font-size:22px;font-variant-numeric:tabular-nums}.trend{height:65px;border-bottom:1px solid #34403a;display:flex;align-items:flex-end;gap:3px}.bar{flex:1;max-width:36px;background:#b2ef75;opacity:.8;border-radius:2px 2px 0 0}.bar.gap{background:#e4ac61}.regions{margin:16px 0;display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:8px}.regions div{padding:10px;background:#131916;border-radius:8px;display:flex;justify-content:space-between;gap:10px;flex-wrap:wrap}.danger{color:#ff917c}summary{cursor:pointer;color:#b2ef75}details{border-top:1px solid #34403a;padding-top:14px;margin-top:16px}.scroll{overflow:auto}table{width:100%;border-collapse:collapse;margin:12px 0}td,th{border-bottom:1px solid #34403a;padding:8px;text-align:left}td{overflow-wrap:anywhere}li{overflow-wrap:anywhere}footer{border-top:1px solid #34403a;color:#9aa9a0;padding-top:20px}code{overflow-wrap:anywhere}[hidden]{display:none!important}@media(max-width:650px){body{padding:24px 14px}.kpis{grid-template-columns:1fr 1fr}.project-head,.target-head{flex-wrap:wrap}.stack{text-align:left;max-width:100%}.metrics{grid-template-columns:1fr 1fr}.metrics b{font-size:19px}}
</style></head><body><header><div class="brand">SNIPFIT / FLEET</div><h1>Firmware memory governance</h1><p>Recorded build artifacts. Compare boards and repositories without sending firmware to a service.</p></header><div class="kpis">)HTML";
    for(auto [label,v]:vector<pair<string,U>>{{"Projects",projects},{"Current targets",targets},{"Recorded revisions",builds},{"Targets needing review",warnings}})o<<"<div class='kpi'><small>"<<label<<"</small><b>"<<v<<"</b></div>";
    o<<"</div><p>"<<stackMeasured<<" / "<<projects<<" projects attached a stack snapshot to their latest revision.</p>";
    o<<R"HTML(<div class="toolbar"><input id="query" aria-label="Filter repositories or targets" placeholder="Search repositories or targets"><select id="health" aria-label="Filter status"><option value="">All statuses</option><option value="OVER">Over limit</option><option value="WITHIN LIMITS">Within limits</option><option value="NO REGION LIMIT">No region limit</option><option value="POLICY CHANGED">Policy changed</option><option value="CONFIG CHANGED">Configuration changed</option><option value="NOT IN LATEST">Missing latest target</option></select></div><main>)HTML"<<body.str()<<R"HTML(</main><footer>Generated locally from immutable revision records. Limits apply only to the supplied snapshot policies and compiled artifacts. Stack estimates are not measured peaks. This report is not an access-control system; publish only through your existing private infrastructure.</footer><script>
const q=document.getElementById('query'),h=document.getElementById('health');function filter(){let term=q.value.trim().toLowerCase();for(const p of document.querySelectorAll('.project')){let any=false;for(const t of p.querySelectorAll('.target')){t.hidden=!( (!term||p.dataset.project.toLowerCase().includes(term)||t.textContent.toLowerCase().includes(term))&&(!h.value||t.dataset.health===h.value));any=any||!t.hidden}p.hidden=!any}}q.addEventListener('input',filter);h.addEventListener('change',filter);
</script></body></html>)HTML";
    auto tmp=out;tmp+=".tmp";check(!fs::exists(tmp)&&!fs::is_symlink(out),"Unsafe dashboard destination or pending temporary file");
    ofstream f(tmp);f<<o.str();f.close();check(bool(f),"Cannot write fleet output");
    fs::rename(tmp,out);cout<<"Wrote "<<out<<" for "<<projects<<" projects and "<<targets<<" current targets\n";return 0;
}
