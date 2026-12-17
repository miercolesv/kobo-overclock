#!/bin/sh
# Put the built modules where people copy them from: install/clara_oc/clara_opp.ko
# (everyday, copied to the reader over USB) and dist/clara_oc.ko (speed test).
set -eu
test -f build/clara_opp.ko || { echo 'Run module/build.sh first' >&2; exit 1; }
mkdir -p dist
cp build/clara_opp.ko install/clara_oc/clara_opp.ko
cp build/clara_oc.ko dist/clara_oc.ko
sha256sum install/clara_oc/clara_opp.ko dist/clara_oc.ko > dist/SHA256SUMS
cat dist/SHA256SUMS
