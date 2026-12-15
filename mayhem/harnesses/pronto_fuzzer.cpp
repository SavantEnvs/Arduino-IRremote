// Fuzz IRsend::sendPronto(const char *): the Pronto Hex text parser (strtol loop into a stack
// array), the intro/repeat length arithmetic of sendPronto(uint16_t *, ...) and sendRaw/mark/space.
// Pronto Hex is the text format IR codes are shared in (remote databases, IrScrutinizer exports).
//
// Input: the low 3 bits of byte 0 are the repeat count as a signed 3-bit value (-4..3; sendPronto
// documents negative counts as "send the intro only"), the rest is the Pronto Hex string.
#include <Arduino.h>
#include <IRremote.hpp>

#define IR_FUZZ_SEND_PIN 3
// sendPronto(const char *) takes a NUL-terminated C string and puts strlen/5+1 numbers in a stack
// array; it is meant for codes of at most a few hundred numbers. 1 KiB is ~200 numbers, longer
// than any real Pronto code, and keeps the simulated send time (a busy loop on the fake clock) short.
#define IR_FUZZ_MAX_PRONTO 1024
// A Pronto Hex code always starts with a 4-number preamble (type, frequency code, intro pair count,
// repeat pair count: numbersInPreamble in ir_Pronto.hpp), i.e. "XXXX XXXX XXXX XXXX", 19 characters.
// sendPronto(const char *) reads the preamble without checking that the text holds one, so a text
// shorter than that is not Pronto Hex and is rejected here. (Shorter text makes sendPronto(uint16_t*)
// read aData[1..3] past the parsed array: an upstream bug outside the documented contract, not fuzzed.)
#define IR_FUZZ_MIN_PRONTO 19

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1 || size - 1 > IR_FUZZ_MAX_PRONTO) return -1;
    if (strnlen((const char *) data + 1, size - 1) < IR_FUZZ_MIN_PRONTO) return -1;
    g_micros = 0;
    Serial.out.clear();
    std::string text((const char *) data + 1, size - 1); // NUL-terminated copy (embedded NULs end it early)
    static const IRsend sPristine = IrSender; // the global as constructed at startup
    IrSender = sPristine;
    IrSender.begin(IR_FUZZ_SEND_PIN);
    int_fast8_t repeats = (int_fast8_t) ((data[0] & 3) - (data[0] & 4)); // -4..3
    IrSender.sendPronto(text.c_str(), repeats);
    return 0;
}
