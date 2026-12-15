// Storage for the host Arduino shim's globals (mayhem/shim/Arduino.h).
#include "Arduino.h"
unsigned long g_micros;
int g_pin = HIGH;
void (*g_digitalWriteHook)(uint8_t, uint8_t);
void (*g_clockHook)(unsigned long, unsigned long);
bool g_receiveTimerEnabled;
HardwareSerial Serial;
