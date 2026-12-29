// SPDX-License-Identifier: Apache-2.0
#include "quick.hpp"
using namespace sf;

static int history(const string& path,U limit) {
    istringstream in(readFile(path));
    string id,value,line;
    bool prev=false; size_t n=0,over=0;
    while(getline(in,line)) {
        if(line.empty() || line.front()=='#') continue;
        istringstream row(line);
        string extra;
        check(bool(row>>id>>value) && !(row>>extra),"Expected REVISION BYTES per line");
        bool bad=number(value)>limit;
        if(n==0 || bad!=prev)
            cout<<id<<" "<<value<<" "<<(bad?"OVER":"FIT")<<'\n';
        prev=bad; over+=bad; ++n;
    }
    check(n>0,"Empty history");
    cout<<over<<" over budget out of "<<n<<" recorded builds\n"; return prev?1:0;
}
int main(int argc,char** argv) try {
    vector<string> a(argv+1,argv+argc);
    if(!a.empty() && (a[0]=="--help" || a[0]=="help" || a[0]=="-h")) {
        cout<<R"(Snipfit | local firmware memory experiments
  snipfit demo                Build the bundled virtual firmware
  snipfit [FILE.elf|DIR]      Inspect a file or discover a single ELF
  snipfit A.elf B.elf         Compare two builds
  snipfit init                Guided setup from an existing ELF
  snipfit fit                 Preview snipfit.fit
  snipfit run [FILE.fit]      Execute a trusted profile
  snipfit inspect FIRMWARE.elf
  snipfit check FIRMWARE.elf FLASH_ORIGIN LIMIT RAM_ORIGIN LIMIT --json|--text
  snipfit diff BEFORE.elf AFTER.elf
  snipfit why LINKER.map SYMBOL
  snipfit history HISTORY.txt FLASH_LIMIT
  snipfit fit PROFILE [--run] [--max-trials N] [--recover 5KiB]
                       [--method group|single|exhaustive]
Sizes are bytes, 0x hex, KiB or MiB. Fit previews unless --run is given.
--run executes trusted project commands against copies of Git HEAD.
)"; return 0;
    }
    if(a.size()==1 && a[0]=="demo") return demo();
    if(a.size()==1 && a[0]=="init") return initProfile();
    simplify(a);
    if(a[0]=="--version") { cout<<"snipfit 1.1.0\n"; return 0; }
    if(a[0]=="check" && a.size()==7) {
        Image img(a[1]);
        U f=img.flash.span(number(a[2])),r=img.ram.span(number(a[4]));
        U fl=number(a[3]),rl=number(a[5]);
        check(a[6]=="--json" || a[6]=="--text","Specify --text or --json");
        bool uncertain=false;
        for(auto& n:img.notes) if(n!="No usable symbols") uncertain=true;
        bool fits=f<=fl && r<=rl;
        string status=uncertain?"INCOMPLETE":(fits?"FIT":"OVER");
        if(a[6]=="--json")
            cout<<"{\"status\":"<<json(status)<<",\"flash\":"<<f<<",\"ram\":"<<r
                <<",\"flash_limit\":"<<fl<<",\"ram_limit\":"<<rl<<"}\n";
        else cout<<status<<"  FLASH "<<f<<"/"<<fl<<"  RAM "<<r<<"/"<<rl<<"\n";
        return uncertain?2:(fits?0:1);
    }
    if(a[0]=="inspect" && a.size()==2) {
        Image img(a[1]); img.show(); changes(nullptr,img);
        return img.notes.empty()?0:2;
    }
    if(a[0]=="diff" && a.size()==3) {
        Image prev(a[1]),now(a[2]); changes(&prev,now);
        return prev.notes.empty() && now.notes.empty()?0:2;
    }
    if(a[0]=="why" && a.size()==3) return why(a[1],a[2]);
    if(a[0]=="history" && a.size()==3) return history(a[1],number(a[2]));
    if(a[0]=="fit" && a.size()>=2) {
        string method="group"; bool execute=false; U cap=12,recover=0;
        for(size_t i=2;i<a.size();++i) {
            if(a[i]=="--run") execute=true;
            else if(a[i]=="--max-trials" && i+1<a.size()) cap=number(a[++i]);
            else if(a[i]=="--method" && i+1<a.size()) method=a[++i];
            else if(a[i]=="--recover" && i+1<a.size()) recover=number(a[++i]);
            else throw runtime_error("Unknown or missing option: "+a[i]);
        }
        check(cap>0 && cap<=65536,"Choose 1..65536 trials");
        check(method=="group" || method=="single" || method=="exhaustive","Unknown method");
        return Solver(Profile(a[1]),method,cap,recover).solve(execute,a[1]);
    }
    throw runtime_error("Invalid arguments. Try snipfit --help");
} catch(const exception& e) { cerr<<"snipfit: "<<e.what()<<'\n'; return 3; }
