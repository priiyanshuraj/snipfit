// SPDX-License-Identifier: Apache-2.0
// Validate serial exchanges on actual AVR instructions via simavr.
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
    string kind=argv[2];
    int result=dup(STDOUT_FILENO);
    if(result<0 || dup2(STDERR_FILENO,STDOUT_FILENO)<0)return 2;
    elf_firmware_t elf{};
    if(elf_read_firmware(argv[1],&elf))return 2;
    auto avr=avr_make_mcu_by_name("atmega328p");
    if(!avr || avr_init(avr))return 2;
    avr->frequency=16000000;
    avr_load_firmware(avr,&elf);
    auto port=avr_io_getirq(avr,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_OUTPUT);
    auto rx=avr_io_getirq(avr,AVR_IOCTL_UART_GETIRQ('0'),UART_IRQ_INPUT);
    if(!port || !rx)return 2;
    avr_irq_register_notify(port,tx,nullptr);
    auto advance=[&](uint64_t cycles){
        auto end=avr->cycle+cycles;
        while(avr->cycle<end){
            int s=avr_run(avr);
            if(s==cpu_Crashed || s==cpu_Done || bytes.size()>=8192)exit(1);
        }
    };
    auto ask=[&](string query,string expected){
        auto from=bytes.size();
        for(unsigned char b:query){avr_raise_irq(rx,b);advance(20000);}
        advance(420000);
        if(bytes.substr(from).find(expected)==string::npos){
            cerr<<"UART ctrl "<<unsigned(avr->data[0xc1])<<" pc "<<avr->pc<<" bytes "<<bytes.size()<<" initial "<<bytes.substr(0,45)<<"\n";
            cerr<<"Response mismatch, request and response (hex):";
            for(unsigned char b:query)cerr<<" "<<hex<<int(b);
            cerr<<" ->";
            for(unsigned char b:bytes.substr(from,160))cerr<<" "<<hex<<int(b);
            cerr<<"\n";exit(1);
        }
    };
    if(kind=="firmata")advance(30000000);
    if(kind=="grbl"){
        advance(2000000);
        if(bytes.find("Grbl 1.")==string::npos)return 1;
        ask("$G\n","[GC:");ask("G91\n","ok\r\n");ask("$G\n","G91");
        ask("G90\n","ok\r\n");ask("$G\n","G90");ask("G999\n","error:");
    }else if(kind=="isp"){
        advance(16000000);
        ask("0 ","\x14\x10");ask("1 ","AVR ISP");ask("A\x80 ","\x14");
        ask("0!","\x15");ask("0 ","\x14\x10");
    }else if(kind=="firmata"){
        advance(29000000);
        ask("\xf9","\xf9");ask("\xf0\x79\xf7","\xf0\x79");
        ask("\xf0\x69\xf7","\xf0\x6a");ask("\xf0\x6b\xf7","\xf0\x6c");
    }else return 2;
    cerr<<"UART "<<bytes.size()<<" bytes at cycle "<<avr->cycle<<"\n";
    return write(result,bytes.data(),bytes.size())==(ssize_t)bytes.size()?0:1;
}
