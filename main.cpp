// SPDX-License-Identifier: Apache-2.0
#include "quick.hpp"
#include "stack.hpp"
#include "pr.hpp"
#include "serial.hpp"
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
  snipfit pr snapshot ROOT [--adapter auto|zephyr|esp-idf|platformio|stm32cube|elf] [--target ID] [--regions FILE] [--out FILE]
  snipfit pr compare BASE HEAD [--max-growth BYTES] [--max-writable-growth BYTES] [--flash-limit BYTES] [--writable-limit BYTES] [--summary FILE] [--json FILE]
  snipfit pr optimize PROFILE --out DIR [--max-trials N]
  snipfit pr record SNAPSHOT HISTORY_DIR REVISION [--stack STACK.tsv]
  snipfit pr history HISTORY_DIR --out REPORT.html
  snipfit stack BUILD [--frame-limit BYTES] [--policy FILE] [--json FILE] [--snapshot FILE] [--summary FILE]
  snipfit pr fleet FLEET_DIR --out REPORT.html
  snipfit serial PORT BAUD    Lab adapter for a dedicated SNIPFIT/1 controller
  snipfit discover [FILE.fit]  Preview candidates without running build commands
  snipfit recover 10% [FILE.fit] --method guided --strict --max-trials 32
  snipfit recover 32KiB [FILE.fit] [--preview] [--max-trials N] [--smallest]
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
                       [--method group|single|exhaustive|guided]
Use --hardware to run a declared lab probe. --draft-pr BASE pushes a confirmed
patch to origin and opens a GitHub draft via gh. Neither happens by default.
recover runs trusted project commands unless --preview is supplied.
Sizes are bytes, 0x hex, KiB or MiB. Fit previews unless --run is given.
--run executes trusted project commands against copies of Git HEAD.
)"; return 0;
    }
    if(!a.empty() && a[0]=="stack") return sf::stack::command(a);
    if(!a.empty() && a[0]=="pr") return pr::command(a);
    if(a.size()==1 && a[0]=="demo") return demo();
    if(a.size()==1 && a[0]=="init") return initProfile();
    if(a.size()==3 && a[0]=="serial") return serialProbe(a[1],number(a[2]));
    bool automatic=!a.empty() && (a.front()=="discover" || a.front()=="recover");
    bool discovery=automatic && a.front()=="discover";
    if(discovery && a.size()==1 && !fs::is_regular_file("snipfit.fit")){
        Solver scan(Profile{},"group",12,0);
        scan.automatic=true;
        return scan.solve(false,"");
    }
    U goal=0, percent=0;
    if(automatic) {
        if(!discovery){
            check(a.size()>1,"Use recover 32KiB or recover 10%");
            if(a[1].ends_with("%")){
                auto digits=a[1].substr(0,a[1].size()-1);
                check(digits.find_first_not_of("0123456789")==string::npos &&
                      (percent=number(digits))>0 && percent<=100,"Use a whole percentage from 1 to 100");
            }else check((goal=number(a[1]))>0,"Expected positive recovery target");
            a.erase(a.begin()+1);
        }
        a.front()="fit";
    }
    simplify(a);
    if(a[0]=="--version") { cout<<"snipfit 1.7.0-dev\n"; return 0; }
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
        string method="group"; bool execute=automatic&&!discovery,hardware=false,smallest=false,strict=false; U cap=12,recover=goal;
        string base;
        for(size_t i=2;i<a.size();++i) {
            if(a[i]=="--run" && !automatic) execute=true;
            else if(a[i]=="--preview" && automatic)execute=false;
            else if(a[i]=="--strict")strict=true;
            else if(a[i]=="--smallest")smallest=true;
            else if(a[i]=="--hardware") hardware=true;
            else if(a[i]=="--draft-pr" && i+1<a.size())base=a[++i];
            else if(a[i]=="--max-trials" && i+1<a.size()) cap=number(a[++i]);
            else if(a[i]=="--method" && i+1<a.size()) method=a[++i];
            else if(a[i]=="--recover" && !automatic && i+1<a.size()) recover=number(a[++i]);
            else throw runtime_error("Unknown or missing option: "+a[i]);
        }
        check(cap>0 && cap<=65536,"Choose 1..65536 trials");
        check(method=="group" || method=="single" || method=="exhaustive" || method=="guided","Unknown method");
        Solver solver(Profile(a[1]),method,cap,recover);
        solver.strict=strict;solver.percent=percent;solver.smallest=smallest || method=="guided";solver.automatic=automatic;solver.hardware=hardware;solver.prBase=base;
        return solver.solve(execute,a[1]);
    }
    throw runtime_error("Invalid arguments. Try snipfit --help");
} catch(const exception& e) { cerr<<"snipfit: "<<e.what()<<'\n'; return 3; }
