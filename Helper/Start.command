#!/bin/zsh
# Launch from Finder. Only the wheel translator stays open during the set.
set -e
cd "${0:A:h}"
exec /usr/bin/python3 -B start.py
