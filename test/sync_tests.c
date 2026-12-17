/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk_sync.h"
#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[FLEX_SYNC_PAYLOAD_SIZE] = {0};

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, FLEX_SYNC_PAYLOAD_SIZE);

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

// TODO: refactor this into a state machine test file

static void fsk2_1600_sync_test(void** state)
{
	memcpy(working_raw_payload, fsk_sync_2fsk_1600bps, FLEX_SYNC_PAYLOAD_SIZE);

	flex_state_t current_state = check_sync_a1(&payload, *(uint16_t*)working_raw_payload);

	assert_int_equal(current_state, FLEX_STATE_2FSK_PREPARE_RX_AT_1600_BPS);
	assert_int_equal(payload.mode, FLEX_MODE_2FSK_1600BPS);
}

static void fsk2_3200_sync_test(void** state)
{
	memcpy(working_raw_payload, fsk_sync_2fsk_3200bps, FLEX_SYNC_PAYLOAD_SIZE);

	flex_state_t current_state = check_sync_a1(&payload, *(uint16_t*)working_raw_payload);

	assert_int_equal(current_state, FLEX_STATE_2FSK_PREPARE_RX_AT_3200_BPS);
	assert_int_equal(payload.mode, FLEX_MODE_2FSK_3200BPS);
}

static void sync_invalid_length_test(void** state)
{
	memcpy(working_raw_payload, fsk_sync_2fsk_1600bps, FLEX_SYNC_PAYLOAD_SIZE);

	flex_state_t current_state =
		initial_rx_handler(&payload, working_raw_payload, FLEX_SYNC_PAYLOAD_SIZE - 1);

	assert_int_equal(current_state, FLEX_STATE_WAIT_FOR_RX);
}

static void sync_invalid_a2_test(void** state)
{
	memcpy(working_raw_payload, fsk_sync_2fsk_1600bps, FLEX_SYNC_PAYLOAD_SIZE);

	// Five bit errors in A2
	working_raw_payload[2] ^= 0x1F;

	flex_state_t current_state =
		initial_rx_handler(&payload, working_raw_payload, FLEX_SYNC_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_WAIT_FOR_RX);
}

static void sync_invalid_a1_test(void** state)
{
	memcpy(working_raw_payload, fsk_sync_2fsk_1600bps, FLEX_SYNC_PAYLOAD_SIZE);

	// Four bit errors in A1
	working_raw_payload[0] ^= 0x0F;

	flex_state_t current_state =
		initial_rx_handler(&payload, working_raw_payload, FLEX_SYNC_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_WAIT_FOR_RX);
}

static void sync_bit_errors_test(void** state)
{
	memcpy(working_raw_payload, fsk_sync_2fsk_1600bps, FLEX_SYNC_PAYLOAD_SIZE);

	// Three bit errors in A1 and four in A2 are tolerated
	working_raw_payload[0] ^= 0x07;
	working_raw_payload[2] ^= 0x0F;

	flex_state_t current_state =
		initial_rx_handler(&payload, working_raw_payload, FLEX_SYNC_PAYLOAD_SIZE);

	assert_int_equal(current_state, FLEX_STATE_2FSK_PREPARE_RX_AT_1600_BPS);
	assert_int_equal(payload.mode, FLEX_MODE_2FSK_1600BPS);
}

#pragma mark - Public Functions -

int sync_tests(void)
{
	const struct CMUnitTest sync_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk2_1600_sync_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk2_3200_sync_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(sync_invalid_length_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(sync_invalid_a2_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(sync_invalid_a1_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(sync_bit_errors_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(sync_test_list, NULL, NULL);
}
