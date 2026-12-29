#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
export LC_ALL=C
bin="$(pwd)/snipfit"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git archive HEAD | tar xf - -C "$work"
cd "$work"
git init -q
git config user.name fixture
git config user.email fixture@example.invalid
git add .
commit() { git -c user.name=fixture -c user.email=fixture@example.invalid commit -qm fixture; }
commit
n=0
expect() {
  local want=$1 actual=0
  shift
  "$@" >capture 2>&1 || actual=$?
  if [[ $actual != "$want" ]]; then
    cat capture
    echo "Expected $want, got $actual for $*" >&2; exit 1
  fi
  n=$((n+1))
}
report() { sed -n 's/^Report //p' capture; }
(
mkdir recipes; cd recipes; git init -q
printf 'CFLAGS = -O3\nLDFLAGS = -Wl,-Map,firmware.map\n' >Makefile
printf 'CONFIG_SPEED_OPTIMIZATIONS=y\nCONFIG_LOG=y\n' >prj.conf
printf 'set(CMAKE_BUILD_TYPE Release)\n' >CMakeLists.txt
git add Makefile prj.conf CMakeLists.txt; commit
"$bin" discover > capture
grep -q 'Discovered 4' capture
grep -q MinSizeRel capture
grep -q -- --gc-sections capture
grep -q CONFIG_SIZE_OPTIMIZATIONS capture
! grep -q CONFIG_LOG capture
)
n=$((n+1))
expect 0 "$bin" discover
grep -q 'Scan only' capture
expect 0 "$bin" discover auto.fit
grep -q 'Discovered 2 candidate' capture
expect 0 "$bin" recover 512 auto.fit --preview
test ! -d .snipfit
expect 3 "$bin" recover 0 auto.fit
expect 3 "$bin" recover 32KB auto.fit
expect 3 "$bin" serial /dev/null 115200
expect 1 "$bin" recover 32KiB auto.fit
jq -e '.complete and .winner==null' "$(report)/report.json" >/dev/null
expect 0 "$bin" recover 512 auto.fit --max-trials 2
jq -e '.automatic and (.complete|not) and .winner==3 and (.confirmed|length)==2 and all(.confirmed[]; .flash_saved>=512)' "$(report)/report.json" >/dev/null
git apply --check "$(report)/fit.patch"
test -s "$(report)/review.md"
sed 's|^probe .*|probe sh simulated-probe.sh \| sed "s/^sha256 .*/sha256 wrong/"|' lab.fit > wrong.fit
expect 3 "$bin" recover 512 wrong.fit --hardware --max-trials 2
grep -q INVALID_PROBE capture
expect 3 "$bin" recover 512 lab.fit
expect 3 "$bin" recover 512 auto.fit --hardware
expect 0 "$bin" recover 512 lab.fit --hardware --max-trials 2
jq -e '.hardware_requested and all(.results[] | select(.confirm); .metrics.latency_us==375 and (.sha256|length)==64)' "$(report)/report.json" >/dev/null
sed 's/latency_us 500/latency_us 300/' lab.fit > limits.fit
expect 1 "$bin" recover 512 limits.fit --hardware --max-trials 2
grep -q LIMIT_EXCEEDED capture
test ! -f "$(report)/fit.patch"
sed 's/^probe .*/probe sh simulated-probe.sh | sed "s|^nonce .*|nonce stale|"/' lab.fit > stale.fit
expect 3 "$bin" recover 512 stale.fit --hardware --max-trials 2
grep -q INVALID_PROBE capture
sed 's/^probe .*/probe sh simulated-probe.sh | grep -v stack_bytes/' lab.fit > missing.fit
expect 3 "$bin" recover 512 missing.fit --hardware --max-trials 2
grep -q INVALID_PROBE capture
g++ -std=c++20 serial-test.cpp -lutil -o virtual-port
export SNIPFIT_TEST_BINARY="$bin" VIRTUAL_PORT="$work/virtual-port"
sed 's/^probe .*/probe "$VIRTUAL_PORT" "$SNIPFIT_TEST_BINARY"/' lab.fit > pty.fit
expect 0 "$bin" recover 512 pty.fit --hardware --max-trials 2
jq -e 'all(.results[]|select(.confirm);.metrics.latency_us==404 and (.device|startswith("PTY-")))' "$(report)/report.json" >/dev/null
# Exercise the draft path against a local bare remote and a mock gh only.
# Repeated measurements, a same-device reference and a slower but still
# absolutely in-budget candidate. Baseline must fit for a comparative probe.
sed 's/0x08000000 512/0x08000000 2KiB/' lab.fit >compare.fit
printf 'samples 3\ngrowth latency_us 0\ngrowth current_ua 5\ngrowth stack_bytes 0\n' >>compare.fit
expect 0 "$bin" recover 10% compare.fit --hardware --max-trials 2
jq -e '.samples==3 and .growth_percent.latency_us==0 and all(.results[];.metrics.latency_us==375)' "$(report)/report.json" >/dev/null
test "$(find "$(report)" -name '*.probe' | wc -l)" -eq 18
sed '/^probe /cprobe v=375; if test "$SNIP_MASK" != 0 && test "$SNIP_SAMPLE" = 2;then v=410;fi;sh simulated-probe.sh | sed "s/375/$v/"' compare.fit >slower.fit
expect 1 "$bin" recover 10% slower.fit --hardware --max-trials 2
grep -q METRIC_REGRESSION capture
test ! -e "$(report)/fit.patch"
sed '/^probe /cprobe sh simulated-probe.sh | sed "s/SIM-/SIM-$SNIP_MASK-/"' compare.fit >swapped.fit
expect 3 "$bin" recover 10% swapped.fit --hardware --max-trials 2
grep -q INVALID_PROBE capture
git init --bare -q "$work/remote.git"
git remote add origin "$work/remote.git"
mkdir fake
cat >fake/gh <<'GH'
#!/bin/sh
set -eu
if [ "$1" = auth ]; then exit 0; fi
test "$1 $2 $3" = 'pr create --draft'
test -s "${11}"
printf '%s\n' "$@" > "$DRAFT_ARGS"
GH
chmod +x fake/gh
export DRAFT_ARGS="$work/draft.args"
PATH="$work/fake:$PATH" expect 0 "$bin" recover 512 auto.fit --draft-pr main --max-trials 2
grep -qx -- '--draft' draft.args
test "$(git --git-dir="$work/remote.git" branch --list | wc -l)" -eq 1
git diff --exit-code
# Synthetic compile stress case. Real linker and 48 KiB of dead constants.
mkdir stress
(
cd stress
git init -q
git config user.name fixture
git config user.email fixture@example.invalid
cat >Makefile <<'MAKE'
CFLAGS = -O2 -ffreestanding -fno-pie -fno-asynchronous-unwind-tables
all:
	gcc $(CFLAGS) -nostdlib -static -Wl,--gc-sections,--build-id=none,-T,firm.ld code.c -o app.elf
MAKE
cat >code.c <<'C'
const unsigned char unused[49152]={42};
const unsigned char retained[6]={42};
volatile unsigned index_value;
int packet(void){return retained[index_value%6];}
C
sed -e 's/LENGTH = 16K/LENGTH = 128K/' -e '/EXTERN/d' ../demo.ld >firm.ld
cat >snipfit.fit <<'PROFILE'
board test 0x08000000 128KiB 0x20000000 1KiB
build make
test nm app.elf | grep -q retained
elf app.elf
PROFILE
git add Makefile code.c firm.ld snipfit.fit
commit
"$bin" recover 32KiB > log
jq -e '.winner==1 and .confirmed[0].flash_saved>=32768' "$(sed -n 's/^Report //p' log)/report.json" >/dev/null
git diff --exit-code
)
n=$((n+1))

expect 0 "$bin" fit demo.fit
expect 3 "$bin" fit demo.fit --max-trials -1
expect 3 "$bin" fit demo.fit --recover 5KB
expect 3 "$bin" inspect demo.fit
SNIP_BOARD=mini sh build.sh
mv demo.elf mini.elf
expect 0 "$bin" inspect mini.elf
grep -q ELF32 capture
expect 0 "$bin" mini.elf
expect 0 "$bin" .
expect 0 "$bin" mini.elf mini.elf
expect 0 "$bin" check mini.elf 0x08000000 2KiB 0x20000000 512
expect 0 "$bin" init <<'ANSWERS'


2KiB

512
SNIP_BOARD=mini sh build.sh && cp demo.elf mini.elf
g++ -std=c++17 vectors.cpp demo.cpp lookup.cpp -o v && ./v
demo.cpp
checksum
#define PACKET_TINY 0
#define PACKET_TINY 1

ANSWERS
expect 3 "$bin" init
expect 0 "$bin"
grep -q 'Preview only' capture
expect 0 "$bin" run
grep -q 'No changes required' capture
rm snipfit.fit demo.bin
expect 0 "$bin" why demo.map fast_crc
grep -q liblookup.a capture
grep -q 'Reference:' capture
expect 2 "$bin" why demo.map absent
expect 0 "$bin" check mini.elf 0x08000000 2KiB 0x20000000 512 --json
jq -e '.status=="FIT" and .ram>=260 and .flash>1024' capture >/dev/null
expect 1 "$bin" check mini.elf 0x08000000 256 0x20000000 512 --text
expect 3 "$bin" check mini.elf 0x08001000 2KiB 0x20000000 512 --json
strip --strip-all -o stripped.elf mini.elf
expect 2 "$bin" inspect stripped.elf
grep -q Partial capture
expect 0 "$bin" diff mini.elf mini.elf
grep -q 'Flash bytes +0' capture
SNIP_BOARD=plus sh build.sh
mv demo.elf plus.elf
rm -f demo.bin
expect 0 "$bin" inspect plus.elf
grep -q ELF64 capture
expect 3 "$bin" .
expect 0 "$bin" demo
grep -q "Host tests passed" capture
expect 3 "$bin" diff mini.elf plus.elf
head -c 40 mini.elf > invalid
expect 3 "$bin" inspect invalid
printf 'one 50\ntwo 90\nthree 40\nfour 99\n' >history
expect 1 "$bin" history history 80
grep -q '2 over budget out of 4' capture

expect 1 "$bin" fit demo.fit --run --method single
test ! -e "$(report)/fit.patch"
# A real GNU ld failure leaves no usable baseline ELF. The original
# constrained linker script must succeed on the suggested changes.
sed '/^board plus/d; s/^build .*/build sed -i "s\/LENGTH = 16K\/LENGTH = 512\/" demo.ld \&\& sh build.sh/' demo.fit >hard
expect 0 "$bin" fit hard --run --max-trials 2
grep -q 'mini LINK_OVERFLOW' capture
jq -e '.winner==3 and .results[0].flash==null' "$(report)/report.json" >/dev/null
git apply --check "$(report)/fit.patch"
expect 1 "$bin" fit demo.fit --run --max-trials 2
jq -e '.results | any(.mask==3 and .board=="plus" and .status=="RAM")' "$(report)/report.json" >/dev/null
expect 0 "$bin" fit demo.fit --run --max-trials 6
win=$(report)
jq -e '.winner==7 and .examined==6 and ([.results[] | select(.confirm and .status=="PASS")]|length)==2' "$win/report.json" >/dev/null
git apply --check "$win/fit.patch"
git diff --exit-code
expect 0 "$bin" fit demo.fit --run --method exhaustive --recover 512
cmp "$win/fit.patch" "$(report)/fit.patch"
sed -e '/^board plus/d' -e 's/ 512 0x/ 2KiB 0x/' demo.fit >easy
expect 0 "$bin" fit easy --run
grep -q 'No changes required' capture
sed 's/^test .*/test false/' easy >bad
expect 1 "$bin" fit bad --run --max-trials 1
grep -q TEST_FAILED capture
sed 's/^build .*/build false/' easy >bad
expect 3 "$bin" fit bad --run --max-trials 1
grep -q BUILD_ERROR capture
sed 's/^test .*/test echo X >>demo.elf/' easy >bad
expect 3 "$bin" fit bad --run --max-trials 1
grep -q ARTIFACT_CHANGED capture
sed 's/require packet/require imaginary/' easy >bad
expect 1 "$bin" fit bad --run --max-trials 1
grep -q MISSING_SYMBOL capture
sed 's/image demo.bin 2048/image demo.bin 1/' easy >bad
expect 1 "$bin" fit bad --run --max-trials 1
grep -q PACKAGE capture
sed 's@change queue demo.cpp@change queue ../demo.cpp@' easy >bad
expect 3 "$bin" fit bad
git apply "$win/fit.patch"
expect 3 "$bin" fit demo.fit --run
git add demo.cpp
commit
expect 0 "$bin" fit demo.fit --run
grep -q 'No changes required' capture
git diff --exit-code
echo "PASS: $n command outcomes and associated assertions"
(cd "$(dirname "$bin")" && bash tune-test.sh)
