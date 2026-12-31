#!/bin/sh
# Checks the library on the host (macOS, Linux): Klaus Dormann's functional
# tests, every opcode against AppleWin's own CPU code on random
# instructions, banked memory.
#
# Usage: APPLEWIN=dir KLAUS=dir Data/mos6502_check.sh [CASES_PER_OPCODE]
#   APPLEWIN  a checkout of https://github.com/AppleWin/AppleWin
#   KLAUS     the folder with 6502_functional_test.bin and
#             65C02_extended_opcodes_test.bin: bin_files/ in
#             https://github.com/Klaus2m5/6502_65C02_functional_tests
#   CXX       the compiler (default: c++)
set -e
: "${APPLEWIN:?set it to an AppleWin checkout}"
: "${KLAUS:?set it to the folder with the functional tests (.bin)}"
APPLEWIN="$(cd "$APPLEWIN" && pwd)"
KLAUS="$(cd "$KLAUS" && pwd)"
cd "$(dirname "$0")/.."
CXX="${CXX:-c++}"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

"$CXX" -std=c++17 -O2 -Wall -Wno-unused-variable -Wno-unused-but-set-variable \
    -I src -o "$OUT/check" Data/mos6502_check.cpp src/MOS6502.cpp &
build=$!
"$CXX" -std=c++17 -O2 -w -I "$APPLEWIN/source/CPU" -o "$OUT/applewin_cases" Data/applewin_cases.cpp
wait $build

CASES="${1:-1000}"
cases() {
    "$OUT/applewin_cases" "$OUT/$1.bin" "$CASES" "$1" && "$OUT/check" cases "$OUT/$1.bin"
}

"$OUT/check" banks

# The four checks at once; their output in order.
"$OUT/check" klaus "$KLAUS/6502_functional_test.bin" 6502 3469 > "$OUT/1.log" 2>&1 & p1=$!
# $0733 is BBR0, a Rockwell/WDC opcode the NCR 65C02 (AppleWin's) lacks: the
# test can't go further.
"$OUT/check" klaus "$KLAUS/65C02_extended_opcodes_test.bin" 65c02 0733 > "$OUT/2.log" 2>&1 & p2=$!
cases 6502 > "$OUT/3.log" 2>&1 & p3=$!
cases 65c02 > "$OUT/4.log" 2>&1 & p4=$!
status=0
for p in $p1 $p2 $p3 $p4; do wait $p || status=1; done
cat "$OUT"/[1-4].log
[ $status = 0 ] && echo "All checks passed." || echo "FAILED"
exit $status
