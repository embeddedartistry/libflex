#ifndef FLEX_STATE_MACHINE_H_
#define FLEX_STATE_MACHINE_H_

#include "flex_types.h"
#include <stddef.h>
#include <stdint.h>

flex_state_t interpret_message(const flex_state_t curr_state, flex_payload_t* flex_payload,
							   uint8_t* payload, size_t len);
/// Demodulates 4-FSK soft samples (AX5043 big-endian int16, one per symbol) using the DFE in
/// flex_payload->dfe, which must already be initialized (see flex_4fsk_sync()).
/// rx_payload is conditioned in place. Writes one byte per 4 symbols (MSB-first dibits) to buffer.
/// @returns the number of bytes written to buffer.
size_t handle_4fsk_rx(flex_payload_t* flex_payload, uint8_t* buffer, size_t remaining_capacity,
					  uint8_t* rx_payload, size_t len);

void flex_decoder_register_timestamp_function(timestamp_func_t func);
void flex_decoder_register_enqueue_func(enqueue_func_t func);
void flex_decoder_register_addr_filter_func(addr_filter_func_t func);

/// Synchronizes the 4-FSK DFE to the inverted Sync C sequence at the start of payload
/// (AX5043 soft samples), computes CSI and DFE coefficients, then demodulates the rest of
/// payload into buffer via handle_4fsk_rx(). payload is modified in place.
/// @returns the number of bytes written to buffer, or 0 if no usable C-bar was found.
size_t flex_4fsk_sync(flex_payload_t* flex_payload, uint8_t* payload, size_t len, uint8_t* buffer,
					  size_t capacity);

flex_state_t initial_rx_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len);

#endif // FLEX_STATE_MACHINE_H_
