#ifndef FSK4_3200_V08_MAX_AMP_CLEAN_H_
#define FSK4_3200_V08_MAX_AMP_CLEAN_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_alpha
// A=1000 DC=0 sigma=0 seed=108 lead_in=0 trailing=0 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V08_MAX_AMP_CLEAN_SIZE 5648
#define FSK4_3200_V08_MAX_AMP_CLEAN_C_BAR_START 0
extern const uint8_t fsk4_3200_v08_max_amp_clean[FSK4_3200_V08_MAX_AMP_CLEAN_SIZE];

#endif // FSK4_3200_V08_MAX_AMP_CLEAN_H_
