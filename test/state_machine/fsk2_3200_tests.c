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

static void fsk2_3200_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_3200_alpha, FLEX_WORKING_PAYLOAD_SIZE);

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

static void fsk2_3200_phaseb_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_2FSK_RX;

	memcpy(working_raw_payload, fsk2_3200_short_addr_phase_b, FLEX_WORKING_PAYLOAD_SIZE);

	current_state =
		interpret_message(current_state, &payload, working_raw_payload, FLEX_WORKING_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW against known good values
	assert_int_equal(payload.frame.biw.priority, 1);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 2);
}

#pragma mark - Public Functions -

int state_machine_fsk2_3200_tests(void)
{
	const struct CMUnitTest fsk2_3200_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk2_3200_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_3200_phaseb_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(fsk2_3200_test_list, NULL, NULL);
}
