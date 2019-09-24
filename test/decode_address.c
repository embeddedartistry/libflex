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

#pragma mark - Public Functions -

int decode_address_tests(void)
{
	const struct CMUnitTest decode_address_test_list[] = {
		cmocka_unit_test(decode_long_address_raw),
		cmocka_unit_test(decode_long_address_full_payload),
	};

	return cmocka_run_group_tests(decode_address_test_list, NULL, NULL);
}
