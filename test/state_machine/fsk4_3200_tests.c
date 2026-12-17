/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[FLEX_WORKING_PAYLOAD_SIZE] = {0};

static struct
{
	unsigned count;
	uint32_t addr;
	flex_supported_format_e format;
	uint8_t length;
	char text[MAX_FLEX_MSG_BUF_LEN];
} msg;

static uint8_t enqueue_msg(uint8_t radio_id, uint32_t address, pager_time_t timestamp,
						   flex_supported_format_e format, uint8_t length, uint8_t* message)
{
	msg.count++;
	msg.addr = address;
	msg.format = format;
	msg.length = length;
	memcpy(msg.text, message, length < sizeof(msg.text) ? length : sizeof(msg.text));

	return 1;
}

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, FLEX_WORKING_PAYLOAD_SIZE);
	memset(&msg, 0, sizeof(msg));

	payload.mode = FLEX_MODE_4FSK_3200BPS;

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

// Demodulated 4-FSK 3200 bps frames use the same interleaved phase A/B layout as 2-FSK 3200 bps
// frames, but start with block 0: flex_4fsk_sync() consumes C-bar. Skip the sync B byte and C-bar
// of the 2-FSK captures.
#define ALPHA_FRAME_OFFSET 3
#define PHASE_B_FRAME_OFFSET 2

static void fsk4_3200_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_4FSK_RX;

	memcpy(working_raw_payload, &fsk2_3200_alpha[ALPHA_FRAME_OFFSET],
		   FLEX_WORKING_PAYLOAD_SIZE - ALPHA_FRAME_OFFSET);

	current_state = interpret_message(current_state, &payload, working_raw_payload,
									  FLEX_WORKING_PAYLOAD_SIZE - ALPHA_FRAME_OFFSET);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 123455555);
	assert_int_equal(msg.format, FLEX_FORMAT_ALPHANUMERIC);
	assert_int_equal(msg.length, 37);
	assert_string_equal(msg.text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

static void fsk4_3200_phaseb_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_4FSK_RX;

	memcpy(working_raw_payload, &fsk2_3200_short_addr_phase_b[PHASE_B_FRAME_OFFSET],
		   FLEX_WORKING_PAYLOAD_SIZE - PHASE_B_FRAME_OFFSET);

	current_state = interpret_message(current_state, &payload, working_raw_payload,
									  FLEX_WORKING_PAYLOAD_SIZE - PHASE_B_FRAME_OFFSET);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW against known good values
	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);
}

static void fsk4_3200_leading_sync_b_pattern_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_4FSK_RX;

	memcpy(working_raw_payload, &fsk2_3200_alpha[ALPHA_FRAME_OFFSET],
		   FLEX_WORKING_PAYLOAD_SIZE - ALPHA_FRAME_OFFSET);

	// The first byte holds bit 31 of eight different words, so overwriting it introduces at most
	// one correctable bit error per word. A 4-FSK frame must not be mistaken for the sync B byte
	// that precedes a 2-FSK frame.
	working_raw_payload[0] = 0x55;

	current_state = interpret_message(current_state, &payload, working_raw_payload,
									  FLEX_WORKING_PAYLOAD_SIZE - ALPHA_FRAME_OFFSET);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 123455555);
	assert_string_equal(msg.text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

#pragma mark - Public Functions -

int state_machine_fsk4_3200_tests(void)
{
	const struct CMUnitTest fsk4_3200_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_3200_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_phaseb_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_leading_sync_b_pattern_test, testSetup,
										testTeardown),
	};

	return cmocka_run_group_tests(fsk4_3200_test_list, NULL, NULL);
}
