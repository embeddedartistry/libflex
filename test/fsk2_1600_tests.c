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

/**
 * Helper: run the full 1600bps decode pipeline on the working_raw_payload buffer.
 * Handles any leading 0x55 sync byte (3200bps artifact) and the 2-byte sync C header.
 * Returns true if process_biw succeeds, false otherwise.
 */
static bool run_1600_decode_pipeline(void)
{
	uint8_t offset = 0;
	size_t len = FLEX_WORKING_PAYLOAD_SIZE;

	/* Handle potential extra 0x55 sync byte present in 3200bps captures */
	if(working_raw_payload[0] == 0x55)
	{
		offset = 1;
		len--;
	}

	offset += 2; /* Bypass sync C header (2 bytes) */
	len -= 2;

	uint8_t phase = 0;
	convert_to_blocks(&working_raw_payload[offset], len, payload.mode, &payload.frame, phase);
	validate_blocks(&payload.frame);

	uint32_t biw_raw = *(const uint32_t*)(&(payload.frame.blocks[0].word[0]));
	return process_biw(biw_raw, &payload.frame);
}

static void fsk2_1600_test_payload_numeric_long_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Verify BIW fields match known values for this payload */
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	/* Address words must be BCH-valid */
	unsigned addr_start = payload.frame.biw.address_start;
	assert_int_not_equal(validateWord(getWord(&payload.frame, addr_start), TASK_REPAIR_1 | TASK_REPAIR_2),
						 VALIDATE_FAIL);
	assert_int_not_equal(validateWord(getWord(&payload.frame, addr_start + 1), TASK_REPAIR_1 | TASK_REPAIR_2),
						 VALIDATE_FAIL);

	/* Decoded capcode must match the expected long address */
	uint32_t address = decodeAddress(&payload.frame, addr_start);
	assert_int_equal(address, 123456789);
	assert_true(isAddressLong(address));
}

static void fsk2_1600_test_payload_numeric_short_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric2, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Verify BIW fields */
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	/* Decoded address must be a valid non-zero capcode */
	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
}

static void fsk2_1600_test_payload_phonenum_long_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_long_addr, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Verify BIW fields */
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	/* This payload targets a long address */
	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
	assert_true(isAddressLong(address));
}

static void fsk2_1600_test_payload_phonenum_short_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_short_addr, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Verify BIW fields */
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	/* Decoded address must be valid */
	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
}

static void fsk2_1600_test_payload_short_numeric_long_addr(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_short_numeric_long_addr, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Verify BIW fields */
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	/* This payload targets a long address */
	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
	assert_true(isAddressLong(address));
}

static void fsk2_1600_test_payload_tone_short_addr(void** state)
{
	memcpy(working_raw_payload, fsk_1600_tone_short_addr, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Tone messages have a 2-word address field starting at block 1 */
	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);

	/* Decoded address must be valid */
	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
}

static void fsk2_1600_test_payload_alphanumeric_andrews_equipment(void** state)
{
	memcpy(working_raw_payload, fsk2_1600_alpha_andrews_equipment_short_addr,
		   FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	/* Alphanumeric messages have vector_start=2 */
	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);

	/* Decoded address must be valid */
	uint32_t address = decodeAddress(&payload.frame, payload.frame.biw.address_start);
	assert_int_not_equal(address, 0);
}

static void fsk2_1600_test_vec_count_positive(void** state)
{
	/*
	 * For any valid FLEX frame the number of vectors must be positive
	 * (there is at least one message per frame).
	 */
	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);

	bool result = run_1600_decode_pipeline();
	assert_true(result);

	int vec_count =
		(int)(payload.frame.biw.vector_start - payload.frame.biw.eob_info) - 1;
	assert_true(vec_count > 0);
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
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_short_numeric_long_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_tone_short_addr, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_payload_alphanumeric_andrews_equipment,
										testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_1600_test_vec_count_positive, testSetup,
										testTeardown),
	};

	return cmocka_run_group_tests(fsk2_1600_test_list, NULL, NULL);
}
