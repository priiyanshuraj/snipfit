#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Separate optimized, non-LTO evidence build of real pinned AVR firmware.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
cli="$root/snipfit"
out=$(realpath -m "${1:-$root/.snipfit/stack-upstream}")
mkdir -p "$out"
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
cd "$work"
git init -q
git fetch --depth 1 https://github.com/gnea/grbl.git 40eb439bf2afc4c6f3003836c396e183ba72c45b
git checkout --detach FETCH_HEAD
test "$(git rev-parse HEAD)" = 40eb439bf2afc4c6f3003836c396e183ba72c45b
# Add only evidence flags and turn off LTO so .su files describe the actual evidence build.
# This is not the previously measured LTO candidate.
grep -q '^COMPILE[[:space:]]*=' Makefile
sed -i '/^COMPILE[[:space:]]*=/ s/$/ -fno-lto -fstack-usage/' Makefile
make -j2 > "$out/build.log" 2>&1
test -s build/main.elf
"$cli" pr snapshot build/main.elf --out "$out/firmware.tsv"
status=0
"$cli" stack . --frame-limit 32KiB --json "$out/stack.json" --snapshot "$out/stack.tsv" --summary "$out/summary.md" || status=$?
[[ "$status" = 0 || "$status" = 2 ]]
jq -e '.frame_count>10 and .max_frame_bytes>1 and (.status=="PASS" or .status=="INCOMPLETE")' "$out/stack.json"
status=0
"$cli" stack . --frame-limit 1 --json "$out/rejected.json" || status=$?
test "$status" = 1
jq -e '.status=="OVER"' "$out/rejected.json"
"$cli" pr record "$out/firmware.tsv" "$out/fleet/grbl-avr" "$(git rev-parse HEAD)" --stack "$out/stack.tsv"
"$cli" pr fleet "$out/fleet" --out "$out/fleet.html"
echo "PASS: Grbl compiled AVR stack evidence and an enforced frame-limit rejection"
