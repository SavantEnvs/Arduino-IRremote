// Host stand-in for the Arduino core, so the header-only IRremote library compiles and runs on
// Linux for fuzzing and for the loopback self-test. Time is a fake clock (never sleeps); the IR
// receive pin level and the send pin writes are plain globals the harness drives / observes.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string>
#include <type_traits>

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define CHANGE 1
#define LED_BUILTIN 13
#define A0 14
#define A1 15
#define A2 16
#define A3 17
#define A4 18
#define A5 19
#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2
#define PROGMEM
#define PGM_P const char *
#define PSTR(s) (s)
class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define pgm_read_word(p) (*(const uint16_t *)(p))
#define pgm_read_dword(p) (*(const uint32_t *)(p))
#define memcpy_P memcpy
#define strcpy_P strcpy
#define strlen_P strlen
#define strncpy_P strncpy
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#define clockCyclesPerMicrosecond() (F_CPU / 1000000L)
#define microsecondsToClockCycles(a) ((a) * clockCyclesPerMicrosecond())
#define digitalPinToInterrupt(p) (p)
typedef bool boolean;
typedef uint8_t byte;

// ---- fake clock / pins (defined once, in ArduinoShim.cpp) ----
extern unsigned long g_micros;          // advances by 1 on every micros() call and by every delay
extern int g_pin;                       // level returned by digitalRead() (the IR receiver output)
extern void (*g_digitalWriteHook)(uint8_t pin, uint8_t val); // observer for send-pin writes (may be null)
// Called after every advance of the fake clock with the old and new time (null = nothing runs). The
// upstream UnitTest.ino build uses it as the 50 us receive timer interrupt; the fuzzers leave it null.
extern void (*g_clockHook)(unsigned long from, unsigned long to);
inline void shimAdvance(unsigned long us) {
    unsigned long from = g_micros;
    g_micros += us;
    if (g_clockHook) g_clockHook(from, g_micros);
}
inline unsigned long micros() { shimAdvance(1); return g_micros; }
inline unsigned long millis() { return g_micros / 1000; }
inline void delay(unsigned long ms) { shimAdvance(ms * 1000); }
inline void delayMicroseconds(unsigned int us) { shimAdvance(us); }
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t pin, uint8_t val) { if (g_digitalWriteHook) g_digitalWriteHook(pin, val); }
inline int digitalRead(uint8_t) { return g_pin; }
inline void noInterrupts() {}
inline void interrupts() {}
inline void analogWrite(uint8_t, int) {}
inline void yield() {}
inline void attachInterrupt(uint8_t, void (*)(void), int) {}
inline void detachInterrupt(uint8_t) {}
template<class T, class U> auto min(T a, U b) -> decltype(a < b ? a : b) { return a < b ? a : b; }
template<class T, class U> auto max(T a, U b) -> decltype(a > b ? a : b) { return a > b ? a : b; }

class String;

// Print formats like the Arduino core, appending to an in-memory buffer (out).
class Print {
public:
    std::string out;
    virtual ~Print() {}
    virtual size_t write(uint8_t c) { if (out.size() < (1u << 20)) out.push_back((char) c); return 1; }
    size_t write(const char *s) { size_t n = 0; while (*s) n += write((uint8_t) *s++); return n; }
    size_t write(const uint8_t *b, size_t l) { for (size_t i = 0; i < l; i++) write(b[i]); return l; }
    size_t print(const char *s) { return write(s); }
    size_t print(const __FlashStringHelper *s) { return write((const char *) s); }
    size_t print(char c) { return write((uint8_t) c); }
    size_t print(const String &s);
    size_t print(double d, int digits = 2) { char b[64]; snprintf(b, sizeof b, "%.*f", digits, d); return write(b); }
    size_t print(float d, int digits = 2) { return print((double) d, digits); }
    template<class T, typename std::enable_if<std::is_integral<T>::value || std::is_enum<T>::value, int>::type = 0>
    size_t print(T v, int base = DEC) {
        if (base == DEC) {
            char b[32];
            if (std::is_signed<T>::value) snprintf(b, sizeof b, "%lld", (long long) v);
            else snprintf(b, sizeof b, "%llu", (unsigned long long) v);
            return write(b);
        }
        unsigned long long u = (unsigned long long) (std::is_signed<T>::value ? (unsigned long) (long) v : (unsigned long long) v);
        if (base < 2) base = 10;
        char b[72]; int i = 71; b[i] = 0;
        do { int d = u % base; b[--i] = d < 10 ? '0' + d : 'A' + d - 10; u /= base; } while (u);
        return write(b + i);
    }
    size_t println() { return write("\r\n"); }
    template<class T> size_t println(T v) { size_t n = print(v); return n + println(); }
    template<class T> size_t println(T v, int f) { size_t n = print(v, f); return n + println(); }
    void flush() {}
};

class String : public std::string {
public:
    using std::string::string;
    String() {}
    String(const std::string &s) : std::string(s) {}
    String(const char *s) : std::string(s ? s : "") {}
    String(const __FlashStringHelper *s) : std::string((const char *) s) {}
    String(char c) : std::string(1, c) {}
    template<class T, typename std::enable_if<std::is_integral<T>::value, int>::type = 0>
    String(T v, int base = DEC) { Print p; p.print(v, base); assign(p.out); }
    String &operator+=(const __FlashStringHelper *s) { append((const char *) s); return *this; }
    String &operator+=(const char *s) { append(s); return *this; }
    String &operator+=(char c) { push_back(c); return *this; }
    String &operator+=(const String &s) { append(s); return *this; }
    template<class T> bool concat(T v) { *this += String(v); return true; }
    bool concat(const char *s) { append(s); return true; }
    bool concat(const __FlashStringHelper *s) { append((const char *) s); return true; }
    bool concat(char c) { push_back(c); return true; }
    bool reserve(size_t n) { std::string::reserve(n); return true; }
};
inline size_t Print::print(const String &s) { return write(s.c_str()); }

class HardwareSerial : public Print {
public:
    void begin(long) {}
    operator bool() { return true; }
    int available() { return 0; }
    int read() { return -1; }
};
extern HardwareSerial Serial;

// IRremote's src/private/IRTimer.hpp has no timer code for a host CPU (it #errors). Skip it via its
// include guard and provide the three receive-timer hooks IRReceive.hpp calls as no-ops: the harness
// itself calls IrReceiver.ReceiveInterruptHandler() once per simulated 50 us tick.
// g_receiveTimerEnabled records the enable state for a test that simulates the timer (g_clockHook).
#define _IR_TIMER_HPP
extern bool g_receiveTimerEnabled;
inline void timerConfigForReceive() {}
inline void timerEnableReceiveInterrupt() { g_receiveTimerEnabled = true; }
inline void timerDisableReceiveInterrupt() { g_receiveTimerEnabled = false; }
