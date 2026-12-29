#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
(
  [ "$(uname -s)/$(uname -m)" = Linux/x86_64 ] || {
    echo 'Binary available for Linux x86-64. Other Linux hosts can build from https://github.com/priiyanshuraj/snipfit' >&2
    exit 1
  }
  dir=${SNIPFIT_BIN:-"$HOME/.local/bin"}
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  curl -fsSL --retry 2 --proto '=https' --proto-redir '=https' https://github.com/priiyanshuraj/snipfit/releases/download/v1.1.0/snipfit-linux-x86_64 -o "$tmp/snipfit"
  (cd "$tmp" && echo 'be7482dbac83ae7cdf0caa33b502d3b2acacc8b99ef23e15acc2edc37a4a282a  snipfit' | sha256sum -c -)
  mkdir -p "$dir"
  install -m755 "$tmp/snipfit" "$dir/snipfit"
  "$dir/snipfit" --version
  case ":$PATH:" in
    *":$dir:"*) echo 'Try snipfit demo or snipfit build/' ;;
    *) printf 'Try %s/snipfit demo\nAdd to PATH with export PATH="%s:$PATH"\n' "$dir" "$dir";;
  esac
)
