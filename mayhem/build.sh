#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# Arduino-IRremote is a header-only Arduino library (src/*.hpp): a sketch includes IRremote.hpp (or
# TinyIRReceiver.hpp) in ONE translation unit, which compiles the whole library into it. There is no
# host build system, so each harness/test TU includes the library after mayhem/shim/Arduino.h, a host
# stand-in for the Arduino core (fake clock, fake pins, Print that formats into memory). Compiling the
# harness TU with $SANITIZER_FLAGS therefore instruments the library code itself.
OUT=mayhem/out
mkdir -p "$OUT"
CXXSTD=-std=gnu++17
INC="-Imayhem/shim -Isrc"
HARNESSES="ir_receive ir_receive_small pronto tinyir"

# shared objects for the fuzz/standalone links
# shellcheck disable=SC2086
$CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS $INC -c mayhem/shim/ArduinoShim.cpp -o "$OUT/ArduinoShim.o"
# shellcheck disable=SC2086
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"
# The run-once driver is C: compile it as C so clang++ does not mangle its LLVMFuzzerTestOneInput ref.
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

for h in $HARNESSES; do
  # libFuzzer binary (compiled with the fuzzer's coverage instrumentation) -> /mayhem/<h>_fuzzer
  # shellcheck disable=SC2086
  $CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE $INC \
    "mayhem/harnesses/${h}_fuzzer.cpp" "$OUT/ArduinoShim.o" "$OUT/lsan_off.o" -o "$SRC/${h}_fuzzer"
  # standalone reproducer (no libFuzzer) -> /mayhem/<h>_fuzzer-standalone
  # shellcheck disable=SC2086
  $CXX $CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS $INC \
    "mayhem/harnesses/${h}_fuzzer.cpp" "$OUT/ArduinoShim.o" "$OUT/lsan_off.o" "$OUT/standalone_main.o" \
    -o "$SRC/${h}_fuzzer-standalone"
done

# Functional oracle (run by mayhem/test.sh): loopback send->receive tests, built with NORMAL flags.
for t in ir_loopback_test tinyir_test; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD -O1 $COVERAGE_FLAGS $INC "mayhem/tests/$t.cpp" mayhem/shim/ArduinoShim.cpp -o "$OUT/$t"
done
# Upstream's own self-checking suite, examples/UnitTest/UnitTest.ino, compiled unchanged inside
# mayhem/tests/unittest_ino_test.cpp. USE_NO_SEND_PWM is the sketch's documented mode for wiring the send
# pin straight to the receive pin; the driver simulates that wire and the 50 us receive timer.
# shellcheck disable=SC2086
$CXX $CXXSTD -O1 $COVERAGE_FLAGS -DUSE_NO_SEND_PWM $INC mayhem/tests/unittest_ino_test.cpp mayhem/shim/ArduinoShim.cpp \
  -o "$OUT/unittest_ino_test"
echo "build.sh: built $(for h in $HARNESSES; do printf '%s_fuzzer ' "$h"; done)and the tests"
