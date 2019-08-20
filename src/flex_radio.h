#ifndef FLEX_RADIO_H_
#define FLEX_RADIO_H_

#include <stdint.h>
#include "flex_types.h"

typedef enum
{
  RADIO_929MHZ = 0, // 929.6125 MHz Radio
  RADIO_152_6_MHZ, // 152.6 MHz radio
} flex_radio_t;

void flex_radio_init(flex_radio_t radio);
int radio0_rx();
int radio1_rx();

// See flex_types.h for function pointer defs

void flex_register_timestamp_function(timestamp_func_t func);
void flex_register_enqueue_func(enqueue_func_t func);
void flex_register_addr_filter_func(addr_filter_func_t func);

#endif // FLEX_RADIO_H_
