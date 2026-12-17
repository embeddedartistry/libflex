/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_1600.h"
#include "flex_decoder.h"
#include "tests.h"
#include <string.h>

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[FLEX_WORKING_PAYLOAD_SIZE] = {0};

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, FLEX_WORKING_PAYLOAD_SIZE);

	payload.mode = FLEX_MODE_2FSK_1600BPS;

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

// Converts the frame after C-bar into blocks and processes the BIW
static void decode_blocks(uint8_t phase)
{
	size_t offset = 0;

	// Some captures start with the last byte of the sync B field
	if(working_raw_payload[0] == 0x55)
	{
		offset++;
	}

	assert_int_equal(working_raw_payload[offset], 0x12);
	assert_int_equal(working_raw_payload[offset + 1], 0x7b);
	offset += 2;

	convert_to_blocks(&working_raw_payload[offset], FLEX_WORKING_PAYLOAD_SIZE - offset,
					  payload.mode, &payload.frame, phase);
	validate_blocks(&payload.frame);

	uint32_t biw_raw = *(const uint32_t*)(&(payload.frame.blocks[0].word[0]));
	assert_true(process_biw(biw_raw, &payload.frame));
}

static void fsk2_1600_test_payload_numeric_long_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);

	decode_blocks(0);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	assert_int_equal(decodeAddress(&payload.frame, payload.frame.biw.address_start), 123456789);
}

static void fsk2_1600_test_payload_numeric_short_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric2, FLEX_WORKING_PAYLOAD_SIZE);
}

static void fsk2_1600_test_payload_phonenum_long_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_long_addr, FLEX_WORKING_PAYLOAD_SIZE);

	decode_blocks(0);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	assert_int_equal(decodeAddress(&payload.frame, payload.frame.biw.address_start), 123455555);
}

static void fsk2_1600_test_payload_phonenum_short_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_short_addr, FLEX_WORKING_PAYLOAD_SIZE);

	decode_blocks(0);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	assert_int_equal(decodeAddress(&payload.frame, payload.frame.biw.address_start), 3455555);
}

#pragma mark - Public Functions -

int fsk2_1600_tests(void)
{
	const struct CMUnitTest fsk2_1600_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_numeric_long_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_numeric_short_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_phonenum_long_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_phonenum_short_addr, testSetup,
										testTeardown),
	};

	return cmocka_run_group_tests(fsk2_1600_test_list, NULL, NULL);
}
