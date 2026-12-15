#!/usr/bin/env bash
#
# mayhem/test.sh — RUN the functional tests mayhem/build.sh built (mayhem/out/*_test).
# Upstream's test suite is examples/UnitTest/UnitTest.ino, a self-checking sketch: it sends ~50 frames
# (protocols, raw/Pronto/PGM/distance-width variants, repeats) from the send pin to the receive pin and
# prints "ERROR: ..." when decode() returns other values. Upstream CI only compiles it for real boards;
# unittest_ino_test runs it unchanged on the host (four loop() passes) and reports one PASS/FAIL per
# checked send; a case failing from a known upstream bug is reported as SKIP. Added host loopback tests
# (ir_loopback_test: 12 protocols, a Pronto dump/parse round trip, printIRResultShort text; tinyir_test:
# TinyIRReceiver on hand-built NEC frames) cover what the sketch does not. Exit 0 = no FAIL. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

passed=0; failed=0; skipped=0
for t in unittest_ino_test ir_loopback_test tinyir_test; do
  bin="mayhem/out/$t"
  if [ ! -x "$bin" ]; then
    echo "missing $bin — mayhem/build.sh did not build it" >&2
    failed=$((failed + 1)); continue
  fi
  out=$("$bin" 2>&1); rc=$?
  printf '%s\n' "$out"
  p=$(printf '%s\n' "$out" | grep -c '^PASS ')
  f=$(printf '%s\n' "$out" | grep -c '^FAIL ')
  s=$(printf '%s\n' "$out" | grep -c '^SKIP ')
  passed=$((passed + p)); failed=$((failed + f)); skipped=$((skipped + s))
  want="RESULT passed=$p failed=$f"
  [ "$t" = unittest_ino_test ] && want="$want skipped=$s"
  # The runner must finish (RESULT line matching its own counts) and exit 0; anything else is a failure.
  if [ "$rc" -ne 0 ] || ! printf '%s\n' "$out" | grep -qx "$want" || [ "$p" -eq 0 ]; then
    echo "$t: exit $rc / missing or inconsistent RESULT line" >&2
    failed=$((failed + 1))
  fi
done
emit_ctrf "ir-unittest" "$passed" "$failed" "$skipped"
