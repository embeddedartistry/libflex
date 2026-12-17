#ifndef FSK4_3200_V07_PHASE_B_NEG_DC_H_
#define FSK4_3200_V07_PHASE_B_NEG_DC_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_short_addr_phase_b
// A=200 DC=-100 sigma=25 seed=107 lead_in=40 trailing=37 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V07_PHASE_B_NEG_DC_SIZE 5802
#define FSK4_3200_V07_PHASE_B_NEG_DC_C_BAR_START 40
extern const uint8_t fsk4_3200_v07_phase_b_neg_dc[FSK4_3200_V07_PHASE_B_NEG_DC_SIZE];

#endif // FSK4_3200_V07_PHASE_B_NEG_DC_H_
