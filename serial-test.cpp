// SPDX-License-Identifier: Apache-2.0
#include <pty.h>
#include <unistd.h>
#include <poll.h>
#include <sys/wait.h>
#include <cstdlib>
#include <string>
#include <iostream>
int main(int argc,char** argv){
    if(argc!=2)return 1;
    int master,slave;char name[128];
    if(openpty(&master,&slave,name,nullptr,nullptr))return 2;
    auto pid=fork();
    if(pid<0)return 3;
    if(!pid){
        close(master);close(slave);
        execl(argv[1],argv[1],"serial",name,"115200",nullptr);
        _exit(127);
    }
    std::string msg;
    for(int i=0;i<512;i++){
        pollfd item{master,POLLIN,0};char ch;
        if(poll(&item,1,3000)!=1 || read(master,&ch,1)!=1)return 4;
        if(ch=='\n') break;
        msg+=ch;
    }
    std::string nonce=getenv("SNIP_NONCE"),board=getenv("SNIP_BOARD");
    if(msg!="SNIPFIT/1 "+nonce+" "+board)return 5;
    std::string response="device PTY-"+board+"\r\nboard "+board+"\nnonce "+nonce+"\nsha256 "+
        getenv("SNIP_SHA256")+"\nlatency_us 404\nstack_bytes 312\ncurrent_ua 1700\nEND\n";
    for(char c:response)if(write(master,&c,1)!=1)return 6;
    int status=0;
    return waitpid(pid,&status,0)==pid && WIFEXITED(status)?WEXITSTATUS(status):7;
}
