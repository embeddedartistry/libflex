/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_1600.h"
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

	payload.mode = FLEX_MODE_2FSK_1600BPS;
	payload.radio_id = 1;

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

static void fsk2_1600_test_payload_numeric(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 123456789);
	assert_int_equal(msg.format, FLEX_FORMAT_NUMERIC);
	assert_int_equal(msg.length, 11);
	assert_string_equal(msg.text, "0123456789");
}

static void fsk2_1600_test_payload_numeric2(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric2, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);
}

static void fsk2_1600_test_payload_phonenum_long_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_long_addr, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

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
	assert_int_equal(msg.format, FLEX_FORMAT_NUMERIC);
	assert_int_equal(msg.length, 16);
	assert_string_equal(msg.text, "800 555 1212   ");
}

static void fsk2_1600_test_payload_phonenum_short_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_short_addr, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 3455555);
	assert_int_equal(msg.format, FLEX_FORMAT_NUMERIC);
	assert_int_equal(msg.length, 16);
	assert_string_equal(msg.text, "800 555 1212   ");
}

static void fsk2_1600_test_payload_short_numeric_long_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_short_numeric_long_addr, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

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
	assert_int_equal(msg.format, FLEX_FORMAT_SHORT);
	assert_int_equal(msg.length, 9);
	assert_string_equal(msg.text, "12345678");
}

static void fsk2_1600_test_payload_tone_short_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk_1600_tone_short_addr, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 455555);
	assert_int_equal(msg.format, FLEX_FORMAT_SHORT);
	assert_int_equal(msg.length, 5);
	assert_string_equal(msg.text, "tone");
}

static void fsk2_1600_test_alphanumeric_short_addr_andrews_equipment(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_alpha_andrews_equipment_short_addr,
		   FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 1588792);
	assert_int_equal(msg.format, FLEX_FORMAT_ALPHANUMERIC);
	assert_int_equal(msg.length, 37);
	assert_string_equal(msg.text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

#pragma mark - Public Functions -

int state_machine_fsk2_1600_tests(void)
{
	const struct CMUnitTest fsk2_1600_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_numeric, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_numeric2, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_phonenum_short_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_phonenum_long_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_short_numeric_long_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_tone_short_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_alphanumeric_short_addr_andrews_equipment,
										testSetup, testTeardown),
	};

	return cmocka_run_group_tests(fsk2_1600_test_list, NULL, NULL);
}
