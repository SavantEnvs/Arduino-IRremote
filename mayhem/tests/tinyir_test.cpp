// Functional oracle for TinyIRReceiver (mayhem/test.sh runs it): feeds hand-built NEC edge timings
// into IRPinChangeInterruptHandler() and checks decodeTinyIRReceiver() returns the address/command.
#define IR_RECEIVE_PIN 2
#include <Arduino.h>
#include <TinyIRReceiver.hpp>

static void edge(unsigned long gapMicros) { g_micros += gapMicros; g_pin = !g_pin; IRPinChangeInterruptHandler(); }

// One NEC frame: 9 ms mark, 4.5 ms space, 32 bits LSB first (560 us mark + 560/1690 us space), stop mark.
static void sendNEC(uint8_t addr, uint8_t cmd) {
    uint32_t raw = addr | ((uint32_t) (uint8_t) ~addr << 8) | ((uint32_t) cmd << 16) | ((uint32_t) (uint8_t) ~cmd << 24);
    g_micros += 100000; g_pin = HIGH;
    edge(0);    // falling edge: mark starts
    edge(9000); // space starts
    edge(4500);
    for (int i = 0; i < 32; i++) { edge(560); edge((raw >> i) & 1 ? 1690 : 560); }
    edge(560);  // stop mark ends
}

int main() {
    int passed = 0, failed = 0;
    initPCIInterruptForTinyIRReceiver();
    const uint8_t cases[][2] = { { 0x04, 0x08 }, { 0x5A, 0xC3 }, { 0xFF, 0x00 } };
    for (auto &c : cases) {
        sendNEC(c[0], c[1]);
        TinyIRReceiverDataStruct d;
        bool ok = decodeTinyIRReceiver(&d);
        if (ok && d.Address == c[0] && d.Command == c[1]) { printf("PASS TinyNEC_%02X_%02X\n", c[0], c[1]); passed++; }
        else { printf("FAIL TinyNEC_%02X_%02X: ok=%d address=0x%X command=0x%X\n", c[0], c[1], ok, d.Address, d.Command); failed++; }
    }
    printf("RESULT passed=%d failed=%d\n", passed, failed);
    return failed != 0;
}
