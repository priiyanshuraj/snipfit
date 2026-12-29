#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
# Isolate fixture linker settings from make test LDFLAGS=...
unset MAKEFLAGS MAKEOVERRIDES MFLAGS LDFLAGS CFLAGS
bin=$PWD/snipfit
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed '/EXTERN/d' demo.ld > "$tmp/link.ld"
cd "$tmp"
git init -q
cat >code.c <<'C'
extern unsigned transform(unsigned);
volatile unsigned value;
unsigned packet(void) {
    return transform(value) + transform(7);
}
C
cat >other.c <<'C'
unsigned transform(unsigned x) {
    return x * 5 + 1;
}
C
cat >Makefile <<'MAKE'
CFLAGS = -Os -ffreestanding -fno-pie -fno-asynchronous-unwind-tables
ifeq ($(DEBUG),1)
CFLAGS += -O0
endif
CFLAGS += -ffunction-sections -fdata-sections
LDFLAGS = -nostdlib -static -Wl,--gc-sections,--build-id=none,-T,link.ld
all:
	gcc $(CFLAGS) -c code.c -o code.o
	gcc $(CFLAGS) -c other.c -o other.o
	gcc $(LDFLAGS) code.o other.o -o app.elf
MAKE
cat >runner.c <<'C'
#include <stdio.h>
extern unsigned packet(void);
extern volatile unsigned value;
int main(void){
    for(value=0;value<128;value++){
        unsigned x=packet();
        if (x!=5*value+37) return 1;
        printf("%u\n",x);
    }
}
C
cat >snipfit.fit <<'FIT'
board host 0x08000000 16KiB 0x20000000 4KiB
elf app.elf
build make
test test -s app.elf
oracle gcc -no-pie code.o other.o runner.c -o runner && ./runner
tune Makefile gcc CFLAGS LDFLAGS
function code.c packet
require packet
FIT
git add .
git -c user.name=fixture -c user.email=fixture@example.invalid commit -qm fixture
run() {
  local want=$1 code=0
  shift
  "$bin" "$@" >log 2>&1 || code=$?
  cat log
  if [[ "$code" != "$want" ]];then tail -20 .snipfit/*/0-host.log || true;exit 1;fi
  dir=$(sed -n 's/^Report //p' log)
}
run 0 discover
test ! -e .snipfit
run 0 recover 1 --max-trials 9
jq -e '.confirmed[0].flash_saved>0 and .results[0].behavior=="reference" and .results[-1].behavior=="matched" and (.results[0].symbols|length)>0 and any(.candidates[];.group=="local") and any(.results[];.trace|contains("link:-flto")) and all(.candidates[];.group!="functions" and .group!="data" and .group!="gc")' "$dir/report.json" >/dev/null
git apply --check "$dir/fit.patch"
sed 's|^oracle .*|oracle wc -c <Makefile|' snipfit.fit >different.fit
run 1 recover 1 different.fit --max-trials 2
grep -q BEHAVIOR_CHANGED log
test ! -e "$dir/fit.patch"
sed 's|^oracle .*|oracle false|' snipfit.fit >broken.fit
run 3 recover 1 broken.fit
grep -q ORACLE_ERROR log
sed 's|gcc CFLAGS|gcc IGNORED|' snipfit.fit >ignored.fit
run 1 recover 1 ignored.fit --max-trials 2
grep -q INEFFECTIVE_FLAGS log
sed 's|gcc CFLAGS|foo-gcc CFLAGS|' snipfit.fit >missing.fit
run 3 recover 1 missing.fit
grep -q TRACE_INCOMPLETE log
git diff --exit-code
echo 'PASS: traced builds, LTO, symbol and function targeting, baseline output and negative controls'
# Exercise a raw ld build and a reviewed GCC linker replacement.
sed -i 's/^LDFLAGS = .*/LD = ld\nLDFLAGS = --gc-sections --build-id=none -T link.ld/;s/gcc $(LDFLAGS)/$(LD) $(LDFLAGS)/' Makefile
echo 'gcc-link -nostdlib -static -Wl,--gc-sections,--build-id=none,-T,link.ld' >>snipfit.fit
git add Makefile snipfit.fit
git -c user.name=fixture -c user.email=fixture@example.invalid commit -qm direct
run 0 recover 1 --max-trials 2 --smallest
jq -e '.smallest and .winner==1 and (.results[0].trace|contains("1 direct ld")) and (.results[-1].trace|contains("0 direct ld"))' "$dir/report.json" >/dev/null
git apply --check "$dir/fit.patch"
echo 'PASS: direct linker detection and opt-in driver migration'
run 0 recover 10% --strict --method guided --max-trials 19
jq -e '.recover_percent==10 and .strict and .smallest and .confirmed[0].target_bytes==(.results[0].flash/10|ceil) and .confirmed[0].flash_saved>=.confirmed[0].target_bytes and (.results|length)==20 and ([.results[]|select(.confirm==false)|.mask]|unique|length)==19' "$dir/report.json" >/dev/null
run 1 recover 99% --strict --method guided --max-trials 3
test ! -e "$dir/fit.patch"
sed 's|^oracle .*|oracle date +%s%N|' snipfit.fit >unstable.fit
run 3 recover 10% unstable.fit --strict --max-trials 2
grep -q UNSTABLE_REFERENCE log
sed '/^oracle/d' snipfit.fit >nocheck.fit
run 3 recover 10% nocheck.fit --strict
grep -q 'needs an oracle' log
run 3 recover 101% --strict
echo 'PASS: percentage goals, deterministic baseline and guided combinations'
# A repeat can be the same size and still contain different bytes.
sed 's|^build .*|build make \&\& objcopy -O binary app.elf flash.bin|' snipfit.fit >image.fit
echo 'image flash.bin 16KiB' >>image.fit
run 0 recover 10% image.fit --strict --max-trials 2
jq -e '(.results[1].image_sha256|length)==64 and .results[1].image_sha256==.results[-1].image_sha256' "$dir/report.json" >/dev/null
sed 's|^build .*|build make \&\& date +%s%N >flash.bin|' image.fit >drift.fit
run 3 recover 10% drift.fit --strict --max-trials 2
grep -q UNSTABLE log
test ! -e "$dir/fit.patch"
echo 'PASS: rejected same-length image drift'
