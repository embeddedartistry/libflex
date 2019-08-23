#ifndef FSK4_H_
#define FSK4_H_

#include <stdint.h>

extern const uint8_t raw_soft_bits_fsk4_preamble[48];
extern const uint8_t raw_soft_bits_fsk4_6400_preamble[48];
extern const uint8_t demodulated_payload[716];
extern const uint8_t raw_soft_bits_fsk4_preamble_with_discard_bytes[96];
extern const uint8_t raw_soft_bits_fsk4_6400_preamble_with_discard_bytes[164];

#endif // FSK4_H_
