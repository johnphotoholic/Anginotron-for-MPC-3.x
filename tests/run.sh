#!/usr/bin/env bash
# Runs the tests on this computer, against a simulated MPC. Run build.sh first.
#   bash tests/run.sh <folder of the MPC Plugin SDK>
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
[ $# -eq 1 ] && [ -f "$1/framework/mpc_plugin.h" ] || { sed -n '2,3p' "$0"; exit 1; }
SDK=$(cd "$1" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
for t in full seq loop24 countin out; do
  g++ -std=c++17 -O2 -w -I"$HERE/../Anginotron/src" -I"$SDK/framework" "$HERE/$t.cpp" -o "$T/$t" -ldl -lpthread
done
bad=0
# full: every control on its own, copy and paste in every meter, loading projects
"$T/full" | tee "$T/full.txt"; grep -q '^0 failures' "$T/full.txt" || bad=1
# seq: the two step sequencers; loop24: a looping MPC sequence
"$T/seq" | tee "$T/seq.txt"; ! grep -q '^FAIL' "$T/seq.txt" || bad=1
"$T/loop24"
# countin: the MPC's count-in, replayed as measured, at several block sizes and tempos
"$T/countin" | tee "$T/ci.txt"; ! grep -q '^FAIL' "$T/ci.txt" || bad=1
for a in "64 126" "128 134" "512 190"; do "$T/countin" $a || bad=1; done
# out: both plugins together, sample by sample, without and with a count-in
A="$SDK/plugins/Anginotron/build/native/anginotron.so"; O="$SDK/plugins/AnginotronOut/build/native/anginotron-out.so"
"$T/out" "$A" "$O" quick || bad=1
COUNT=1 "$T/out" "$A" "$O" quick || bad=1
[ $bad = 0 ] && echo "All tests passed" || { echo "SOME TESTS FAILED"; exit 1; }
