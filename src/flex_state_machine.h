#ifndef FLEX_STATE_MACHINE_H_
#define FLEX_STATE_MACHINE_H_

#include "flex_types.h"
#include <stddef.h>
#include <stdint.h>

flex_state_t interpret_message(const flex_state_t curr_state, flex_payload_t* flex_payload,
							   uint8_t* payload, size_t len);
size_t handle_4fsk_rx(flex_payload_t* flex_payload, uint8_t* buffer, size_t remaning_capacity,
					  uint8_t* rx_payload, size_t len);

void flex_decoder_register_timestamp_function(timestamp_func_t func);
void flex_decoder_register_enqueue_func(enqueue_func_t func);
void flex_decoder_register_addr_filter_func(addr_filter_func_t func);

flex_state_t initial_rx_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len);

#endif // FLEX_STATE_MACHINE_H_
