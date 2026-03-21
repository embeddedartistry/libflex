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
 * Helper: initialize payload/frame from a raw capture buffer.
 * Strips any leading 0x55 sync byte and the 2-byte sync C header, then
 * runs convert_to_blocks / validate_blocks / process_biw.
 * Returns the result of process_biw (false on BIW validation failure).
 */
static bool setup_frame(const uint8_t* data)
{
	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, FLEX_WORKING_PAYLOAD_SIZE);
	payload.mode = FLEX_MODE_2FSK_1600BPS;
	memcpy(working_raw_payload, data, FLEX_WORKING_PAYLOAD_SIZE);

	uint8_t off = 0;
	size_t ln = FLEX_WORKING_PAYLOAD_SIZE;

	if(working_raw_payload[0] == 0x55)
	{
		off = 1;
		ln--;
	}
	off += 2; /* bypass sync C header */
	ln -= 2;

	convert_to_blocks(&working_raw_payload[off], ln, payload.mode, &payload.frame, 0);
	validate_blocks(&payload.frame);

	uint32_t biw_raw = *(const uint32_t*)(&(payload.frame.blocks[0].word[0]));
	return process_biw(biw_raw, &payload.frame);
}

static void decode_long_address_full_payload(void** state)
{
	bool result = setup_frame(fsk2_1600_numeric);
	assert_true(result);

	unsigned address_start = payload.frame.biw.address_start;
	unsigned vector_start = payload.frame.biw.vector_start;
	int vec_count = (int)(vector_start - payload.frame.biw.eob_info) - 1;

	assert_true(vec_count > 0);

	assert_true(VALIDATE_FAIL !=
				validateWord(getWord(&payload.frame, address_start + 1), TASK_REPAIR_BOTH));
	assert_true(VALIDATE_FAIL !=
				validateWord(getWord(&payload.frame, address_start), TASK_REPAIR_BOTH));

	assert_int_equal(decodeAddress(&payload.frame, address_start), 123456789);
}

static void decode_long_address_raw(void** state)
{
	uint32_t capcode = longBinaryToCapcode(0x3843, 0xf187);
	assert_int_equal(capcode, 123455555);
	assert_true(isAddressLong(capcode));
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
	assert_true(isAddressLong(2100225));  /* exactly at threshold */
	assert_true(isAddressLong(2100226));  /* just above threshold */
}

/* Tests for longBinaryToCapcode() */

static void test_long_binary_to_capcode_roundtrip_check(void** state)
{
	/*
	 * The known test value from the raw address test:
	 * longBinaryToCapcode(0x3843, 0xf187) = 123455555
	 * This is the cornerstone verification used in embedded artistry testing.
	 * All outputs must classify as a long address.
	 */
	uint32_t capcode = longBinaryToCapcode(0x3843, 0xf187);
	assert_int_equal(capcode, 123455555);
	assert_true(isAddressLong(capcode));
	assert_true(capcode >= 2100225);
}

/* Tests for checkForLongAddress() using real frame data */

static void test_check_for_long_address_on_known_payload(void** state)
{
	/*
	 * fsk2_1600_numeric targets capcode 123456789 which is a long address.
	 * After decoding we must detect that the address field uses 2 words.
	 */
	bool result = setup_frame(fsk2_1600_numeric);
	assert_true(result);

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
		cmocka_unit_test(test_check_for_long_address_on_known_payload),
	};

	return cmocka_run_group_tests(decode_address_test_list, NULL, NULL);
}
