#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
(
  [ "$(uname -s)/$(uname -m)" = Linux/x86_64 ] || { echo 'Use the source build on other Linux hosts.' >&2; exit 1; }
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  dir=${SNIPFIT_BIN:-"$HOME/.local/bin"}
  curl --proto '=https' --proto-redir '=https' --retry 2 -fsSL https://snipfit-cli.vercel.app/snipfit-1.2.0-rc.1-linux-x86_64.gz -o "$tmp/cli.gz"
  gzip -dc "$tmp/cli.gz" >"$tmp/snipfit-rc"
  (cd "$tmp" && echo 'c3fa7aa4e245496a18eea54bc62bb124cd765baf4dfe7b4559e1e3dfd1988705  snipfit-rc' | sha256sum -c -)
  mkdir -p "$dir"
  install -m755 "$tmp/snipfit-rc" "$dir/snipfit-rc"
  "$dir/snipfit-rc" --version
  printf 'Try %s/snipfit-rc discover in a clean Git project.\n' "$dir"
)
