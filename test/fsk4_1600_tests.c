/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
#include "data/fsk4_demod.h"
#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[716] = {0};

extern flex_state_t rx_4fsk_sync_handler(flex_payload_t* flex_payload, uint8_t* payload, size_t len,
										 flex_state_t curr_state);
/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, 716);

	payload.mode = FLEX_MODE_4FSK_3200BPS;

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

static void fsk4_1600_focused_preamble_demod_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_4FSK_SYNC_3200BPS;

	memcpy(working_raw_payload, raw_soft_bits_fsk4_preamble, 48);

	current_state = interpret_message(current_state, &payload, working_raw_payload, 48);
}

static void fsk4_1600_full_preamble_demod_test(void** state)
{
	flex_state_t current_state = FLEX_STATE_4FSK_SYNC_3200BPS;

	memcpy(working_raw_payload, raw_soft_bits_fsk4_preamble_with_discard_bytes, 96);

	current_state = interpret_message(current_state, &payload, working_raw_payload, 96);
}

#pragma mark - Public Functions -

int fsk4_1600_tests(void)
{
	const struct CMUnitTest fsk4_1600_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_1600_focused_preamble_demod_test, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_1600_full_preamble_demod_test, testSetup,
										testTeardown),
	};

	return cmocka_run_group_tests(fsk4_1600_test_list, NULL, NULL);
}
