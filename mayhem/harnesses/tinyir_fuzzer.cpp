// Fuzz TinyIRReceiver: the small, edge-driven NEC/ONKYO receiver (TinyIRReceiver.hpp), separate from
// IRrecv. Its pin-change ISR IRPinChangeInterruptHandler() measures the time between edges with
// micros() and runs the bit state machine; decodeTinyIRReceiver() hands out the decoded frame.
//
// Input: a sequence of little-endian u16 gaps in microseconds. For each, the fake clock advances by
// the gap, the receive pin toggles, and the ISR runs, exactly as one input edge would trigger it.
#define IR_RECEIVE_PIN 2
#include <Arduino.h>
#include <TinyIRReceiver.hpp>

#define IR_FUZZ_MAX_EDGES 4096

static void poll() {
    TinyIRReceiverDataStruct d;
    if (decodeTinyIRReceiver(&d)) {
        printTinyIRReceiverResultMinimal(&Serial, &d);
        Serial.out.clear();
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    // Fresh receiver state and clock per input.
    g_micros = 100000;
    g_pin = HIGH;
    Serial.out.clear();
    memset(&TinyIRReceiverControl, 0, sizeof TinyIRReceiverControl);
    memset(const_cast<TinyIRReceiverDataStruct *>(&TinyIRReceiverData), 0, sizeof TinyIRReceiverData);
    initPCIInterruptForTinyIRReceiver();

    size_t count = size / 2;
    if (count > IR_FUZZ_MAX_EDGES) count = IR_FUZZ_MAX_EDGES;
    for (size_t i = 0; i < count; i++) {
        g_micros += (unsigned) (data[2 * i] | (data[2 * i + 1] << 8));
        g_pin = !g_pin;
        IRPinChangeInterruptHandler();
        poll();
    }
    return 0;
}
