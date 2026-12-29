#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
cd "$t"
# Genuine freestanding ELF; use the project's fixture for controlled tests.
cp "$root"/{demo.cpp,demo.ld,lookup.cpp,build.sh} .
SNIP_BOARD=mini bash build.sh
elf="$t/demo.elf"
bin="$t/demo.bin"
test -s "$elf"
mkdir -p zephyr/build/zephyr idf/build/partition_table pio/.pio/build/uno cube/Debug
cp "$elf" zephyr/build/zephyr/zephyr.elf
printf 'CONFIG_BOARD="testboard"\n' > zephyr/build/zephyr/.config
cp "$bin" zephyr/build/zephyr/zephyr.bin
cp "$elf" idf/build/app.elf
cp "$bin" idf/build/app.bin
printf '{"app_elf":"app.elf","app_bin":"app.bin","target":"esp32c3"}\n' > idf/build/project_description.json
# Valid slot record and end marker.
printf '\252\120\000\000\000\000\001\000\000\020\000\000' > idf/build/partition_table/partition-table.bin
dd if=/dev/zero bs=20 count=1 status=none >> idf/build/partition_table/partition-table.bin
printf '\377\377' >> idf/build/partition_table/partition-table.bin
dd if=/dev/zero bs=30 count=1 status=none >> idf/build/partition_table/partition-table.bin
cp "$elf" pio/.pio/build/uno/firmware.elf
cp "$elf" cube/Debug/board.elf
touch cube/device.ioc
cli="$root/snipfit"
for platform in zephyr idf pio cube; do
  "$cli" pr snapshot "$platform" --out "$platform.tsv"
  "$cli" pr compare "$platform.tsv" "$platform.tsv" --json "$platform.json"
  jq -e '.status=="PASS" and (.targets|length)==1' "$platform.json"
done
# Test growth, budget, RAM, target changes, absent artifacts and malformed input.
cp idf.tsv base.tsv
printf '1234567890' >> idf/build/app.bin
"$cli" pr snapshot idf --out head.tsv
set +e
"$cli" pr compare base.tsv head.tsv --json report.json
test $? = 1 || exit 40
"$cli" pr compare base.tsv head.tsv --max-growth 10
test $? = 0 || exit 41
"$cli" pr compare base.tsv head.tsv --max-growth 10 --flash-limit 1
test $? = 1 || exit 42
sed 's/esp32c3/esp32/' head.tsv > mismatch.tsv
"$cli" pr compare base.tsv mismatch.tsv
test $? = 3 || exit 43
rm idf/build/app.bin
"$cli" pr snapshot idf
test $? = 3 || exit 44
set -e
jq -e '.status=="OVER" and .targets[0].delta==10 and .targets[0].limit==4096' report.json
echo 'PASS: four adapter layouts, byte growth, partition limits, mismatched target, missing build'
