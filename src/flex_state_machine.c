#include "flex_state_machine.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include <assert.h>
#include <string.h>

#ifdef DEBUG
#include <stdio.h>
#define debug_printf printf
#else
#define debug_printf(...)
#endif

/// Uncomment to see when RESYNC messages are received
// #define DEBUG_RESYNC

/*************
 * Prototypes *
 *************/

static flex_state_t rx_fsk_handler(flex_payload_t* flex_payload, const uint8_t* payload,
								   size_t len);

/***********************
 * Initial RX Functions *
 ***********************/

flex_state_t initial_rx_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len)
{
	flex_state_t next_state = FLEX_STATE_WAIT_FOR_RX;

	// Reset flex frame state
	flex_payload->frame_valid = false;

	if(len != 8)
	{
		debug_printf("Invalid packet length, returning to WAIT_FOR_RX state: %lu\n", len);
	}
	else
	{
		// The payload buffer may not be aligned, so copy out each field
		uint16_t sync_a2_hdr;
		memcpy(&sync_a2_hdr, &payload[2], sizeof(sync_a2_hdr));
		uint16_t sync_a2_hdr_swapped = SWAP_ENDIAN_16(sync_a2_hdr);
		if(count_set_bits(sync_a2_hdr_swapped ^ (uint16_t)~FLEX_SYNC_A2) > 4)
		{
			debug_printf("Invalid sync A2 value: 0x%x, expected: 0x%x\n", sync_a2_hdr_swapped,
						 (uint16_t)~FLEX_SYNC_A2);
			return FLEX_STATE_WAIT_FOR_RX;
		}

		uint16_t sync_a1_hdr;
		memcpy(&sync_a1_hdr, payload, sizeof(sync_a1_hdr));
		next_state = check_sync_a1(flex_payload, sync_a1_hdr);

		if(next_state != FLEX_STATE_WAIT_FOR_RX)
		{
			uint32_t fiw_raw;
			memcpy(&fiw_raw, &payload[4], sizeof(fiw_raw));
			debug_printf("FIW Raw, unswapped: 0x%x\n", fiw_raw);
			next_state = process_fiw(SWAP_ENDIAN_32(fiw_raw), &flex_payload->frame, next_state);
		}
	}

	return next_state;
}

/******************
 * 2FSK  Functions *
 ******************/

flex_state_t rx_fsk_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len)
{
	size_t offset = 0;
	uint8_t num_phases = 0;
	bool expect_c_bar = false;

	switch(flex_payload->mode)
	{
		case FLEX_MODE_2FSK_1600BPS:
			num_phases = 1;
			expect_c_bar = true;
			break;
		case FLEX_MODE_2FSK_3200BPS:
			num_phases = 2;
			expect_c_bar = true;
			break;
		case FLEX_MODE_4FSK_3200BPS:
			num_phases = 2;
			break;
		case FLEX_MODE_4FSK_6400BPS:
			num_phases = 4;
			break;
		default:
			assert(0);
	}

	// 2-FSK payloads are the raw bits received after sync B, so they start with C-bar (and at
	// 3200 bps, the last byte of sync B). 4-FSK payloads come from flex_4fsk_sync(), which
	// consumes C-bar, so they start with block 0.
	if(expect_c_bar)
	{
		// With the radio configuration for 3200bps 2-FSK, we end up receiving
		// an extra 8 bits of the B sync field. So if payload[0] is 0x55, we're
		// going to strip it off via an offset.
		while((offset < len) && (count_set_bits(payload[offset] ^ 0x55) < 3))
		{
			offset++;
		}

		// Check that C-bar is next, or we've failed to RX
		uint16_t sync_c_hdr = 0;
		if(offset + sizeof(sync_c_hdr) <= len)
		{
			memcpy(&sync_c_hdr, &payload[offset], sizeof(sync_c_hdr));
		}
		uint16_t sync_c_hdr_swapped = SWAP_ENDIAN_16(sync_c_hdr);
		if(count_set_bits(sync_c_hdr_swapped ^ (uint16_t)~FLEX_SYNC_C) > 4)
		{
			debug_printf("Invalid sync C value: 0x%x, expected: 0x%x\n", sync_c_hdr_swapped,
						 (uint16_t)~FLEX_SYNC_C);
			debug_printf("Payload:\n");
			for(unsigned i = 0; i < len; i++)
			{
				debug_printf("0x%02x, ", payload[i]);
			}
			debug_printf("\n");

			return FLEX_STATE_PREPARE_FOR_RX;
		}

		offset += sizeof(uint16_t); // bypass C-bar
	}

	len -= offset;

	debug_printf("Interpreting FLEX frame (len: %lu)\n", len);

	for(uint8_t phase = 0; phase < num_phases; phase++)
	{
		convert_to_blocks(&payload[offset], len, flex_payload->mode, &flex_payload->frame, phase);
		validate_blocks(&flex_payload->frame);

		// Next, process the block information word
		uint32_t biw_raw = *(const uint32_t*)(&(flex_payload->frame.blocks[0].word[0]));
		bool result = process_biw(biw_raw, &flex_payload->frame);
		if(!result)
		{
			debug_printf("Invalid BIW, skipping phase.\n");
			continue;
		}

		parse_for_additional_biws(&flex_payload->frame);

		flex_payload->frame.radio_id = flex_payload->radio_id;
		find_all_non_instruction_vectors(&flex_payload->frame);
		// TODO: find_all_instruction_vectors(&frame);
	}

	// Back to RX!
	return FLEX_STATE_PREPARE_FOR_RX;
}

/******************
 * 4FSK  Functions *
 ******************/

size_t flex_4fsk_sync(flex_payload_t* flex_payload, uint8_t* payload, size_t len, uint8_t* buffer,
					  size_t capacity)
{
	enum
	{
		SYNC_SAMPLES = 20
	};
	int16_t sync_decoded[SYNC_SAMPLES];
	size_t working_len = (len > sizeof(sync_decoded)) ? sizeof(sync_decoded) : (len & ~(size_t)1);

	assert(working_len >= 32);

	condition_data_4fsk(payload, working_len, (uint8_t*)&sync_decoded[0]);
	size_t best_index = sync_4fsk_find_peak((const uint8_t*)sync_decoded, working_len);
	debug_printf("Peak index: %u\n", (unsigned)best_index);

	// The correlator peaks on the first C-bar symbol, but the CSI matrix expects its window to
	// start one symbol later (main tap in csi[1]). On an ideal channel this yields
	// csi = {0, A, 0, DC}; starting at best_index shifts the main tap into csi[0].
	csi_compute(flex_payload->dfe.csi, &sync_decoded[best_index + 1]);
	if(!csi_is_valid(flex_payload->dfe.csi))
	{
		debug_printf("Invalid CSI: %d %d %d %d\n", flex_payload->dfe.csi[0],
					 flex_payload->dfe.csi[1], flex_payload->dfe.csi[2], flex_payload->dfe.csi[3]);
		return 0;
	}

	dfe_compute_coeff(&flex_payload->dfe);
	best_index += 7;

	flex_payload->dfe.sample = (int16_t)(sync_decoded[best_index] - flex_payload->dfe.csi[3]);
	best_index++;

	flex_payload->dfe.shift_reg = (uint8_t)~((FLEX_SYNC_C) >> 2);
	dfe_compute(&flex_payload->dfe, (int16_t)(sync_decoded[best_index] - flex_payload->dfe.csi[3]));
	best_index++;
	flex_payload->dfe.count = 0;

	size_t starting_index = best_index * 2;
	if(starting_index >= len)
	{
		return 0;
	}

	size_t remaining_length = (len - starting_index) & ~(size_t)1;
	return handle_4fsk_rx(flex_payload, buffer, capacity, &payload[starting_index],
						  remaining_length);
}

size_t handle_4fsk_rx(flex_payload_t* flex_payload, uint8_t* buffer, size_t remaining_capacity,
					  uint8_t* rx_payload, size_t len)
{
	// This requires even numbers
	assert(!(len & 1));

	// Condition bytes in payload
	condition_data_4fsk(rx_payload, len, rx_payload);

	size_t len_converted = len >> 1;
	size_t added_count = 0;

	for(unsigned i = 0; i < len_converted; i++)
	{
		// rx_payload may not be aligned for int16_t access
		int16_t value;
		memcpy(&value, &rx_payload[i * sizeof(value)], sizeof(value));
		value = (int16_t)(value - flex_payload->dfe.csi[3]);
		dfe_compute(&flex_payload->dfe, value);
		if(flex_payload->dfe.count & 0xFC)
		{
			buffer[added_count] = (uint8_t)flex_payload->dfe.shift_reg;
			flex_payload->dfe.count = 0;
			added_count++;

			if(added_count == remaining_capacity)
			{
				break;
			}
		}
	}

	return added_count;
}

/*******************
 * State Entry Func *
 *******************/

flex_state_t interpret_message(const flex_state_t curr_state, flex_payload_t* flex_payload,
							   uint8_t* payload, size_t len)
{
	flex_state_t next_state = FLEX_STATE_WAIT_FOR_RX;

	switch(curr_state)
	{
		case FLEX_STATE_WAIT_FOR_RX:
			next_state = initial_rx_handler(flex_payload, payload, len);
			break;
		case FLEX_STATE_2FSK_RX:
		case FLEX_STATE_4FSK_RX:
			next_state = rx_fsk_handler(flex_payload, payload, len);
			break;
		case FLEX_STATE_MAX:
		default:
			assert(0 && "Invalid state");
	};

	return next_state;
}

void flex_decoder_register_timestamp_function(timestamp_func_t func)
{
	register_timestamp_function(func);
}

void flex_decoder_register_enqueue_func(enqueue_func_t func)
{
	register_enqueue_func(func);
}

void flex_decoder_register_addr_filter_func(addr_filter_func_t func)
{
	register_addr_filter_func(func);
}
