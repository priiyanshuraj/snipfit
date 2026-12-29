#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cli="$(realpath ./snipfit)"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
cat > sample.c <<'SRC'
extern int board_read(int);
__attribute__((noinline)) int leaf(int n) { volatile char buf[64]; buf[0]=n; return buf[0]+board_read(n); }
int main_task(int n) { return leaf(n)+1; }
SRC
mkdir build
gcc -Os -fno-stack-protector -fstack-usage -fcallgraph-info=su -c sample.c -o build/sample.o
printf 'reviewed\nroot\tmain_task\t4096\nexternal\tboard_read\t24\n' > policy.tsv
"$cli" stack build --frame-limit 4096 --policy policy.tsv --json stack.json --snapshot stack.tsv || { cat build/sample.ci build/sample.su stack.json; exit 1; }
grep -q '"status":"PASS"' stack.json
grep -q '"path":\["main_task","leaf","board_read"\]' stack.json
expect(){ local code=$1;shift;local status=0;"$@" || status=$?;test "$status" = "$code";}
sed 's/4096/1/g' policy.tsv > small.tsv
expect 1 "$cli" stack build --policy small.tsv --json over.json
grep -q '"status":"OVER"' over.json
sed '/external/d' policy.tsv > missing.tsv
expect 2 "$cli" stack build --policy missing.tsv --json missing.json
grep -q 'Missing, ambiguous or unbounded frame' missing.json
sed '/reviewed/d' policy.tsv > unreviewed.tsv
expect 2 "$cli" stack build --policy unreviewed.tsv
printf 'edge\tleaf\tmain_task\n' >> policy.tsv
expect 2 "$cli" stack build --policy policy.tsv --json recursion.json
grep -q 'Recursion/cycle' recursion.json
mkdir variable
printf 'int dynamic(int n){ volatile char buf[n]; buf[0]=1; return buf[n-1]; }\n' > variable.c
gcc -Os -fstack-usage -c variable.c -o variable/variable.o
expect 2 "$cli" stack variable --json variable.json
grep -q '"status":"INCOMPLETE"' variable.json
# Independent fixture builds originate in the repository demo and are not production benchmarks.
cd "$(dirname "$cli")"
SNIP_BOARD=mini bash build.sh
"$cli" pr snapshot demo.elf --out "$tmp/base.tsv"
mkdir -p "$tmp/fleet"
"$cli" pr record "$tmp/base.tsv" "$tmp/fleet/robot-fw" base --stack "$tmp/stack.tsv"
"$cli" pr record "$tmp/base.tsv" "$tmp/fleet/sensor-fw" base
"$cli" pr record "$tmp/base.tsv" "$tmp/fleet/robot-fw" head --stack "$tmp/stack.tsv"
"$cli" pr record "$tmp/base.tsv" "$tmp/fleet/robot-fw" head --stack "$tmp/stack.tsv"
expect 3 "$cli" pr record "$tmp/base.tsv" "$tmp/fleet/robot-fw" head
"$cli" pr fleet "$tmp/fleet" --out "$tmp/fleet.html"
grep -q 'robot-fw' "$tmp/fleet.html"
grep -q 'sensor-fw' "$tmp/fleet.html"
grep -q 'Stack: PASS' "$tmp/fleet.html"
grep -q 'Stack: NOT MEASURED' "$tmp/fleet.html"
grep -q 'NO REGION LIMIT' "$tmp/fleet.html"
echo "PASS: real GCC frames and reviewed call graph, overflow/unknown/recursion, immutable stack records, fleet dashboard"

