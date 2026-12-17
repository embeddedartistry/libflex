#ifndef FSK4_3200_CAPTURED_H_
#define FSK4_3200_CAPTURED_H_

#include <stdint.h>

#define FSK4_3200_CAPTURED_SAMPLES 408
#define FSK4_3200_CAPTURED_C_BAR_START 27

// Numeric page (800 555 1212) to A123456789: preamble, C-bar, block 0, and part of block 1
// Raw AX5043 FIFO words (soft value << 2), one per symbol. Convert to big-endian bytes before use.
extern const uint16_t fsk4_3200_captured_softbits[FSK4_3200_CAPTURED_SAMPLES];

#endif // FSK4_3200_CAPTURED_H_
