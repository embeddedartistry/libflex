#ifndef FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_H_
#define FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_alpha
// A=100 DC=50 sigma=12.5 seed=101 lead_in=0 trailing=0 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_SIZE 5648
#define FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_C_BAR_START 0
extern const uint8_t fsk4_3200_v01_min_amp_no_preamble[FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_SIZE];

#endif // FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_H_
