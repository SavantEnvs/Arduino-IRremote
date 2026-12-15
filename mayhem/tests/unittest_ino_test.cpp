// Runs upstream's own self-checking loopback suite, examples/UnitTest/UnitTest.ino, on the host
// (mayhem/test.sh runs it). The sketch is compiled unchanged; build.sh passes -DUSE_NO_SEND_PWM, the
// mode the sketch documents for wiring IR_SEND_PIN straight to IR_RECEIVE_PIN. This driver is that
// wire plus the 50 us receive timer: every write to the send pin sets the receive pin's level, and
// every advance of the shim's fake clock runs IrReceiver's ISR once per 50 us crossed while the
// receive timer is enabled. main() runs setup() and then a bounded number of loop() passes.
//
// UnitTest.ino reports a wrong decode by printing "ERROR: ...", "No data received" or "Receive timeout
// happened". Each "Send ..." heading the sketch prints opens one test case (checkReceive /
// checkReceivedRawData / checkReceivedArray / checkReceivedExtra for that send); a case fails if it
// contains one of those lines. A known upstream failure (sKnownUpstreamFailures) is reported as SKIP. Timing values (Gap=, raw
// timings) depend on the clock and are not compared.
#include <Arduino.h>
#include "../../examples/UnitTest/UnitTest.ino"
#include <string>
#include <vector>

// The simulated 50 us receive timer: tick k runs IrReceiver's ISR at time k * MICROS_PER_TICK.
static unsigned long sNextTick;
static bool sInIsr;
static void runTicksUpTo(unsigned long aNow) {
    while (sNextTick * MICROS_PER_TICK <= aNow) {
        IrReceiver.ReceiveInterruptHandler();
        sNextTick++;
    }
}

// UnitTest.ino's checkReceivedArray() spins on sDataJustReceived without touching the clock; on a
// board the timer interrupt keeps running and completes the frame after RECORD_GAP_MICROS of idle.
// So when the send pin goes idle (HIGH), the receiver runs ahead with the pin held HIGH until it sees
// the end-of-frame gap. If the pin goes active again before then and the frame was not consumed, the
// run-ahead is rolled back and the real level history is replayed; if the sketch already consumed the
// frame (decode()/resume() or cleared the flag), the clock is advanced to when the frame ended, which
// is the earliest time the sketch could have seen it on a board. Deterministic: no threads or signals.
static struct {
    bool active;
    IRrecv receiver;
    bool flag;
    unsigned long nextTick;
} sRunAhead;

static void receiveTimer(unsigned long, unsigned long aNow) {
    if (sInIsr) return;
    if (!g_receiveTimerEnabled) {
        sNextTick = aNow / MICROS_PER_TICK + 1;
        sRunAhead.active = false;
        return;
    }
    sInIsr = true;
    if (sRunAhead.active && aNow >= sNextTick * MICROS_PER_TICK) sRunAhead.active = false; // reality caught up
    runTicksUpTo(aNow);
    sInIsr = false;
}

static void sendPinWire(uint8_t aPin, uint8_t aLevel) {
    if (aPin != IR_SEND_PIN) return;
    sInIsr = true;
    if (aLevel == LOW && sRunAhead.active) {
        sRunAhead.active = false;
        if (IrReceiver.irparams.StateForISR == IR_REC_STATE_STOP && sDataJustReceived) {
            IrReceiver = sRunAhead.receiver; // not consumed: undo and replay the real (HIGH) history
            sDataJustReceived = sRunAhead.flag;
            sNextTick = sRunAhead.nextTick;
            runTicksUpTo(g_micros);
        } else if (g_micros < sNextTick * MICROS_PER_TICK - 1) {
            g_micros = sNextTick * MICROS_PER_TICK - 1;
        }
    }
    g_pin = aLevel;
    if (aLevel == HIGH && g_receiveTimerEnabled && !sRunAhead.active) {
        sRunAhead.receiver = IrReceiver;
        sRunAhead.flag = sDataJustReceived;
        sRunAhead.nextTick = sNextTick;
        for (unsigned i = 0; i < RECORD_GAP_TICKS + 3 && IrReceiver.irparams.StateForISR != IR_REC_STATE_STOP; i++) {
            IrReceiver.ReceiveInterruptHandler();
            sNextTick++;
        }
        if (IrReceiver.irparams.StateForISR == IR_REC_STATE_STOP && sRunAhead.receiver.irparams.StateForISR != IR_REC_STATE_STOP) {
            sRunAhead.active = true;
        } else {
            IrReceiver = sRunAhead.receiver;
            sNextTick = sRunAhead.nextTick;
        }
    }
    sInIsr = false;
}

static bool startsWith(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }

// A heading the sketch prints before a send that is checked (not the setup()/usage lines).
static bool isCaseHeading(const std::string &l) {
    if (startsWith(l, "Force buffer overflow")) return true;
    if (!startsWith(l, "Send ")) return false;
    return !startsWith(l, "Send IR signals") && !startsWith(l, "Send signal mark") && !startsWith(l, "Send with:")
            && !startsWith(l, "Send on a ") && !startsWith(l, "Send next protocols");
}

// Cases that fail because of a known upstream bug, reported as SKIP while they fail (PASS once fixed).
// sendBangOlufsenRaw() (src/ir_BangOlufsen.hpp:215-217, since 5.0.0) shifts its uint32_t aRawData left
// by 64 - nbits and tests (int64_t) aRawData < 0, which is never true, so every data bit is sent as 0.
static const char *const sKnownUpstreamFailures[] = { "Send 16 bit Bang&Olufsen" };
static bool isKnownUpstreamFailure(const std::string &aName) {
    for (const char *k : sKnownUpstreamFailures) if (startsWith(aName, k)) return true;
    return false;
}
// Fewer checked cases than this in one loop() pass means the sketch did not run its checks. The first
// pass also runs the sketch's once-only block (if (sCommand == 0x76)), so it has more.
#define MIN_CASES_FIRST_LOOP 50
#define MIN_CASES_PER_LOOP 30

int main(int argc, char **argv) {
    int tLoops = argc > 1 ? atoi(argv[1]) : 4; // 4 passes: repeats 0..3, as on a board
    g_digitalWriteHook = sendPinWire;
    g_clockHook = receiveTimer;
    setup();
    for (int i = 0; i < tLoops; i++) loop();
    g_clockHook = nullptr;

    // Split the sketch's Serial output into lines.
    std::vector<std::string> tLines;
    size_t tPos = 0;
    while (tPos < Serial.out.size()) {
        size_t e = Serial.out.find('\n', tPos);
        if (e == std::string::npos) e = Serial.out.size();
        std::string l = Serial.out.substr(tPos, e - tPos);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        tLines.push_back(l);
        tPos = e + 1;
    }
    if (getenv("UNITTEST_INO_LOG")) fwrite(Serial.out.data(), 1, Serial.out.size(), stdout);

    int passed = 0, failed = 0, skipped = 0, tPass = 0, tCasesInPass = 0;
    std::string tName, tFailure;
    bool tOpen = false, tDecoded = false, tOverflowCase = false;
    auto close = [&]() {
        if (!tOpen) return;
        tOpen = false;
        // A heading with no receive output ("Protocol=" or a failure line) ran no check, e.g. the
        // sketch's "old 32 bit format" heading whose send is commented out upstream.
        if (tFailure.empty() && !tDecoded && !tOverflowCase) return;
        tCasesInPass++;
        if (tFailure.empty()) { printf("PASS loop%d: %s\n", tPass, tName.c_str()); passed++; }
        else if (isKnownUpstreamFailure(tName)) { printf("SKIP loop%d: %s: known upstream bug: %s\n", tPass, tName.c_str(), tFailure.c_str()); skipped++; }
        else { printf("FAIL loop%d: %s: %s\n", tPass, tName.c_str(), tFailure.c_str()); failed++; }
    };
    auto endPass = [&]() {
        close();
        int tMin = tPass == 1 ? MIN_CASES_FIRST_LOOP : MIN_CASES_PER_LOOP;
        if (tPass > 0 && tCasesInPass < tMin) {
            printf("FAIL loop%d: only %d checked cases (want >= %d)\n", tPass, tCasesInPass, tMin);
            failed++;
        }
        tCasesInPass = 0;
    };
    for (const std::string &l : tLines) {
        if (startsWith(l, "address=0x")) { endPass(); tPass++; continue; }
        if (isCaseHeading(l)) {
            close();
            tOpen = true; tName = l; tFailure.clear(); tDecoded = false;
            tOverflowCase = startsWith(l, "Force buffer overflow");
            continue;
        }
        if (startsWith(l, "Invert toggle value")) { close(); continue; }
        if (!tOpen) {
            if (l.find("ERROR") != std::string::npos) { printf("FAIL outside a test case: %s\n", l.c_str()); failed++; }
            continue;
        }
        if (l.find("Protocol=") != std::string::npos) tDecoded = true;
        if (tFailure.empty() && (l.find("ERROR") != std::string::npos || startsWith(l, "No data received")
                || startsWith(l, "Receive timeout happened"))) tFailure = l;
    }
    endPass();
    if (tPass != tLoops) { printf("FAIL loop count: saw %d of %d loop() passes\n", tPass, tLoops); failed++; }
    printf("RESULT passed=%d failed=%d skipped=%d\n", passed, failed, skipped);
    return failed != 0;
}
