/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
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

	payload.mode = FLEX_MODE_2FSK_3200BPS;

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

/**
 * Helper: run the full 3200bps decode pipeline on working_raw_payload.
 * Handles the leading 0x55 sync byte(s) and the 2-byte sync C header.
 * Decodes phase 0. Returns true if process_biw succeeds.
 */
static bool run_3200_decode_pipeline(uint8_t phase)
{
	uint8_t offset = 0;
	size_t len = FLEX_WORKING_PAYLOAD_SIZE;

	/* For 3200bps captures, leading 0x55 bytes may appear from the B sync field */
	while(count_set_bits(working_raw_payload[offset] ^ 0x55) < 3)
	{
		offset++;
		len--;
	}

	offset += 2; /* Bypass sync C header (2 bytes) */
	len -= 2;

	convert_to_blocks(&working_raw_payload[offset], len, payload.mode, &payload.frame, phase);
	validate_blocks(&payload.frame);

	uint32_t biw_raw = *(const uint32_t*)(&(payload.frame.blocks[0].word[0]));
	return process_biw(biw_raw, &payload.frame);
}

static void fsk2_3200_test_alpha_biw(void** state)
{
	/*
	 * Decode the alpha message payload and verify BIW fields match the
	 * values validated by the state machine tests.
	 */
	memcpy(working_raw_payload, fsk2_3200_alpha, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_3200_decode_pipeline(0);
	assert_true(result);

	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);
}

static void fsk2_3200_test_alpha_address(void** state)
{
	/* After decoding, the address in the frame must be non-zero */
	memcpy(working_raw_payload, fsk2_3200_alpha, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_3200_decode_pipeline(0);
	assert_true(result);

	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
}

static void fsk2_3200_test_alpha_vec_count(void** state)
{
	/* Vector count must be positive for a valid frame */
	memcpy(working_raw_payload, fsk2_3200_alpha, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_3200_decode_pipeline(0);
	assert_true(result);

	int vec_count =
		(int)(payload.frame.biw.vector_start - payload.frame.biw.eob_info) - 1;
	assert_true(vec_count > 0);
}

static void fsk2_3200_test_short_addr_phase_b_biw(void** state)
{
	/*
	 * This dataset contains a message on phase B (phase index 1).
	 * Verify BIW fields match the state machine test expectations.
	 */
	memcpy(working_raw_payload, fsk2_3200_short_addr_phase_b, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_3200_decode_pipeline(1);
	assert_true(result);

	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);
}

static void fsk2_3200_test_short_addr_phase_b_address(void** state)
{
	/* After decoding the phase B frame, the address must be non-zero */
	memcpy(working_raw_payload, fsk2_3200_short_addr_phase_b, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_3200_decode_pipeline(1);
	assert_true(result);

	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
}

#pragma mark - Public Functions -

int fsk2_3200_tests(void)
{
	const struct CMUnitTest fsk2_3200_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk2_3200_test_alpha_biw, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_3200_test_alpha_address, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_3200_test_alpha_vec_count, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_3200_test_short_addr_phase_b_biw, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_3200_test_short_addr_phase_b_address, testSetup,
										testTeardown),
	};

	return cmocka_run_group_tests(fsk2_3200_test_list, NULL, NULL);
}
