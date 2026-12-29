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

expect 0 "$bin" fit demo.fit
test ! -d .snipfit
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
