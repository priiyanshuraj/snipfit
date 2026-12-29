#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Assertions shared by upstream build jobs. Both files must come from real builds.
set -euo pipefail
cli=$(cd "$(dirname "$0")" && pwd)/snipfit
root=$1 adapter=$2 output=$3
mkdir -p "$output"
case ${4:-compare} in
  baseline)
    "$cli" pr snapshot "$root" --adapter "$adapter" --out "$output/base.tsv"
    ;;
  compare)
    "$cli" pr snapshot "$root" --adapter "$adapter" --out "$output/head.tsv"
    "$cli" pr compare "$output/head.tsv" "$output/head.tsv"
    # Different optimizations may grow either metric. Always record the
    # measured difference. Independently require rejection of an impossible budget.
    "$cli" pr compare "$output/base.tsv" "$output/head.tsv" --max-growth 256MiB --max-writable-growth 256MiB --json "$output/report.json" --summary "${GITHUB_STEP_SUMMARY:-$output/summary.md}"
    status=0
    "$cli" pr compare "$output/base.tsv" "$output/head.tsv" --max-growth 256MiB --max-writable-growth 256MiB --flash-limit 1 || status=$?
    test "$status" = 1
    jq -e '.targets|length>0' "$output/report.json"
    cat "$output/report.json"
    ;;
  *) exit 2;;
esac
