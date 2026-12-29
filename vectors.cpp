// SPDX-License-Identifier: Apache-2.0
extern "C" unsigned packet(const unsigned char*,unsigned);
extern "C" unsigned record(const unsigned char*,unsigned);
extern "C" unsigned fast_crc(const unsigned char*,unsigned);
int main() {
    const unsigned char digits[]="123456789";
    if(packet(digits,9)!=0xcbf43926u || record(digits,9)!=0xcbf43926u) return 1;
    unsigned char buf[1024];
    unsigned state=17;
    for(auto& c:buf) {
        state=state*1664525u+1013904223u;
        c=(unsigned char)(state>>24);
    }
    for(unsigned n=0;n<=sizeof buf;++n) {
        unsigned ref=fast_crc(buf,n);
        if(packet(buf,n)!=ref || record(buf,n)!=ref) return 1;
    }
    return 0;
}
