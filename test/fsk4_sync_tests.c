/*
 * Copyright © 2026 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk4_demod.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

// Bytes received ahead of the preamble in the *_with_discard_bytes captures
#define FSK4_3200_DISCARD_BYTES 48
#define FSK4_6400_DISCARD_BYTES 116
#define PREAMBLE_SIZE 48

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[PREAMBLE_SIZE + 2] = {0};
static uint8_t demod_payload[8] = {0};
static int16_t conditioned[PREAMBLE_SIZE / 2] = {0};

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(working_raw_payload, 0, sizeof(working_raw_payload));
	memset(demod_payload, 0, sizeof(demod_payload));
	memset(conditioned, 0, sizeof(conditioned));

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

// Runs the same sync steps as flex_4fsk_sync() and returns the C-bar tail decided by the DFE
static uint8_t sync_preamble(const uint8_t* preamble, unsigned* peak)
{
	memcpy(working_raw_payload, preamble, PREAMBLE_SIZE);
	condition_data_4fsk(working_raw_payload, PREAMBLE_SIZE, (uint8_t*)conditioned);

	*peak = sync_4fsk_find_peak((const uint8_t*)conditioned, PREAMBLE_SIZE);

	csi_compute(payload.dfe.csi, &conditioned[*peak + 1]);
	dfe_compute_coeff(&payload.dfe);

	payload.dfe.sample = conditioned[*peak + 7];
	payload.dfe.shift_reg = (uint8_t)~((FLEX_SYNC_C) >> 2);
	dfe_compute(&payload.dfe, conditioned[*peak + 8] - payload.dfe.csi[3]);

	return payload.dfe.shift_reg;
}

static void fsk4_3200_preamble_sync_test(void** state)
{
	unsigned peak;
	uint8_t cbar_tail = sync_preamble(
		&raw_soft_bits_fsk4_preamble_with_discard_bytes[FSK4_3200_DISCARD_BYTES], &peak);

	// Check against values recorded for this capture
	assert_int_equal(peak, 6);
	assert_int_equal(payload.dfe.csi[0], -30);
	assert_int_equal(payload.dfe.csi[1], 64);
	assert_int_equal(payload.dfe.csi[2], -12);
	assert_int_equal(payload.dfe.csi[3], 15);
	assert_int_equal(cbar_tail, 0x7a);
}

static void fsk4_6400_preamble_sync_test(void** state)
{
	unsigned peak;
	uint8_t cbar_tail = sync_preamble(
		&raw_soft_bits_fsk4_6400_preamble_with_discard_bytes[FSK4_6400_DISCARD_BYTES], &peak);

	// Check against values recorded for this capture
	assert_int_equal(peak, 5);
	assert_int_equal(payload.dfe.csi[0], 4);
	assert_int_equal(payload.dfe.csi[1], 64);
	assert_int_equal(payload.dfe.csi[2], 33);
	assert_int_equal(payload.dfe.csi[3], 104);
	assert_int_equal(cbar_tail, 0x7b);
}

static void fsk4_3200_flex_4fsk_sync_csi_test(void** state)
{
	memcpy(working_raw_payload,
		   &raw_soft_bits_fsk4_preamble_with_discard_bytes[FSK4_3200_DISCARD_BYTES], PREAMBLE_SIZE);

	flex_4fsk_sync(&payload, working_raw_payload, PREAMBLE_SIZE, demod_payload,
				   sizeof(demod_payload));

	assert_int_equal(payload.dfe.csi[0], -30);
	assert_int_equal(payload.dfe.csi[1], 64);
	assert_int_equal(payload.dfe.csi[2], -12);
	assert_int_equal(payload.dfe.csi[3], 15);
}

static void fsk4_6400_flex_4fsk_sync_csi_test(void** state)
{
	memcpy(working_raw_payload,
		   &raw_soft_bits_fsk4_6400_preamble_with_discard_bytes[FSK4_6400_DISCARD_BYTES],
		   PREAMBLE_SIZE);

	flex_4fsk_sync(&payload, working_raw_payload, PREAMBLE_SIZE, demod_payload,
				   sizeof(demod_payload));

	assert_int_equal(payload.dfe.csi[0], 4);
	assert_int_equal(payload.dfe.csi[1], 64);
	assert_int_equal(payload.dfe.csi[2], 33);
	assert_int_equal(payload.dfe.csi[3], 104);
}

#pragma mark - Public Functions -

int fsk4_sync_tests(void)
{
	const struct CMUnitTest fsk4_sync_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_3200_preamble_sync_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_6400_preamble_sync_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_flex_4fsk_sync_csi_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_6400_flex_4fsk_sync_csi_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(fsk4_sync_test_list, NULL, NULL);
}
