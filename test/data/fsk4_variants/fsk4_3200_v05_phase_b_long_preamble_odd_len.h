#ifndef FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_H_
#define FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_short_addr_phase_b
// A=150 DC=0 sigma=18.75 seed=105 lead_in=200 trailing=1 odd_byte=True
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_SIZE 6051
#define FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_C_BAR_START 200
extern const uint8_t fsk4_3200_v05_phase_b_long_preamble_odd_len[FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_SIZE];

#endif // FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_H_
