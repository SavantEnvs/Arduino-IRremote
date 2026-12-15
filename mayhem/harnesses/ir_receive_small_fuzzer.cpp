// The ir_receive harness built in a second configuration: RAW_BUFFER_LENGTH 100 makes the raw
// buffer length/index types 8 bit (IRRawlenType = uint8_t, the code of upstream bug #1214), and
// enables the opt-in decoders Bang & Olufsen and OpenLASIR, which the default set leaves out (BEO
// replaces SONY and OPENLASIR replaces NEC/ONKYO, IRProtocol.h).
#define IR_FUZZ_VARIANT
#define RAW_BUFFER_LENGTH 100
#define DECODE_HASH
#define DECODE_DISTANCE_WIDTH
#define DECODE_BEO
#define DECODE_MAGIQUEST
#define DECODE_DENON
#define DECODE_KASEIKYO
#define DECODE_JVC
#define DECODE_LG
#define DECODE_SAMSUNG
#define DECODE_SONY
#define DECODE_RC5
#define DECODE_RC6
#define DECODE_LEGO_PF
#define DECODE_BOSEWAVE
#define DECODE_WHYNTER
#define DECODE_FAST
#define DECODE_OPENLASIR
#define DECODE_MARANTZ
#include "ir_receive_fuzzer.cpp"
