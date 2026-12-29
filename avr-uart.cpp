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
    // On simavr 1.6 an already-empty UART can miss its level interrupt.
    // Reassert only when both the hardware empty bit and its IRQ enable are set.
    // The AVR firmware still supplies every byte and handles the interrupt.
    avr_int_vector_t *empty=nullptr;
    for(unsigned i=0;i<avr->interrupts.vector_count;++i){
        auto v=avr->interrupts.vector[i];
        if(v && v->enable.reg==0xc1 && v->enable.bit==5)empty=v;
    }
    uint64_t next=0;
    unsigned events=0;
    while(avr->cycle<16000000 && bytes.size()<8192){
        int state=avr_run(avr);
        if(state==cpu_Crashed || state==cpu_Done)return 1;
        if(!grbl && empty && avr->cycle>=next && !bytes.empty() && (avr->data[0xc0]&32) &&
           (avr->data[0xc1]&32) && !empty->pending && avr->sreg[S_I]){
            avr_raise_interrupt(avr,empty);
            ++events;
            next=avr->cycle+1024;
        }
        if(grbl && bytes.find("Grbl ")!=string::npos && bytes.ends_with("\r\n"))break;
        if(!grbl && bytes.size()>=5 && (unsigned char)bytes.back()==0x7e)break;
    }
    cerr<<"UART "<<bytes.size()<<" bytes at cycle "<<avr->cycle<<"\n";
    cerr<<"empty events "<<events<<" PC="<<hex<<avr->pc<<" UCSR0A="<<unsigned(avr->data[0xc0])<<" UCSR0B="<<unsigned(avr->data[0xc1])<<" TX:";
    for(unsigned char a:bytes)cerr<<" "<<int(a);
    cerr<<"\n";
    if(grbl){
        if(bytes.find("Grbl 1.")==string::npos || !bytes.ends_with("\r\n"))return 1;
    } else if(bytes.size()<5 || bytes.size()!=(unsigned char)bytes[0] || bytes.back()!=0x7e)return 1;
    return write(result,bytes.data(),bytes.size())==(ssize_t)bytes.size()?0:1;
}
