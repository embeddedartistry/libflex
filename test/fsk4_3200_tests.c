/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk4_demod.h"
#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, 164);

	payload.mode = FLEX_MODE_4FSK_6400BPS;

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

static void fsk4_3200_full_preamble_demod_test(void** state)
{
}

static void fsk4_3200_focused_preamble_demod_test(void** state)
{
}

#pragma mark - Public Functions -

int fsk4_3200_tests(void)
{
	const struct CMUnitTest fsk4_3200_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_3200_full_preamble_demod_test, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_focused_preamble_demod_test, testSetup,
										testTeardown),
	};

	return cmocka_run_group_tests(fsk4_3200_test_list, NULL, NULL);
}
