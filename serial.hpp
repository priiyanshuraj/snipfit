// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <termios.h>
#include <poll.h>
#include <sys/file.h>

namespace sf {
// A dedicated lab controller, not a generic board console. The controller
// independently reports the digest of the artifact it actually measured.
inline int serialProbe(const string& port,U rate) {
    const map<U,speed_t> rates={{9600,B9600},{19200,B19200},{38400,B38400},
                                {57600,B57600},{115200,B115200},{230400,B230400}};
    check(rates.contains(rate),"Unsupported baud rate");
    auto field=[](const char* key){
        auto s=getenv(key);
        check(s && safeName(s),"Missing lab context. Use serial from a probe command.");
        return string(s);
    };
    auto request="SNIPFIT/1 "+field("SNIP_NONCE")+" "+field("SNIP_BOARD")+"\n";
    int fd=open(port.c_str(),O_RDWR|O_NOCTTY|O_NONBLOCK|O_CLOEXEC);
    check(fd>=0,"Cannot open lab port "+port);
    struct Port {
        int fd;
        termios original{};
        bool changed=false;
        ~Port(){if(changed) tcsetattr(fd,TCSANOW,&original);close(fd);}
    } connection{fd};
    check(isatty(fd) && flock(fd,LOCK_EX|LOCK_NB)==0 && tcgetattr(fd,&connection.original)==0,
          "Expected an available serial TTY");
    auto config=connection.original;
    cfmakeraw(&config);
    config.c_cflag|=CLOCAL|CREAD;
    config.c_cflag&=~(CSTOPB|CRTSCTS);
    check(!cfsetispeed(&config,rates.at(rate)) && !cfsetospeed(&config,rates.at(rate))
          && !tcsetattr(fd,TCSAFLUSH,&config),"Cannot configure lab port");
    connection.changed=true;
    auto deadline=chrono::steady_clock::now()+chrono::seconds(20);
    auto waitFor=[&](short events) {
        pollfd p{fd,events,0};
        auto ms=chrono::duration_cast<chrono::milliseconds>(deadline-chrono::steady_clock::now()).count();
        check(ms>0 && poll(&p,1,int(ms))>0 && (p.revents&events),"Lab port timed out or disconnected");
    };
    size_t done=0;
    while(done<request.size()){
        waitFor(POLLOUT);
        auto n=write(fd,request.data()+done,request.size()-done);
        check(n>0,"Lab request failed");done+=n;
    }
    string response,line;
    for(unsigned i=0;i<65536;++i){
        waitFor(POLLIN);char c;
        check(read(fd,&c,1)==1,"Lab response interrupted");
        if(c=='\r')continue;
        if(c=='\n'){
            if(line=="END"){cout<<response;return 0;}
            response+=line+"\n";line.clear();
        }else{
            check(c>=32 && c<=126 && line.size()<512,"Invalid lab line");
            line+=c;
        }
    }
    throw runtime_error("Missing END from lab controller");
}
}
