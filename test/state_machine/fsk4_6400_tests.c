/*
 * Copyright © 2026 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

#define FRAME_BYTES_6400BPS (11 * BYTES_TO_ADVANCE_PER_BLOCK_6400BPS)

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[2 + FRAME_BYTES_6400BPS] = {0};
static flex_frame_t source_frame = {0};

static struct
{
	unsigned count;
	uint32_t addr[2];
	flex_supported_format_e format[2];
	uint8_t length[2];
	char text[2][MAX_FLEX_MSG_BUF_LEN];
} msg;

static uint8_t enqueue_msg(uint8_t radio_id, uint32_t address, pager_time_t timestamp,
						   flex_supported_format_e format, uint8_t length, uint8_t* message)
{
	if(msg.count < 2)
	{
		msg.addr[msg.count] = address;
		msg.format[msg.count] = format;
		msg.length[msg.count] = length;
		memcpy(msg.text[msg.count], message,
			   length < sizeof(msg.text[0]) ? length : sizeof(msg.text[0]));
	}
	msg.count++;

	return 1;
}

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, sizeof(working_raw_payload));
	memset(&source_frame, 0, sizeof(flex_frame_t));
	memset(&msg, 0, sizeof(msg));

	payload.mode = FLEX_MODE_4FSK_6400BPS;

	flex_decoder_register_enqueue_func(enqueue_msg);

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	flex_decoder_register_enqueue_func(NULL);

	return 0;
}

// Writes a word into a 6400 bps block, using the interleaving read by get_flex_word()
static void put_flex_word_6400(uint8_t* block, uint8_t word_position, uint8_t phase, uint32_t word)
{
	uint8_t position = word_position | (phase << 3);
	position = (position << 2) | ((position >> 3) & 3);
	uint8_t* payload_byte = block + ((position >> 3) & 3);
	uint8_t bit_mask = 0x80 >> (position & 7);

	for(unsigned i = 0; i < 32; i++)
	{
		if(word & (0x80000000UL >> i))
		{
			payload_byte[i * 4] |= bit_mask;
		}
		else
		{
			payload_byte[i * 4] &= (uint8_t)~bit_mask;
		}
	}
}

// Copies one phase of a 3200 bps frame into one phase of the 6400 bps frame
static void put_phase_6400(const uint8_t* source, uint8_t source_phase, uint8_t phase)
{
	size_t offset = (source[0] == 0x55) ? 3 : 2; // Skip the sync B byte and C-bar

	convert_to_blocks(&source[offset], FLEX_WORKING_PAYLOAD_SIZE - offset, FLEX_MODE_2FSK_3200BPS,
					  &source_frame, source_phase);

	for(unsigned block = 0; block < 11; block++)
	{
		for(uint8_t word = 0; word < 8; word++)
		{
			put_flex_word_6400(&working_raw_payload[2 + block * BYTES_TO_ADVANCE_PER_BLOCK_6400BPS],
							   word, phase, source_frame.blocks[block].word[word]);
		}
	}
}

// Fills one phase of the 6400 bps frame with words that fail BCH validation
static void put_invalid_phase_6400(uint8_t phase)
{
	for(unsigned block = 0; block < 11; block++)
	{
		for(uint8_t word = 0; word < 8; word++)
		{
			put_flex_word_6400(&working_raw_payload[2 + block * BYTES_TO_ADVANCE_PER_BLOCK_6400BPS],
							   word, phase, 0xFFFFFFFF);
		}
	}
}

static void fsk4_6400_put_word_test(void** state)
{
	// Each phase must read back exactly what was written, without disturbing the others
	for(uint8_t phase = 0; phase < 4; phase++)
	{
		for(uint8_t word = 0; word < 8; word++)
		{
			put_flex_word_6400(&working_raw_payload[2], word, phase,
							   0x01234567UL * (uint32_t)(word + 1) ^ ((uint32_t)phase << 28));
		}
	}

	for(uint8_t phase = 0; phase < 4; phase++)
	{
		for(uint8_t word = 0; word < 8; word++)
		{
			assert_int_equal(
				get_flex_word(&working_raw_payload[2], word, FLEX_MODE_4FSK_6400BPS, phase),
				0x01234567UL * (uint32_t)(word + 1) ^ ((uint32_t)phase << 28));
		}
	}
}

static void fsk4_6400_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_4FSK_RX;

	working_raw_payload[0] = 0x12; // C-bar
	working_raw_payload[1] = 0x7b;
	put_phase_6400(fsk2_3200_alpha, 0, 0);
	put_invalid_phase_6400(1);
	put_phase_6400(fsk2_3200_short_addr_phase_b, 1, 2);
	put_invalid_phase_6400(3);

	current_state = interpret_message(current_state, &payload, working_raw_payload,
									  sizeof(working_raw_payload));

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check messages: phase A, then phase C
	assert_int_equal(msg.count, 2);
	assert_int_equal(msg.addr[0], 123455555);
	assert_int_equal(msg.format[0], FLEX_FORMAT_ALPHANUMERIC);
	assert_int_equal(msg.length[0], 37);
	assert_string_equal(msg.text[0], "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
	assert_int_equal(msg.addr[1], 1588792);
}

#pragma mark - Public Functions -

int state_machine_fsk4_6400_tests(void)
{
	const struct CMUnitTest fsk4_6400_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_6400_put_word_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_6400_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(fsk4_6400_test_list, NULL, NULL);
}
