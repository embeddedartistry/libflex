#ifndef FSK4_3200_V02_MAX_AMP_NEG_DC_H_
#define FSK4_3200_V02_MAX_AMP_NEG_DC_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_alpha
// A=1000 DC=-500 sigma=125 seed=102 lead_in=64 trailing=0 odd_byte=False
// One sample per symbol, big-endian int16, soft value stored << 2

#define FSK4_3200_V02_MAX_AMP_NEG_DC_SIZE 5776
#define FSK4_3200_V02_MAX_AMP_NEG_DC_C_BAR_START 64
extern const uint8_t fsk4_3200_v02_max_amp_neg_dc[FSK4_3200_V02_MAX_AMP_NEG_DC_SIZE];

#endif // FSK4_3200_V02_MAX_AMP_NEG_DC_H_
