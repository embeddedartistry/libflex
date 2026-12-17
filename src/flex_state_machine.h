#ifndef FLEX_STATE_MACHINE_H_
#define FLEX_STATE_MACHINE_H_

#include "flex_types.h"
#include <stddef.h>
#include <stdint.h>

/// Processes a received payload for the current state. The expected payload depends on the state:
/// - FLEX_STATE_WAIT_FOR_RX: the 8 bytes of sync 1 that follow bit sync: the two sync words
///   (see check_sync_a1()) and the frame information word.
/// - FLEX_STATE_2FSK_RX: the raw bits received after sync B. These start with C-bar (0x12 0x7B),
///   optionally preceded by the last byte of sync B (0x55), followed by the frame
///   (RX_LENGTH_1600BPS / RX_LENGTH_3200BPS bytes in total).
/// - FLEX_STATE_4FSK_RX: the demodulated frame from flex_4fsk_sync(), starting with block 0.
///   There is no C-bar: it is consumed during 4-FSK sync (704 bytes at 3200 bps,
///   RX_LENGTH_6400BPS bytes at 6400 bps).
flex_state_t interpret_message(const flex_state_t curr_state, flex_payload_t* flex_payload,
							   uint8_t* payload, size_t len);

/// Demodulates 4-FSK soft samples (AX5043 big-endian int16, one per symbol) using the DFE in
/// flex_payload->dfe, which must already be synchronized by flex_4fsk_sync(). Use it to continue
/// demodulating a frame whose samples arrive in chunks; rx_payload holds the samples that follow
/// the ones already processed, so it never contains C-bar. rx_payload is conditioned in place.
/// Writes one byte per 4 symbols (MSB-first dibits) to buffer.
/// @returns the number of bytes written to buffer.
size_t handle_4fsk_rx(flex_payload_t* flex_payload, uint8_t* buffer, size_t remaining_capacity,
					  uint8_t* rx_payload, size_t len);

void flex_decoder_register_timestamp_function(timestamp_func_t func);
void flex_decoder_register_enqueue_func(enqueue_func_t func);
void flex_decoder_register_addr_filter_func(addr_filter_func_t func);

/// Synchronizes the 4-FSK DFE to C-bar (inverted sync C) and demodulates the frame that follows.
///
/// payload holds AX5043 soft samples (big-endian int16, one per symbol). Requirements:
/// - C-bar must begin within the first 8 samples of payload; the timing search looks no further.
///   The caller discards the earlier part of sync 2 before calling.
/// - payload must hold at least 16 samples (32 bytes).
/// - The CSI is fitted to the received C-bar symbols assuming they have no symbol errors. A C-bar
///   symbol error corrupts the CSI, which usually loses the frame.
///
/// If the CSI does not describe a usable channel (no C-bar present, inverted polarity, or an
/// amplitude too small to equalize), nothing is demodulated. Otherwise the DFE is seeded with the
/// end of C-bar and the samples after C-bar are demodulated into buffer via handle_4fsk_rx().
/// buffer receives the frame starting with block 0, without C-bar, which is the format
/// interpret_message() expects in FLEX_STATE_4FSK_RX. payload is modified in place.
/// @returns the number of bytes written to buffer, or 0 if no usable C-bar was found.
size_t flex_4fsk_sync(flex_payload_t* flex_payload, uint8_t* payload, size_t len, uint8_t* buffer,
					  size_t capacity);

flex_state_t initial_rx_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len);

#endif // FLEX_STATE_MACHINE_H_
