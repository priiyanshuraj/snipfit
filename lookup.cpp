// SPDX-License-Identifier: Apache-2.0
struct Lookup {
    unsigned data[256]{};
    constexpr Lookup() {
        for(unsigned i=0;i<256;++i) {
            unsigned c=i;
            for(int j=0;j<8;++j) c=(c>>1)^((0u-(c&1u))&0xedb88320u);
            data[i]=c;
        }
    }
};
static constexpr Lookup table{};
extern "C" unsigned fast_crc(const unsigned char* p,unsigned n) {
    unsigned c=~0u;
    while(n--) c=table.data[(c^*p++)&255]^(c>>8);
    return ~c;
}
