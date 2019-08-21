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

static void fsk2_1600_test_payload_numeric_long_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric, FLEX_WORKING_PAYLOAD_SIZE);
}

static void fsk2_1600_test_payload_numeric_short_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric2, FLEX_WORKING_PAYLOAD_SIZE);
}

static void fsk2_1600_test_payload_phonenum_long_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_long_addr, FLEX_WORKING_PAYLOAD_SIZE);
}

static void fsk2_1600_test_payload_phonenum_short_addr(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_1600_numeric_phonenum_short_addr, FLEX_WORKING_PAYLOAD_SIZE);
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
