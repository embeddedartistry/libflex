#ifndef FSK4_3200_V04_PHASE_B_CLEAN_H_
#define FSK4_3200_V04_PHASE_B_CLEAN_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_short_addr_phase_b
// A=600 DC=-300 sigma=0 seed=104 lead_in=5 trailing=0 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V04_PHASE_B_CLEAN_SIZE 5658
#define FSK4_3200_V04_PHASE_B_CLEAN_C_BAR_START 5
extern const uint8_t fsk4_3200_v04_phase_b_clean[FSK4_3200_V04_PHASE_B_CLEAN_SIZE];

#endif // FSK4_3200_V04_PHASE_B_CLEAN_H_
