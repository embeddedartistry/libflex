#ifndef FSK4_3200_V03_ODD_PREAMBLE_TRAILING_H_
#define FSK4_3200_V03_ODD_PREAMBLE_TRAILING_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_alpha
// A=350 DC=175 sigma=43.75 seed=103 lead_in=17 trailing=100 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V03_ODD_PREAMBLE_TRAILING_SIZE 5882
#define FSK4_3200_V03_ODD_PREAMBLE_TRAILING_C_BAR_START 17
extern const uint8_t fsk4_3200_v03_odd_preamble_trailing[FSK4_3200_V03_ODD_PREAMBLE_TRAILING_SIZE];

#endif // FSK4_3200_V03_ODD_PREAMBLE_TRAILING_H_
