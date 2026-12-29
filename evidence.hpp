// SPDX-License-Identifier: Apache-2.0
#pragma once
// Included inside Solver. The runner owns device selection and measurement.
// Snipfit never opens a port or flashes a device on its own.
void sampleProbe(Result& r,const fs::path& dir,unsigned mask,size_t id,unsigned sample) {
    const auto checksum=tmp.root/"checksum";
    check(!run("sha256sum "+quote(dir/profile.elf)+" >"+quote(checksum)),"Missing sha256sum");
    r.digest=readFile(checksum).substr(0,64);
    auto nonce=tmp.root.filename().string()+"-"+to_string(id)+"-"+r.board+"-"+to_string(sample);
    auto output=out/(nonce+".probe");
    auto cmd="cd "+quote(dir)+" && SNIP_BOARD="+quote(r.board)+" SNIP_ELF="+quote(profile.elf)+
        " SNIP_SHA256="+quote(r.digest)+" SNIP_NONCE="+quote(nonce)+" SNIP_COMMIT="+quote(commit)+
        " SNIP_SAMPLE="+to_string(sample)+" SNIP_MASK="+to_string(mask)+" timeout -k 3 "+to_string(profile.seconds)+
        " sh -ec "+quote(profile.probe)+" >"+quote(output)+" 2>>"+quote(out/r.log);
    int code=run(cmd);
    if(code){r.status=code==124 || code==137?"TIMEOUT":"PROBE_FAILED";return;}
    try {
        istringstream in(readFile(output,65536));string line;
        map<string,string> entries;
        while(getline(in,line)) {
            istringstream field(line);string k,v,extra;
            field>>k>>v;
            check(safeName(k) && safeName(v) && !(field>>extra) && entries.emplace(k,v).second,
                  "Invalid or duplicate probe field");
        }
        check(entries.size()==4+profile.limits.size() && entries.at("board")==r.board &&
              entries.at("nonce")==nonce && entries.at("sha256")==r.digest,
              "Wrong board, ELF digest, trial nonce or field count");
        r.device=entries.at("device");
        for(auto& [k,maxValue]:profile.limits) {
            string v=entries.at(k);
            check(v.find_first_not_of("0123456789")==string::npos,"Invalid metric "+k);
            r.metrics[k]=number(v);
            if(r.metrics[k]>maxValue)r.status="LIMIT_EXCEEDED";
        }
    } catch(const exception& e) {
        r.status="INVALID_PROBE";
        ofstream(out/r.log,ios::app)<<"Missing or invalid probe evidence: "<<e.what()<<"\n";
    }
}
void measure(Result& r,const fs::path& dir,unsigned mask,size_t id){
    // Use the worst observed sample, never the most favorable measurement.
    for(unsigned sample=1;sample<=profile.samples;sample++){
        auto one=r;one.metrics.clear();
        sampleProbe(one,dir,mask,id,sample);
        if(one.status!="PASS"){r=move(one);return;}
        if(sample>1 && (r.device!=one.device || r.digest!=one.digest)){
            r.status="INVALID_PROBE";r.reason="Device or image changed between samples";return;
        }
        r.device=one.device;r.digest=one.digest;
        for(auto& [name,v]:one.metrics)r.metrics[name]=max(r.metrics[name],v);
    }
    if(profile.growth.empty())return;
    if(id==0){
        labBaseline[r.board]=r;
        return;
    }
    const auto& base=labBaseline.at(r.board);
    if(r.device!=base.device){r.status="INVALID_PROBE";r.reason="Baseline and trial devices differ";return;}
    for(auto& [key,percent]:profile.growth){
        auto ref=base.metrics.at(key),v=r.metrics.at(key);
        auto permitted=ref/100*percent+ref%100*percent/100;
        if(v>ref && v-ref>permitted){
            r.status="METRIC_REGRESSION";
            r.reason=key+" exceeded "+to_string(percent)+"% allowed growth from "+to_string(ref);
            return;
        }
    }
}
void draftPR(){
    check(safeName(prBase),"Use a simple branch name for --draft-pr");
    check(run("gh auth status >/dev/null 2>&1")==0,"Sign in to GitHub CLI first");
    const string branch="snipfit/"+commit.substr(0,10)+"-"+tmp.root.filename().string();
    auto review=tmp.root/"review";
    check(!run("git worktree add -q --detach "+quote(review)+" "+quote(commit)),"Cannot create review worktree");
    string prefix="cd "+quote(review)+" && ";
    int result=run(prefix+"git apply --index "+quote(out/"fit.patch")+
        " && git commit -qm 'Fit firmware within board budgets' && git push origin HEAD:refs/heads/"+
        quote(branch)+" && gh pr create --draft --base "+quote(prBase)+" --head "+quote(branch)+
        " --title 'Fit firmware within board budgets' --body-file "+quote(out/"review.md"));
    int cleanup=run("git worktree remove --force "+quote(review));
    check(!result && !cleanup,"Draft creation or cleanup failed. Check "+branch+" and the local report.");
}
