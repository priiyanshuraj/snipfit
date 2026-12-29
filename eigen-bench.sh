#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Linux x86-64, Eigen 3.4, Git, GNU toolchain, jq. Does not download anything.
set -euo pipefail
export LC_ALL=C
bin=$(realpath ./snipfit)
export EIGEN_ROOT=$(realpath "${EIGEN_ROOT:-/usr/include/eigen3}")
test -f "$EIGEN_ROOT/Eigen/Core" || { echo "Set EIGEN_ROOT to your Eigen include directory"; exit 3; }
result=$(realpath -m "${BENCH_OUT:-.snipfit}/eigen-$(date +%s)-$$")
mkdir -p "$result"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
cat > kernel.cpp <<'CPP'
#include <Eigen/Core>
// Static floating-point state propagation and correction, no heap or OS calls.
using M=Eigen::Matrix<float,6,6,Eigen::RowMajor>;
using V=Eigen::Matrix<float,6,1>;
extern "C" void estimate(const float* matrix,const float* state,const float* reading,float* output){
    Eigen::Map<const M> a(matrix);
    Eigen::Map<const V> x(state),z(reading);
    Eigen::Map<V> y(output);
    V predicted=a*x;
    M covariance=a*a.transpose();
    y=predicted+0.125f*covariance*(z-predicted);
}
CPP
cat > vectors.cpp <<'CPP'
#include <cmath>
extern "C" void estimate(const float*,const float*,const float*,float*);
int main(){
    unsigned rng=923;
    auto next=[&](){rng=rng*1664525u+1013904223u;return int(rng>>16)/65536.0f-.5f;};
    for(int n=0;n<4096;n++){
        float a[36],x[6],z[6],y[6]={};
        double p[6]={};
        for(float& v:a)v=next();
        for(float& v:x)v=next();
        for(float& v:z)v=next();
        for(int i=0;i<6;i++)for(int j=0;j<6;j++)p[i]+=double(a[6*i+j])*x[j];
        estimate(a,x,z,y);
        for(int i=0;i<6;i++){
            double ref=p[i];
            for(int j=0;j<6;j++)for(int k=0;k<6;k++)
                ref+=.125*double(a[6*i+k])*a[6*j+k]*(z[j]-p[j]);
            if(!std::isfinite(y[i]) || std::abs(ref-y[i])>0.000002)return 1;
        }
    }
}
CPP
cat > firmware.ld <<'LD'
ENTRY(estimate)
MEMORY {
  FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 512K
  RAM (rw) : ORIGIN = 0x20000000, LENGTH = 64K
}
SECTIONS {
  .text : { *(.text .text.*) } > FLASH
  .rodata : { *(.rodata .rodata.*) } > FLASH
  .data : { *(.data .data.*) } > RAM AT> FLASH
  .bss (NOLOAD) : { *(.bss .bss.*) } > RAM
  /DISCARD/ : { *(.comment .note.* .eh_frame .eh_frame_hdr) }
}
LD
cat >Makefile <<'MAKE'
CXXFLAGS = -O3 -ffunction-sections -fdata-sections -fno-lto -DNDEBUG -DEIGEN_NO_MALLOC -fno-exceptions -fno-rtti -fno-pie
ifeq ($(SNIP_BOARD),scalar)
CXXFLAGS += -DEIGEN_DONT_VECTORIZE -fno-tree-vectorize
endif
all:
	g++ $(CXXFLAGS) -I"$(EIGEN_ROOT)" -c kernel.cpp -o kernel.o
	g++ -nostdlib -static -Wl,--build-id=none,--gc-sections,-T,firmware.ld kernel.o -o estimate.elf
test:
	g++ -no-pie vectors.cpp kernel.o -o verify && ./verify
MAKE
cat > snipfit.fit <<'PROFILE'
board scalar 0x08000000 512KiB 0x20000000 64KiB
board simd 0x08000000 512KiB 0x20000000 64KiB
elf estimate.elf
require estimate
build make
test make test
PROFILE
git init -q
git add Makefile firmware.ld kernel.cpp vectors.cpp snipfit.fit
GIT_AUTHOR_DATE='2026-01-01T00:00:00+0000' GIT_COMMITTER_DATE='2026-01-01T00:00:00+0000' git -c user.name=benchmark -c user.email=benchmark@example.invalid -c commit.gpgsign=false commit -qm 'Eigen fixed-size workload'
g++ --version |head -1|tee "$result/compiler.txt"
"$bin" discover
"$bin" recover 1 | tee output || {
    cat .snipfit/*/*.log | tail -25
    exit 1
}
dir=$(sed -n 's/^Report //p' output)
jq -e '.complete and .winner==1 and all(.confirmed[];.flash_saved>0)' "$dir/report.json" >/dev/null
git apply --check "$dir/fit.patch"
git diff --exit-code
cp "$dir"/{fit.patch,review.md,summary.md,report.json} "$result/"
echo "Evidence: $result"
