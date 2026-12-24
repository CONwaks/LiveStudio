#!/bin/bash
# Shows the result of a Mac test on the page of the run.
set +e +o pipefail
say() { echo "::$1 title=$2::$(tail -c 3500 | sed 's/%/%25/g' | awk '{printf "%s%%0A", $0}')"; }
grep -hE "error:|Undefined symbols|ld: |CMake Error" -A3 "$RUNNER_TEMP/steps.txt" "$RUNNER_TEMP/out/build.log" 2>/dev/null | awk '!seen[$0]++' | head -40 | say notice "Build errors"
tail -25 "$RUNNER_TEMP/steps.txt" | say notice "Last lines"
cat "$RUNNER_TEMP"/out/logs/*.txt | grep -iE "macOS|Failed|error|not loaded|memory leaks|Metal|OpenGL|scene|\[Live\]|Shutting" | head -60 | say notice "Start of the app"
cat "$RUNNER_TEMP"/out/logs/*.txt | tail -25 | cut -c1-200 | say notice "End of the app"
grep -m1 -A45 "com.apple.main-thread" "$RUNNER_TEMP/out/stuck.txt" | sed 's/^ *[+!:| ]*//' | cut -c1-130 | say notice "Stuck in"
for report in "$RUNNER_TEMP"/out/LiveStudio*.ips; do
  [ -e "$report" ] || continue
  tail -n +2 "$report" | jq -r '(.exception|tostring), (.termination|tostring), (.asi|tostring), (.threads[]|select(.triggered)|.frames[:30][]|(.symbol // "?") + " " + (.sourceFile // "") + ":" + ((.sourceLine // 0)|tostring))' | cut -c1-200 | say notice "Crash"
done
