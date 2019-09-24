#include "flex_state_machine.h"
#include "am_util.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include <assert.h>

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_debug_printf
#else
#define debug_printf(...)
#endif

/// Uncomment to see when RESYNC messages are received
//#define DEBUG_RESYNC

/*************
 * Prototypes *
 *************/

static flex_state_t initial_rx_handler(flex_payload_t* flex_payload, const uint8_t* payload,
									   size_t len);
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
		uint16_t* sync_a2_hdr = (uint16_t*)&payload[2];
		uint16_t sync_a2_hdr_swapped = SWAP_ENDIAN_16(*sync_a2_hdr);
		if(count_set_bits(sync_a2_hdr_swapped ^ (uint16_t)~FLEX_SYNC_A2) > 4)
		{
			debug_printf("Invalid sync A2 value: 0x%x, expected: 0x%x\n", sync_a2_hdr_swapped,
						 (uint16_t)~FLEX_SYNC_A2);
			return FLEX_STATE_WAIT_FOR_RX;
		}

		uint16_t* sync_a1_hdr = (uint16_t*)payload;
		next_state = check_sync_a1(flex_payload, *sync_a1_hdr);

		if(next_state != FLEX_STATE_WAIT_FOR_RX)
		{
			next_state = process_fiw(SWAP_ENDIAN_32(*(uint32_t*)(&payload[4])),
									 &flex_payload->frame, next_state);
		}
	}

	return next_state;
}

/******************
 * 2FSK  Functions *
 ******************/

flex_state_t rx_fsk_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len)
{
	uint8_t offset = 0;

	while(count_set_bits(payload[offset] ^ 0x55) < 3)
	{
		// With the radio configuration for 3200bps 2-FSK, we end up receiving
		// an extra 8 bits of the B sync field. So if payload[0] is 0x55, we're
		// going to strip it off via an offset.
		offset++;
		len--;
	}

	debug_printf("Interpreting 2-FSK Message (len: %lu)\n", len);

	// First thing: check that C-bar is correct and in the first two bytes, or we've failed to RX
	const uint16_t* sync_c_hdr = (const uint16_t*)(&payload[offset]);
	uint16_t sync_c_hdr_swapped = SWAP_ENDIAN_16(*sync_c_hdr);
	if(count_set_bits(sync_c_hdr_swapped ^ (uint16_t)~FLEX_SYNC_C) > 4)
	{
		debug_printf("Invalid sync C value: 0x%x, expected: 0x%x\n", sync_c_hdr_swapped,
					 (uint16_t)~FLEX_SYNC_C);
		debug_printf("Payload:\n");
		for(unsigned i = 0; i < len + offset; i++)
		{
			debug_printf("0x%02x, ", payload[i]);
		}
		debug_printf("\n");

		return FLEX_STATE_PREPARE_FOR_RX;
	}

	offset += sizeof(uint16_t); // bypass C-bar
	len -= offset; // exclude C-bar

	uint8_t num_phases = 0;
	switch(flex_payload->mode)
	{
		case FLEX_MODE_2FSK_1600BPS:
			num_phases = 1;
			break;
		case FLEX_MODE_2FSK_3200BPS:
		case FLEX_MODE_4FSK_3200BPS:
			num_phases = 2;
			break;
		case FLEX_MODE_4FSK_6400BPS:
			num_phases = 4;
			break;
		default:
			assert(0);
	}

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
