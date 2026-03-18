/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_1600.h"
#include "flex_decoder.h"
#include "tests.h"
#include <string.h>

static uint8_t offset = 0;
static size_t len = FLEX_WORKING_PAYLOAD_SIZE;
static flex_payload_t payload = {0};
static uint8_t working_raw_payload[FLEX_WORKING_PAYLOAD_SIZE] = {0};

static void decode_long_address_full_payload(void** state)
{
	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, FLEX_WORKING_PAYLOAD_SIZE);
	payload.mode = FLEX_MODE_2FSK_1600BPS;
	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);

	if(working_raw_payload[0] == 0x55)
	{
		// With the radio configuration for 3200bps 2-FSK, we end up receiving
		// an extra 8 bits of the B sync field. So if payload[0] is 0x55, we're
		// going to strip it off via an offset.
		offset = 1;
		len--;
	}

	offset += 2; // Bypass SYNC C
	len -= 2;
	uint8_t phase = 0;

	convert_to_blocks(&working_raw_payload[offset], len, payload.mode, &payload.frame, phase);
	validate_blocks(&payload.frame);

	uint32_t biw_raw = *(const uint32_t*)(&(payload.frame.blocks[0].word[0]));
	bool result = process_biw(biw_raw, &payload.frame);
	assert_true(result);

	unsigned vector_start = payload.frame.biw.vector_start;
	unsigned address_start = payload.frame.biw.address_start;
	int vec_count = (vector_start - payload.frame.biw.eob_info) - 1;

	assert_true(vec_count > 0);

	assert_true(VALIDATE_FAIL != validateWord(getWord(&payload.frame, address_start + 1),
											  TASK_REPAIR_1 | TASK_REPAIR_2));
	assert_true(VALIDATE_FAIL != validateWord(getWord(&payload.frame, address_start),
											  TASK_REPAIR_1 | TASK_REPAIR_2));

	assert_int_equal(decodeAddress(&payload.frame, address_start), 123456789);
}

static void decode_long_address_raw(void** state)
{
	assert_int_equal(longBinaryToCapcode(0x3843, 0xf187), 123455555);
	assert_true(isAddressLong(longBinaryToCapcode(0x3843, 0xf187)));
}

/* Tests for shortBinaryToCapcode() */

static void test_short_binary_to_capcode_minimum(void** state)
{
	/*
	 * SHORT_CAPCODE_CONVERSION = 32768 = 0x8000
	 * FLEX_SHORT_ADDRESS_MIN = 0x8001
	 * shortBinaryToCapcode(0x8001) = 0x8001 - 32768 = 1
	 */
	assert_int_equal(shortBinaryToCapcode(0x8001), 1);
}

static void test_short_binary_to_capcode_known_value(void** state)
{
	/*
	 * Verify the conversion for a typical capcode value.
	 * capcode = binary_address - SHORT_CAPCODE_CONVERSION (32768)
	 */
	assert_int_equal(shortBinaryToCapcode(32768 + 1000), 1000);
	assert_int_equal(shortBinaryToCapcode(32768 + 50000), 50000);
}

/* Tests for isAddressLong() */

static void test_is_address_long_with_long_capcode(void** state)
{
	/* FLEX_LONG_ADDRESS_CAPCODE_MIN = 2100225 */
	assert_true(isAddressLong(2100225));
	assert_true(isAddressLong(123456789));
	assert_true(isAddressLong(999999999));
}

static void test_is_address_long_with_short_capcode(void** state)
{
	/* Any capcode below FLEX_LONG_ADDRESS_CAPCODE_MIN uses short address encoding */
	assert_false(isAddressLong(1));
	assert_false(isAddressLong(1000));
	assert_false(isAddressLong(2100224));
}

static void test_is_address_long_boundary(void** state)
{
	/* Boundary condition: exactly at the long address threshold */
	assert_false(isAddressLong(2100224)); /* just below threshold */
	assert_true(isAddressLong(2100225)); /* exactly at threshold */
	assert_true(isAddressLong(2100226)); /* just above threshold */
}

/* Tests for longBinaryToCapcode() with additional known values */

static void test_long_binary_to_capcode_roundtrip_check(void** state)
{
	/*
	 * The known test value from the raw address test:
	 * longBinaryToCapcode(0x3843, 0xf187) = 123455555
	 * This is the cornerstone verification used in embedded artistry testing.
	 */
	uint32_t capcode = longBinaryToCapcode(0x3843, 0xf187);
	assert_int_equal(capcode, 123455555);

	/* The result must be classified as a long address */
	assert_true(isAddressLong(capcode));
}

static void test_long_binary_to_capcode_always_long(void** state)
{
	/*
	 * All capcodes produced by longBinaryToCapcode() must be in the long
	 * address range (>= FLEX_LONG_ADDRESS_CAPCODE_MIN = 2100225).
	 */
	uint32_t capcode = longBinaryToCapcode(0x3843, 0xf187);
	assert_true(capcode >= 2100225);
}

/* Tests for checkForLongAddress() using real frame data */

static void test_check_for_long_address_on_known_payload(void** state)
{
	/*
	 * fsk2_1600_numeric targets A123456789 which is a long address.
	 * After decoding we must detect that the address field uses 2 words.
	 */
	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, FLEX_WORKING_PAYLOAD_SIZE);
	payload.mode = FLEX_MODE_2FSK_1600BPS;
	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);

	uint8_t off = 0;
	size_t ln = FLEX_WORKING_PAYLOAD_SIZE;

	if(working_raw_payload[0] == 0x55)
	{
		off = 1;
		ln--;
	}
	off += 2;
	ln -= 2;

	convert_to_blocks(&working_raw_payload[off], ln, payload.mode, &payload.frame, 0);
	validate_blocks(&payload.frame);

	uint32_t biw_raw = *(const uint32_t*)(&(payload.frame.blocks[0].word[0]));
	bool result = process_biw(biw_raw, &payload.frame);
	assert_true(result);

	/* The address at address_start should be a long (2-word) address */
	assert_true(checkForLongAddress(&payload.frame, payload.frame.biw.address_start));
}

#pragma mark - Public Functions -

int decode_address_tests(void)
{
	const struct CMUnitTest decode_address_test_list[] = {
		cmocka_unit_test(decode_long_address_raw),
		cmocka_unit_test(decode_long_address_full_payload),
		cmocka_unit_test(test_short_binary_to_capcode_minimum),
		cmocka_unit_test(test_short_binary_to_capcode_known_value),
		cmocka_unit_test(test_is_address_long_with_long_capcode),
		cmocka_unit_test(test_is_address_long_with_short_capcode),
		cmocka_unit_test(test_is_address_long_boundary),
		cmocka_unit_test(test_long_binary_to_capcode_roundtrip_check),
		cmocka_unit_test(test_long_binary_to_capcode_always_long),
		cmocka_unit_test(test_check_for_long_address_on_known_payload),
	};

	return cmocka_run_group_tests(decode_address_test_list, NULL, NULL);
}
