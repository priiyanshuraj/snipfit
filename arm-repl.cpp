// SPDX-License-Identifier: Apache-2.0
// Minimal Cortex-M4 user-mode harness. Execute the linked interpreter from main.
// Model the STM32 USART ready/data registers only. No clocks or physical board.
#include <unicorn/unicorn.h>
#include <elf.h>
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
#include <cstring>
#include <stdexcept>
using namespace std;
static const string input="print(6*7)\rprint(123+456)\rprint(91-28)\r";
static string output;
static size_t pos;
static void checked(uc_err e){if(e!=UC_ERR_OK)throw runtime_error(uc_strerror(e));}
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
int main(int argc,char** argv)try{
    if(argc!=3)throw runtime_error("Expected firmware.elf and main address");
    ifstream f(argv[1],ios::binary);
    Elf32_Ehdr h{};
    if(!f.read((char*)&h,sizeof h)||memcmp(h.e_ident,ELFMAG,4)||h.e_machine!=EM_ARM ||
       h.e_phentsize!=sizeof(Elf32_Phdr)||h.e_phnum>128)throw runtime_error("Invalid ARM program");
    uc_engine *u=nullptr;
    checked(uc_open(UC_ARCH_ARM,(uc_mode)(UC_MODE_THUMB|UC_MODE_MCLASS),&u));
    checked(uc_mem_map(u,0x08000000,1024*1024,UC_PROT_ALL));
    checked(uc_mem_map(u,0x20000000,128*1024,UC_PROT_ALL));
    checked(uc_mem_map(u,0x40000000,0x20000,UC_PROT_READ|UC_PROT_WRITE));
    for(unsigned i=0;i<h.e_phnum;i++){
        Elf32_Phdr p{};
        f.seekg(h.e_phoff+sizeof(p)*i);
        if(!f.read((char*)&p,sizeof p))throw runtime_error("Truncated header");
        if(p.p_type!=PT_LOAD || !p.p_filesz)continue;
        if(p.p_filesz>1024*1024)throw runtime_error("Bad segment");
        vector<char> data(p.p_filesz);
        f.seekg(p.p_offset);
        if(!f.read(data.data(),data.size()))throw runtime_error("Truncated image");
        checked(uc_mem_write(u,p.p_vaddr,data.data(),data.size()));
        if(p.p_vaddr!=p.p_paddr)checked(uc_mem_write(u,p.p_paddr,data.data(),data.size()));
    }
    uint32_t vectors[2]{};
    checked(uc_mem_read(u,0x08000000,vectors,sizeof vectors));
    if(vectors[0]<0x20000000 || vectors[0]>0x20020000 || !(vectors[1]&1) ||
       vectors[1]<0x08000001 || vectors[1]>=0x08100000)throw runtime_error("Invalid initial stack or Thumb reset address");
    uc_hook hook;
    checked(uc_hook_add(u,&hook,UC_HOOK_MEM_READ|UC_HOOK_MEM_WRITE,(void*)serial,nullptr,0x40000000,0x4001ffff));
    uint32_t sp=0x2001fff0;
    checked(uc_reg_write(u,UC_ARM_REG_SP,&sp));
    auto status=uc_emu_start(u,stoul(argv[2],nullptr,16)|1,0,5000000,20000000);
    uint32_t pc=0;uc_reg_read(u,UC_ARM_REG_PC,&pc);
    uc_close(u);
    cerr<<"REPL input="<<pos<<" pc=0x"<<hex<<pc<<" "<<uc_strerror(status)<<"\n"<<output.substr(0,512)<<"\n";
    if(status!=UC_ERR_OK || pos!=input.size() || !output.ends_with(">>> "))return 1;
    auto start=output.find(">>> ");
    if(start==string::npos)return 1;
    string transcript=output.substr(start);
    for(auto expected:{"\n42\r","\n579\r","\n63\r"})if(transcript.find(expected)==string::npos)return 1;
    cout<<transcript;
    return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';return 1;}
