#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
cli="$root/snipfit"
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
cd "$t"
git init -q
cp "$root"/{demo.cpp,demo.ld,lookup.cpp,build.sh,vectors.cpp} .
cat > regions.txt <<'POLICY'
* FLASH load 0x08000000 16KiB 0
* SRAM writable 0x20000000 4KiB 0
POLICY
git add .
git -c user.name=Test -c user.email=test@example.invalid commit -qm base
SNIP_BOARD=mini bash build.sh
"$cli" pr snapshot demo.elf --regions regions.txt --out base.tsv
"$cli" pr compare base.tsv base.tsv --json equal.json
jq -e '.status=="PASS" and .targets[0].symbol_detail and (.targets[0].regions|length)==4' equal.json
# A genuine linked change, then an explicit region budget violation without image growth.
sed -i 's/#define PACKET_TINY 0/#define PACKET_TINY 1/;s/#define RECORD_TINY 0/#define RECORD_TINY 1/' demo.cpp
SNIP_BOARD=mini bash build.sh
"$cli" pr snapshot demo.elf --regions regions.txt --out head.tsv
"$cli" pr compare base.tsv head.tsv --json compare.json
jq -e '.status=="PASS" and .targets[0].delta<0 and (.targets[0].symbol_deltas | length)>0 and (.targets[0].section_deltas | length)>0' compare.json
printf '* FLASH load 0x08000000 1 0\n' > tiny.txt
"$cli" pr snapshot demo.elf --regions tiny.txt --out tiny.tsv
set +e
"$cli" pr compare tiny.tsv tiny.tsv --json over.json
test $? = 1 || exit 41
"$cli" pr compare base.tsv tiny.tsv
test $? = 3 || exit 42
set -e
jq -e '.status=="OVER" and any(.targets[0].regions[]; .name=="__unmapped_load" and .after_used>0 and (.pass|not))' over.json
"$cli" pr record base.tsv history baseline
"$cli" pr record head.tsv history candidate
"$cli" pr record head.tsv history candidate
"$cli" pr history history --out history.html
grep -q 'candidate' history.html
grep -q 'FLASH' history.html
set +e
"$cli" pr record base.tsv history candidate
test $? = 3 || exit 43
set -e
# AVR machine architecture must remain identical; bit 0x80 represents
# linker relaxation rather than a different MCU. Unknown flags still fail.
awk 'BEGIN{FS=OFS="\t"} $1=="T"{$6=83;$8=5} 1' base.tsv > avr-base.tsv
awk 'BEGIN{FS=OFS="\t"} $1=="T"{$6=83;$8=133} 1' base.tsv > avr-relaxed.tsv
awk 'BEGIN{FS=OFS="\t"} $1=="T"{$6=83;$8=6} 1' base.tsv > avr-other.tsv
"$cli" pr compare avr-base.tsv avr-relaxed.tsv --json avr.json
jq -e '.status=="PASS" and .targets[0].elf_flags_before==5 and .targets[0].elf_flags_after==133' avr.json
set +e
"$cli" pr compare avr-base.tsv avr-other.tsv
test $? = 3 || exit 44
set -e
# Recovery runs in isolated copies and compares tested outputs. The bad recipe breaks
# tests; the combined CRC variant removes the shared lookup table.
git checkout -q -- demo.cpp
cat > native.plan <<'PLAN'
adapter elf
root demo.elf
regions regions.txt
build SNIP_BOARD=mini bash build.sh && g++ -Os vectors.cpp demo.cpp lookup.cpp -o vectors
test ./vectors
oracle ./vectors && printf 'crc vectors passed\n'
variant compact demo.cpp | #define PACKET_TINY 0 | #define PACKET_TINY 1
variant compact demo.cpp | #define RECORD_TINY 0 | #define RECORD_TINY 1
variant broken demo.cpp | return ~c; | return 0;
variant broken demo.cpp | #define PACKET_TINY 0 | #define PACKET_TINY 1
goal 512
PLAN
"$cli" pr optimize native.plan --out recovery --max-trials 4
jq -e '.status=="FIT" and .selected=="compact" and any(.trials[]; .id=="broken" and (.accepted|not)) and any(.trials[]; .id=="confirm" and .accepted)' recovery/recovery.json
git apply --check recovery/fit.patch
git diff --quiet HEAD --
echo 'PASS: region limits, section/symbol attribution, immutable history, native recovery and clean confirmation'
