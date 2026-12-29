#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")"
for f in demo.fit demo.cpp demo.ld build.sh lookup.cpp vectors.cpp; do
    printf '{"%s",R"snipfixture(' "$f"
    cat "$f"
    printf ')snipfixture"},\n'
done
