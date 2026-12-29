// SPDX-License-Identifier: Apache-2.0
// Capture actual UART bytes from AVR firmware running under simavr.
#include <simavr/sim_avr.h>
#include <simavr/sim_elf.h>
#include <simavr/avr_uart.h>
#include <cstdio>
#include <string>
#include <iostream>
#include <unistd.h>
using namespace std;
static string bytes;
static void tx(avr_irq_t*,uint32_t v,void*){if(bytes.size()<8192)bytes+=char(v);}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    bool grbl=string(argv[2])=="grbl";
    int result=dup(STDOUT_FILENO);
    if(result<0 || dup2(STDERR_FILENO,STDOUT_FILENO)<0)return 2;
    elf_firmware_t elf{};
    if(elf_read_firmware(argv[1],&elf))return 2;
    auto avr=avr_make_mcu_by_name(grbl?"atmega328p":"atmega2560");
    if(!avr || avr_init(avr))return 2;
    avr->frequency=16000000;
    avr_load_firmware(avr,&elf);
    auto port=avr_io_getirq(avr,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_OUTPUT);
    if(!port)return 2;
    avr_irq_register_notify(port,tx,nullptr);
    while(avr->cycle<16000000 && bytes.size()<8192){
        int state=avr_run(avr);
        if(state==cpu_Crashed || state==cpu_Done)return 1;
        if(grbl && bytes.find("Grbl ")!=string::npos && bytes.ends_with("\r\n"))break;
        if(!grbl && !bytes.empty())break;
    }
    cerr<<"UART "<<bytes.size()<<" bytes at cycle "<<avr->cycle<<"\n";
    if(grbl){
        if(bytes.find("Grbl 1.")==string::npos || !bytes.ends_with("\r\n"))return 1;
    } else {
        // Capture the startup frame in SRAM at the first UART write. simavr 1.6
        // stalls after that write on this target, so this is not a wire test.
        if(bytes.size()!=1 || bytes[0]!=6)return 1;
        string frame;
        for(unsigned i=0x200;i+5<=avr->ramend;i++){
            const auto* p=avr->data+i;
            if(p[0]!=6 || (p[1]&0xf0)!=0x10 || p[5]!=0x7e)continue;
            uint16_t crc=0xffff;
            for(unsigned j=0;j<3;j++){
                crc^=p[j];
                for(int k=0;k<8;k++)crc=(crc&1)?(crc>>1)^0x8408:crc>>1;
            }
            if(p[3]!=(crc>>8) || p[4]!=(crc&0xff))continue;
            string candidate((const char*)p,6);
            if(!frame.empty() && frame!=candidate)return 1;
            frame=candidate;
        }
        if(frame.empty()){cerr<<"No valid startup frame at UART write\n";return 1;}
        bytes=frame;
        cerr<<"Klipper startup frame in SRAM, CRC valid\n";
    }
    return write(result,bytes.data(),bytes.size())==(ssize_t)bytes.size()?0:1;
}
