#!/usr/bin/env bash
# Summarise a ninja log: failures, distinct errors, progress.
echo "failed: $(grep -c 'FAILED:' "$1")  progress: $(grep -oE '^\[[0-9]+/[0-9]+\]' "$1" | tail -1)"
grep -E 'error:' "$1" | sed -E 's#^.*/([^/ ]+:[0-9]+:[0-9]+: )#\1#' | sort | uniq -c | sort -rn | head -45
