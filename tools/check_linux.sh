#!/usr/bin/env bash
# The checks that need Linux (or WSL), on top of python tools/build_all.py: the MPC's full-screen code against a pretend
# display, then the whole plugin in host_sim under AddressSanitizer and ThreadSanitizer (it has a thread of its own).
set -euo pipefail
PROJ="$(cd "$(dirname "$0")/.." && pwd)"; SDK="${MPC_SDK:-$(cd "$PROJ/../.." && pwd)}"; OUT="$(mktemp -d)"
cd "$PROJ"
echo "== full-screen code, pretend display"
g++ -std=c++17 -g -Wall -fsanitize=undefined -DMC_SCREEN_TEST -Isrc tests/screen_linux.cpp -o "$OUT/screen"; "$OUT/screen" | tail -1
for S in address,undefined thread; do
  echo "== host_sim under -fsanitize=$S"
  g++ -std=c++17 -O1 -g -fsanitize=$S -fPIC -shared -I"$SDK/framework" -Isrc src/Milkcratez.cpp -o "$OUT/p.so" -lpthread
  g++ -std=c++17 -O1 -g -fsanitize=$S -I"$SDK/framework" "$SDK/tools/host-sim/host_sim.cpp" -o "$OUT/h" -ldl -lpthread
  setarch "$(uname -m)" -R "$OUT/h" "$OUT/p.so" test --wav "$OUT/o.wav" > "$OUT/log" 2>&1 || true
  grep -E "ERROR: |WARNING: Thread|runtime error|SUMMARY|FAIL|Result" "$OUT/log" | sort | uniq -c | head -20
  cp "$OUT/log" "build/sanitize-${S%%,*}.log"
done
echo "== the NEON path (what the MPC runs) draws the same pictures as the plain one"
mkdir "$OUT/a" "$OUT/b"
g++ -std=c++17 -O2 -fsanitize=address,undefined -Isrc -I"$SDK/framework" tests/render.cpp -o "$OUT/ra"
g++ -std=c++17 -O2 -fsanitize=address,undefined -D__ARM_NEON -Itests/neon -Isrc -I"$SDK/framework" tests/render.cpp -o "$OUT/rb"
"$OUT/ra" "$OUT/a" 480 300 | tail -1; "$OUT/rb" "$OUT/b" 480 300 | tail -1
diff -rq "$OUT/a" "$OUT/b" && echo "PASS  identical"
