// Functional oracle for IRremote (mayhem/test.sh runs it): a host loopback test. IrSender encodes a
// known frame per protocol; the shim records every write to the send pin (USE_NO_SEND_PWM: the pin
// carries the demodulated, active-low signal) with the fake clock; the recorded edges are replayed
// into IrReceiver's 50 us ISR, and decode() must return the protocol, address and command sent.
// A Pronto round trip (receive -> compensateAndStorePronto -> sendPronto -> receive) checks the
// Pronto writer and parser. Prints "PASS <name>" / "FAIL <name> ..." and a final RESULT line.
#define USE_NO_SEND_PWM
#define RAW_BUFFER_LENGTH 750
#include <Arduino.h>
#include <IRremote.hpp>
#include <vector>

#define SEND_PIN 3
struct Edge { unsigned long t; uint8_t v; };
static std::vector<Edge> edges;
static void hook(uint8_t pin, uint8_t v) { if (pin == SEND_PIN) edges.push_back({g_micros, v}); }
static int passed, failed;

static void ticks(int level, unsigned n) {
    g_pin = level;
    for (unsigned k = 0; k < n; k++) { g_micros += MICROS_PER_TICK; IrReceiver.ReceiveInterruptHandler(); }
}

// Replays the recorded send-pin edges into the receiver; returns decode() of the first frame.
static bool replay() {
    std::vector<Edge> e = edges;
    edges.clear();
    static const IRrecv sPristine = IrReceiver; // the global as constructed (zero-initialized members)
    IrReceiver = sPristine;
    IrReceiver.begin(2);
    ticks(HIGH, 2000); // 100 ms idle: longer than any repeat gap, so the frame is a fresh press
    for (size_t i = 0; i + 1 < e.size(); i++) {
        unsigned long d = e[i + 1].t - e[i].t;
        ticks(e[i].v ? HIGH : LOW, (unsigned) ((d + MICROS_PER_TICK / 2) / MICROS_PER_TICK));
    }
    ticks(HIGH, 400);
    return IrReceiver.decode();
}

static void check(const char *name, decode_type_t proto, uint16_t addr, uint16_t cmd) {
    bool ok = replay();
    IRData &d = IrReceiver.decodedIRData;
    if (ok && d.protocol == proto && d.address == addr && d.command == cmd) {
        printf("PASS %s\n", name);
        passed++;
    } else {
        printf("FAIL %s: decoded=%d protocol=%s address=0x%X command=0x%X (want %s 0x%X 0x%X)\n", name, ok,
                (const char *) getProtocolString(d.protocol), d.address, d.command, (const char *) getProtocolString(proto), addr, cmd);
        failed++;
    }
}

static void expect(const char *name, bool cond, const std::string &detail) {
    if (cond) { printf("PASS %s\n", name); passed++; }
    else { printf("FAIL %s: %s\n", name, detail.c_str()); failed++; }
}

int main() {
    g_digitalWriteHook = hook;
    IrSender.begin(SEND_PIN);

    IrSender.sendNEC(0x04, 0x08, 0);           check("NEC", NEC, 0x04, 0x08);
    IrSender.sendNEC(0x1234, 0x56, 0);         check("NEC_16bit_address", NEC, 0x1234, 0x56);
    IrSender.sendSamsung(0x0707, 0x02, 0);     check("Samsung", SAMSUNG, 0x07, 0x02);
    IrSender.sendSony(0x01, 0x15, 0, 12);      check("Sony12", SONY, 0x01, 0x15);
    IrSender.sendSony(0x1A, 0x33, 0, 15);      check("Sony15", SONY, 0x1A, 0x33);
    IrSender.sendRC5(0x0B, 0x22, 0);           check("RC5", RC5, 0x0B, 0x22);
    IrSender.sendRC6(0x0C, 0x44, 0);           check("RC6", RC6, 0x0C, 0x44);
    IrSender.sendDenon(0x05, 0x99, 0);         check("Denon", DENON, 0x05, 0x99);
    IrSender.sendJVC(0x03, 0x17, 0);           check("JVC", JVC, 0x03, 0x17);
    IrSender.sendLG(0x0B, 0x1234, 0);          check("LG", LG, 0x0B, 0x1234);
    IrSender.sendPanasonic(0x0123, 0x45, 0);   check("Panasonic", PANASONIC, 0x0123, 0x45);
    IrSender.sendBoseWave(0x6B, 0);            check("BoseWave", BOSEWAVE, 0, 0x6B);

    // Pronto: dump a received NEC frame as Pronto Hex, then send that text and receive it again.
    IrSender.sendNEC(0x31, 0xA7, 0);
    replay();
    String pronto;
    IrReceiver.compensateAndStorePronto(&pronto);
    expect("Pronto_dump_header", pronto.rfind("0000 006D 0022 0000 ", 0) == 0, "got '" + pronto.substr(0, 40) + "'");
    IrSender.sendPronto(pronto.c_str(), 0);
    check("Pronto_roundtrip_NEC", NEC, 0x31, 0xA7);

    // Text output of the receiver for a known frame.
    IrSender.sendNEC(0x04, 0x08, 0);
    replay();
    Serial.out.clear();
    IrReceiver.printIRResultShort(&Serial);
    expect("printIRResultShort", Serial.out.find("Protocol=NEC Address=0x4, Command=0x8, Raw-Data=0xF708FB04, 32 bits, LSB first") != std::string::npos,
            "got '" + Serial.out + "'");

    printf("RESULT passed=%d failed=%d\n", passed, failed);
    return failed != 0;
}
