#ifndef FSK4_3200_SYNTHETIC_H_
#define FSK4_3200_SYNTHETIC_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of fsk2_3200_alpha: Alphanumeric page to A123455555
// One sample per symbol, big-endian int16, soft value stored << 2

/// Number of symbols in the data portion of a 3200 bps frame (11 blocks * 256 symbols)
#define FSK4_3200_DATA_SYMBOLS 2816

/// Data portion only: sample 0 is the first symbol of block 0.
#define FSK4_3200_SYNTHETIC_ALIGNED_SIZE 5632
extern const uint8_t fsk4_3200_synthetic_aligned[FSK4_3200_SYNTHETIC_ALIGNED_SIZE];

/// 40 alternating outer-level symbols, then C-bar (0x127B) as 8 four-level
/// symbols using the data's dibit mapping (-3,-1,-3,+3,-1,+1,+3,+1), then the data portion.
#define FSK4_3200_SYNTHETIC_C_BAR_START 40
#define FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS 48
#define FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE 5728
extern const uint8_t fsk4_3200_synthetic_with_sync[FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE];

#endif // FSK4_3200_SYNTHETIC_H_
