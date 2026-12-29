// SPDX-License-Identifier: Apache-2.0
// Minimal Cortex-M4 emulation harness. Start at the loaded Thumb reset vector.
// Model clock readiness and USART registers. No physical timing claims.
#include <unicorn/unicorn.h>
#include <elf.h>
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
#include <cstring>
#include <stdexcept>
using namespace std;
static string input;
static string expected;
static void query(string expression, int value) {
    input+="print("+expression+")\r";
    expected+=to_string(value)+"\n";
}
static string output;
static size_t pos;
static void checked(uc_err e){if(e!=UC_ERR_OK)throw runtime_error(uc_strerror(e));}
static bool missing(uc_engine*,uc_mem_type,uint64_t addr,int,int64_t,void*){
    cerr<<"Unmapped 0x"<<hex<<addr<<"\n";return false;
}
// Acknowledge STM32F4 oscillator and PLL enables while the reset code waits.
// This models ready states only, without claiming oscillator timing.
static void clocks(uc_engine* u,uc_mem_type,uint64_t addr,int,int64_t,void*){
    uint32_t v=0;
    uc_mem_read(u,addr,&v,4);
    if(addr==0x40023800)v|=((v|1)&0x15050001)<<1;
    if(addr==0x40023808)v=(v&~12u)|((v&3)<<2);
    uc_mem_write(u,addr,&v,4);
}
static void serial(uc_engine* u,uc_mem_type type,uint64_t addr,int size,int64_t value,void*){
    auto reg=addr&0x3ff;
    if(type==UC_MEM_READ){
        uint32_t data=0;
        if(reg==0)data=0xc0|(pos<input.size()?0x20:0);
        if(reg==4 && pos<input.size())data=(unsigned char)input[pos++];
        if(size<=4)uc_mem_write(u,addr,&data,size);
    } else if(reg==4)output+=char(value);
    if(output.size()>4096 || (pos==input.size() && output.ends_with(">>> ")))uc_emu_stop(u);
}
static int scenario(const char* file);
int main(int argc,char** argv)try{
    if(argc!=2)throw runtime_error("Expected firmware.elf");
    auto run=[&]{
        if(scenario(argv[1]))throw runtime_error("REPL check failed");
        input.clear();output.clear();expected.clear();pos=0;
    };
    query("6*7",42);query("123+456",579);query("91-28",63);run();
    for(int i=1;i<=16;i++) {
        string n=to_string(i);
        query("("+n+"*37+11)%97",(i*37+11)%97);
        query("("+n+"<<3)^19",(i<<3)^19);
        query("("+n+"*"+n+")//3",i*i/3);run();
    }
    query("[3,5,7][1]",5);query("len('snipfit')",7);
    query("(7,19,23)[1]",19);run();
    cerr<<"54 REPL results verified across 18 resets\n";
    return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';return 1;}
static int scenario(const char* file){
    ifstream f(file,ios::binary);
    Elf32_Ehdr h{};
    if(!f.read((char*)&h,sizeof h)||memcmp(h.e_ident,ELFMAG,4)||h.e_machine!=EM_ARM ||
       h.e_phentsize!=sizeof(Elf32_Phdr)||h.e_phnum>128)throw runtime_error("Invalid ARM program");
    uc_engine *u=nullptr;
    checked(uc_open(UC_ARCH_ARM,(uc_mode)(UC_MODE_THUMB|UC_MODE_MCLASS),&u));
    checked(uc_mem_map(u,0x08000000,1024*1024,UC_PROT_ALL));
    checked(uc_mem_map(u,0x20000000,128*1024,UC_PROT_ALL));
    checked(uc_mem_map(u,0x40000000,0x30000,UC_PROT_READ|UC_PROT_WRITE));
    // The port configures the Cortex-M system control block during reset.
    checked(uc_mem_map(u,0xe000e000,0x1000,UC_PROT_READ|UC_PROT_WRITE));
    for(unsigned i=0;i<h.e_phnum;i++){
        Elf32_Phdr p{};
        f.seekg(h.e_phoff+sizeof(p)*i);
        if(!f.read((char*)&p,sizeof p))throw runtime_error("Truncated header");
        if(p.p_type!=PT_LOAD || !p.p_filesz)continue;
        if(p.p_filesz>1024*1024)throw runtime_error("Bad segment");
        vector<char> data(p.p_filesz);
        f.seekg(p.p_offset);
        if(!f.read(data.data(),data.size()))throw runtime_error("Truncated image");
        checked(uc_mem_write(u,p.p_paddr,data.data(),data.size()));
    }
    uint32_t vectors[2]{};
    checked(uc_mem_read(u,0x08000000,vectors,sizeof vectors));
    if(vectors[0]<0x20000000 || vectors[0]>0x20020000 || !(vectors[1]&1) ||
       vectors[1]<0x08000001 || vectors[1]>=0x08100000)throw runtime_error("Invalid initial stack or Thumb reset address");
    uc_hook fault,hook,clock;
    checked(uc_hook_add(u,&clock,UC_HOOK_MEM_READ,(void*)clocks,nullptr,0x40023800,0x4002380b));
    checked(uc_hook_add(u,&fault,UC_HOOK_MEM_UNMAPPED,(void*)missing,nullptr,1,0));
    checked(uc_hook_add(u,&hook,UC_HOOK_MEM_READ|UC_HOOK_MEM_WRITE,(void*)serial,nullptr,0x40011000,0x40011007));
    uint32_t sp=vectors[0];
    checked(uc_reg_write(u,UC_ARM_REG_SP,&sp));
    auto status=uc_emu_start(u,vectors[1],0,8000000,150000000);
    uint32_t pc=0;uc_reg_read(u,UC_ARM_REG_PC,&pc);
    uc_close(u);
    if(status!=UC_ERR_OK || pos!=input.size() || !output.ends_with(">>> ") || output.find("Error")!=string::npos)
        cerr<<"REPL input="<<pos<<" pc=0x"<<hex<<pc<<" "<<uc_strerror(status)<<"\n"<<output.substr(0,512)<<"\n";
    if(status!=UC_ERR_OK || pos!=input.size() || !output.ends_with(">>> "))return 1;
    auto start=output.find(">>> ");
    if(start==string::npos)return 1;
    string transcript=output.substr(start);
    if(transcript.find("Error")!=string::npos)return 1;
    size_t off=0;
    for(size_t i=0,j;i<expected.size();i=j+1){
        j=expected.find('\n',i);
        string want="\n"+expected.substr(i,j-i)+"\r\n>>> ";
        auto hit=transcript.find(want,off);
        if(hit==string::npos){cerr<<"Missing result "<<expected.substr(i,j-i)<<"\n";return 1;}
        off=hit+want.size();
    }
    cout<<transcript;
    return 0;
}
