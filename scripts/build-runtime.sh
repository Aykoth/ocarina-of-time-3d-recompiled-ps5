#!/usr/bin/env bash
# usage: build-runtime.sh TARGET [ninja args]; keeps going to collect all errors.
R=$(cd "$(dirname "$0")/.." && pwd); t=$1; shift
nice -n 5 ninja -C "$R/build/runtime" -j2 -k 0 "$@" "$t" > "$R/logs/build-$t.log" 2>&1; rc=$?
bash "$R/scripts/errs.sh" "$R/logs/build-$t.log"; echo "rc=$rc"; exit $rc
