#ifndef FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_H_
#define FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_alpha
// A=777 DC=388 sigma=97 seed=106 lead_in=1 trailing=0 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_SIZE 5650
#define FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_C_BAR_START 1
extern const uint8_t fsk4_3200_v06_one_symbol_preamble[FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_SIZE];

#endif // FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_H_
