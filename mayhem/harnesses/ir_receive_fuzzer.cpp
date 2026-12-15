// Fuzz the IRremote receiver: the 50 us sampling ISR (IRrecv::ReceiveInterruptHandler) and every
// protocol decoder behind IRrecv::decode(), plus the print / Pronto-dump code that formats a
// received frame. The untrusted input is the IR signal itself.
//
// Input: a sequence of little-endian u16 durations, in 50 us ticks, alternating mark (pin LOW,
// receivers are active low) and space (pin HIGH). Each duration is reduced mod 512 ticks (25.6 ms),
// which still covers the 8 ms record gap that ends a frame. A final long space flushes the last frame.
#ifndef IR_FUZZ_VARIANT
// Library default protocol set: with no DECODE_* defined, IRProtocol.h enables every decoder
// except the opt-in BEO and OPENLASIR (those are in the ir_receive_small build).
#define RAW_BUFFER_LENGTH 750 // the library's default for non-AVR targets with enough RAM
#endif
#include <Arduino.h>
#include <IRremote.hpp>

#define IR_FUZZ_RECEIVE_PIN 2
#define IR_FUZZ_MAX_DURATIONS 2048

static void ticks(int level, unsigned n) {
    g_pin = level;
    for (unsigned k = 0; k < n; k++) {
        g_micros += MICROS_PER_TICK;
        IrReceiver.ReceiveInterruptHandler();
    }
}

static void consume() {
    if (IrReceiver.decode()) {
        IrReceiver.printIRResultShort(&Serial);
        IrReceiver.printIRSendUsage(&Serial);
        IrReceiver.printIRResultRawFormatted(&Serial, true);
        IrReceiver.printIRResultAsCVariables(&Serial);
        IrReceiver.compensateAndPrintIRResultAsCArray(&Serial, true);
        IrReceiver.compensateAndPrintIRResultAsPronto(&Serial);
        String pronto;
        IrReceiver.compensateAndStorePronto(&pronto);
        Serial.out.clear();
        IrReceiver.resume();
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    // Every input starts from a freshly constructed receiver and a zeroed clock, so repeat
    // detection (lastDecoded*) and gap tracking never carry over from a previous input.
    g_micros = 0;
    g_pin = HIGH;
    sMicrosAtLastStopTimer = 0;
    Serial.out.clear();
    // IRrecv() leaves members such as lastDecodedProtocol uninitialized; copy the global as it was
    // constructed at startup (zero-initialized static storage) instead.
    static const IRrecv sPristine = IrReceiver;
    IrReceiver = sPristine;
    IrReceiver.begin(IR_FUZZ_RECEIVE_PIN);
    ticks(HIGH, 200); // idle line before the first mark

    size_t count = size / 2;
    if (count > IR_FUZZ_MAX_DURATIONS) count = IR_FUZZ_MAX_DURATIONS;
    for (size_t i = 0; i < count; i++) {
        unsigned t = (unsigned) (data[2 * i] | (data[2 * i + 1] << 8)) % 512;
        ticks((i & 1) ? HIGH : LOW, t ? t : 1);
        consume();
    }
    ticks(HIGH, 400);
    consume();
    return 0;
}
