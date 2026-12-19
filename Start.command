#!/bin/zsh
set -e
cd "${0:A:h}/Helper"
for tool in probe wheels monitor; do
  if [[ ! -x "./$tool" ]]; then
    print -u2 "Build the helper first. See 'Quick start' in README.md."
    exit 1
  fi
done
exec ./Start.command
