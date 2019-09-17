#ifndef FSK2_1600_A_H_
#define FSK2_1600_A_H_

#include <stdint.h>

#define FLEX_WORKING_PAYLOAD_SIZE 354

// Numeric payload to A123456789
extern const uint8_t fsk2_1600_numeric[FLEX_WORKING_PAYLOAD_SIZE];

// Numeric payload to A003456789 (short address)
extern const uint8_t fsk2_1600_numeric2[FLEX_WORKING_PAYLOAD_SIZE];

// Phone number (numeric) payload to A123455555
extern const uint8_t fsk2_1600_numeric_phonenum_long_addr[FLEX_WORKING_PAYLOAD_SIZE];

// Phone number (numeric) payload to A003455555 (short address)
extern const uint8_t fsk2_1600_numeric_phonenum_short_addr[FLEX_WORKING_PAYLOAD_SIZE];

// Short numeric payload to A123455555
extern const uint8_t fsk2_1600_short_numeric_long_addr[FLEX_WORKING_PAYLOAD_SIZE];

// Tone to A000455555
extern const uint8_t fsk_1600_tone_short_addr[FLEX_WORKING_PAYLOAD_SIZE];

extern const uint8_t fsk2_1600_alpha_andrews_equipment_short_addr[FLEX_WORKING_PAYLOAD_SIZE];

#endif
