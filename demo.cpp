// SPDX-License-Identifier: Apache-2.0
// Two independent consumers of a shared CRC implementation.
#define PACKET_TINY 0
#define RECORD_TINY 0
#define SMALL_QUEUE 0
extern "C" unsigned fast_crc(const unsigned char*,unsigned);
static __attribute__((noinline,unused)) unsigned compact(const unsigned char* p,unsigned n) {
    unsigned c=~0u;
    while(n--) {
        c^=*p++;
        for(int j=0;j<8;++j) c=(c>>1)^((0u-(c&1u))&0xedb88320u);
    }
    return ~c;
}
extern "C" unsigned packet(const unsigned char* p,unsigned n) {
    return PACKET_TINY?compact(p,n):fast_crc(p,n);
}
extern "C" unsigned record(const unsigned char* p,unsigned n) {
    return RECORD_TINY?compact(p,n):fast_crc(p,n);
}
volatile unsigned char queue_bytes[SMALL_QUEUE?64:256];
volatile unsigned mode=7;
