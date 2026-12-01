#!/usr/bin/env bash
#
# mayhem/test.sh — known-answer tests for the code the fuzz targets reach. open.mp ships no unit-test
# suite of its own, so build.sh builds mayhem/selftest/omp_selftest.cpp from the project's sources
# (normal flags) and this script checks its output line by line against values derived from the
# wire format and from the Pawn scripts in mayhem/pawn-src (compiled to mayhem/selftest/*.amx):
#   * NetCode PlayerConnect write -> NetworkBitStream bytes -> read back
#   * OnPlayerDialogResponse decoded from raw wire bytes, and rejected when truncated
#   * Huffman string compression output (Shared/Network/Encoding)
#   * four Pawn scripts loaded the way the Pawn component loads them and run to a known return value
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

BIN="$SRC/mayhem/build-test/omp_selftest"
if [ ! -x "$BIN" ]; then
  echo "test.sh: $BIN missing — run mayhem/build.sh first" >&2
  emit_ctrf omp-selftest 0 1
  exit 1
fi

expected=(
  "connect bytes=39 hex=d90f000001095465737465725f3031bebafeca0a4142434445463031323308302e332e372d5232"
  "connect read=1 ver=4057 modded=1 name=Tester_01 chal=cafebabe key=ABCDEF0123 vs=0.3.7-R2"
  "dialog read=1 id=1337 resp=1 item=7 text=hello"
  "dialog-truncated read=0"
  "huffman bytes=11 hex=9221404f68a7db57bf8440"
  "amx arrays.amx exec=0 ret=450"
  "amx floats.amx exec=0 ret=54"
  "amx kat.amx exec=0 ret=705774"
  "amx strings.amx exec=0 ret=23"
)

out="$(cd "$SRC/mayhem/selftest" && "$BIN" arrays.amx floats.amx kat.amx strings.amx 2>&1)"
mapfile -t got <<<"$out"
passed=0 failed=0
for i in "${!expected[@]}"; do
  if [ "${got[$i]:-}" = "${expected[$i]}" ]; then
    passed=$((passed + 1))
  else
    failed=$((failed + 1))
    echo "FAIL: expected '${expected[$i]}'"
    echo "           got '${got[$i]:-<missing>}'"
  fi
done
echo "omp_selftest: $passed passed, $failed failed"
emit_ctrf omp-selftest "$passed" "$failed"
