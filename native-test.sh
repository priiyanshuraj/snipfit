#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Assertions shared by upstream build jobs. Both files must come from real builds.
set -euo pipefail
cli=$(cd "$(dirname "$0")" && pwd)/snipfit
root=$1 adapter=$2 output=$3
mkdir -p "$output"
args=(--adapter "$adapter")
# Actual known capacities, not guessed from an arbitrary ELF. ESP-IDF's native
# partition cap is measured automatically; its aliased RAM regions require a reviewed map.
# ARM linker sections (e.g. .init_array) can carry SHF_WRITE in flash. Map
# all runtime addresses to actual FLASH and SRAM rather than equating flags with RAM.
case "$adapter" in
 zephyr|stm32cube)
   printf '* FLASH load 0x08000000 512KiB 256MiB\n* FLASH_RUNTIME runtime 0x08000000 512KiB 256MiB\n* SRAM runtime 0x20000000 96KiB 256MiB\n' > "$output/regions.txt";;
 platformio)
   printf '* FLASH load 0 32KiB 256MiB\n* SRAM writable 0x800100 2KiB 256MiB\n' > "$output/regions.txt";;
esac
if [[ -f "$output/regions.txt" ]];then args+=(--regions "$output/regions.txt");fi
case ${4:-compare} in
  baseline)
    "$cli" pr snapshot "$root" "${args[@]}" --out "$output/base.tsv"
    ;;
  compare)
    "$cli" pr snapshot "$root" "${args[@]}" --out "$output/head.tsv"
    "$cli" pr compare "$output/head.tsv" "$output/head.tsv"
    # Different optimizations may grow either metric. Always record the
    # measured difference. Independently require rejection of an impossible budget.
    "$cli" pr compare "$output/base.tsv" "$output/head.tsv" --max-growth 256MiB --max-writable-growth 256MiB --json "$output/report.json" --summary "${GITHUB_STEP_SUMMARY:-$output/summary.md}"
    status=0
    "$cli" pr compare "$output/base.tsv" "$output/head.tsv" --max-growth 256MiB --max-writable-growth 256MiB --flash-limit 1 || status=$?
    test "$status" = 1
    jq -e '.status=="PASS" and (.targets|length)>0 and all(.targets[];.symbol_detail)' "$output/report.json"
    "$cli" pr record "$output/base.tsv" "$output/history" optimized
    "$cli" pr record "$output/head.tsv" "$output/history" candidate
    "$cli" pr history "$output/history" --out "$output/history.html"
    cat "$output/report.json"
    ;;
  *) exit 2;;
esac
