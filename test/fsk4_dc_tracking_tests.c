/*
 * Copyright © 2026 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
#include "data/fsk4_3200_synthetic.h"
#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <stdlib.h>
#include <string.h>

// Tests for decision-directed DC offset tracking in dfe_compute(). The DC drift is added to
// the synthetic stream here instead of generating more vectors. With FLEX_4FSK_DC_TRACKING
// set to 0, the same streams are checked to fail, showing that a frozen csi[3] does not
// tolerate them.

// Skip the sync B byte and C-bar to get the frame that fsk4_3200_synthetic was modulated from
#define SOURCE_FRAME (&fsk2_3200_alpha[3])
#define FRAME_BYTES 704
#define SYNTHETIC_AMPLITUDE 200
#define SYNTHETIC_DC_OFFSET 20
#define SYNC_START (FSK4_3200_SYNTHETIC_C_BAR_START - 4)

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE + 2] = {0};
static uint8_t demod_payload[FRAME_BYTES] = {0};
static uint32_t lcg;

static struct
{
	unsigned count;
	uint32_t addr;
	char text[MAX_FLEX_MSG_BUF_LEN];
} msg;

static uint8_t enqueue_msg(uint8_t radio_id, uint32_t address, pager_time_t timestamp,
						   flex_supported_format_e format, uint8_t length, uint8_t* message)
{
	msg.count++;
	msg.addr = address;
	memcpy(msg.text, message, length < sizeof(msg.text) ? length : sizeof(msg.text));

	return 1;
}

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&payload, 0, sizeof(flex_payload_t));
	memset(&msg, 0, sizeof(msg));
	memset(working_raw_payload, 0, sizeof(working_raw_payload));
	memset(demod_payload, 0, sizeof(demod_payload));
	lcg = 42;

	flex_decoder_register_enqueue_func(enqueue_msg);

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	flex_decoder_register_enqueue_func(NULL);

	return 0;
}

static unsigned lcg_next(void)
{
	lcg = lcg * 1103515245 + 12345;
	return (lcg >> 16) & 0x7FFF;
}

static int16_t read_sample(size_t i)
{
	return (int16_t)((working_raw_payload[2 * i] << 8) | working_raw_payload[2 * i + 1]) >> 2;
}

static void write_sample(size_t i, int32_t value)
{
	if(value > 8191)
	{
		value = 8191;
	}
	else if(value < -8192)
	{
		value = -8192;
	}

	uint16_t raw = (uint16_t)(value * 4);
	working_raw_payload[2 * i] = (uint8_t)(raw >> 8);
	working_raw_payload[2 * i + 1] = (uint8_t)raw;
}

// Adds a DC ramp from 0 to total (spread over the data symbols) plus a step of step from data
// symbol step_at onward
static void add_dc_drift(int32_t total, int32_t step, size_t step_at)
{
	for(size_t k = 0; k < FSK4_3200_DATA_SYMBOLS; k++)
	{
		size_t i = FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + k;
		int32_t dc = (int32_t)((total * (int32_t)k) / FSK4_3200_DATA_SYMBOLS);
		if(k >= step_at)
		{
			dc += step;
		}
		write_sample(i, read_sample(i) + dc);
	}
}

static size_t sync_synthetic(void)
{
	return flex_4fsk_sync(&payload, &working_raw_payload[SYNC_START * 2],
						  sizeof(working_raw_payload) - SYNC_START * 2, demod_payload, FRAME_BYTES);
}

#if FLEX_4FSK_DC_TRACKING
static flex_state_t decode_demod_payload(void)
{
	memset(&payload, 0, sizeof(flex_payload_t));
	payload.mode = FLEX_MODE_4FSK_3200BPS;

	return interpret_message(FLEX_STATE_4FSK_RX, &payload, demod_payload, sizeof(demod_payload));
}
#endif

// Checks that the synthetic frame (with the added drift) is recovered with tracking, and is
// damaged without it
static void check_synthetic_frame(void)
{
	assert_int_equal(sync_synthetic(), FRAME_BYTES);

#if FLEX_4FSK_DC_TRACKING
	assert_memory_equal(demod_payload, SOURCE_FRAME, FRAME_BYTES);

	flex_state_t current_state = decode_demod_payload();

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 123455555);
	assert_string_equal(msg.text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
#else
	assert_memory_not_equal(demod_payload, SOURCE_FRAME, FRAME_BYTES);
#endif
}

static void fsk4_dc_tracking_convergence_test(void** state)
{
	static const int16_t levels[4] = {-3 * SYNTHETIC_AMPLITUDE, -SYNTHETIC_AMPLITUDE,
									  SYNTHETIC_AMPLITUDE, 3 * SYNTHETIC_AMPLITUDE};
	const int16_t residual_dc = 3 * SYNTHETIC_AMPLITUDE / 5;

	payload.dfe.csi[1] = SYNTHETIC_AMPLITUDE;
	dfe_compute_coeff(&payload.dfe);
	assert_int_equal(payload.dfe.offset, 0);

	// csi[3] missed a DC offset of 0.6A; feed noiseless random symbols
	payload.dfe.sample = levels[0] + residual_dc;
	for(int i = 0; i < 1024; i++)
	{
		dfe_compute(&payload.dfe, levels[lcg_next() & 3] + residual_dc);
	}

#if FLEX_4FSK_DC_TRACKING
	// The offset converges to the residual DC in equalizer units (inner level = 2^19)
	const int32_t expected = -((int32_t)residual_dc << 19) / SYNTHETIC_AMPLITUDE;
	assert_in_range(payload.dfe.offset - expected + 1024, 0, 2048);
#else
	assert_int_equal(payload.dfe.offset, 0);
#endif
}

static void fsk4_dc_tracking_ramp_test(void** state)
{
	// Rising DC ramp of 2A over the frame
	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync, FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE);
	add_dc_drift(2 * SYNTHETIC_AMPLITUDE, 0, FSK4_3200_DATA_SYMBOLS);
	check_synthetic_frame();

	// Falling DC ramp of 2A over the frame
	testSetup(NULL);
	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync, FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE);
	add_dc_drift(-2 * SYNTHETIC_AMPLITUDE, 0, FSK4_3200_DATA_SYMBOLS);
	check_synthetic_frame();
}

static unsigned count_bit_errors(const uint8_t* a, const uint8_t* b, size_t len)
{
	unsigned errors = 0;

	for(size_t i = 0; i < len; i++)
	{
		errors += count_set_bits(a[i] ^ b[i]);
	}

	return errors;
}

static void fsk4_dc_tracking_step_test(void** state)
{
	// The DC offset steps by 0.75A at the start of block 5. The step is inside the decision
	// margin, so tracking recovers; a step of A or more is a cycle slip that decision-directed
	// tracking cannot follow.
	const size_t step_byte = (5 * 256) / 4;
	// Allow the loop 128 symbols (two time constants) to settle
	const size_t settled_byte = step_byte + 128 / 4;

	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync, FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE);
	add_dc_drift(0, 3 * SYNTHETIC_AMPLITUDE / 4, 5 * 256);

	assert_int_equal(sync_synthetic(), FRAME_BYTES);

	// The frame is intact before the step
	assert_memory_equal(demod_payload, SOURCE_FRAME, step_byte);

	unsigned settling_errors = count_bit_errors(&demod_payload[step_byte], &SOURCE_FRAME[step_byte],
												settled_byte - step_byte);
	unsigned settled_errors = count_bit_errors(
		&demod_payload[settled_byte], &SOURCE_FRAME[settled_byte], FRAME_BYTES - settled_byte);

#if FLEX_4FSK_DC_TRACKING
	// At 0.25A of margin and 0.15A of noise, a few errors while settling are expected
	assert_in_range(settling_errors, 0, 4);
	assert_int_equal(settled_errors, 0);
#else
	// A frozen csi[3] keeps making errors for the rest of the frame
	assert_true(settling_errors + settled_errors > 10);
#endif
}

static void fsk4_dc_tracking_biased_data_test(void** state)
{
	static const int16_t levels[4] = {-3 * SYNTHETIC_AMPLITUDE, -SYNTHETIC_AMPLITUDE,
									  SYNTHETIC_AMPLITUDE, 3 * SYNTHETIC_AMPLITUDE};
	static const uint8_t level_to_dibit[4] = {0, 1, 3, 2};
	static uint8_t expected[FRAME_BYTES];

	// Keep the preamble and C-bar, then send random symbols, 3/4 of them +3A, with a falling
	// DC ramp of 1.5A and +/-A/8 of noise. A tracker that follows the data mean instead of the
	// decisions would be pulled toward the +3A level.
	memset(expected, 0, sizeof(expected));
	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync,
		   FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS * 2);
	for(size_t k = 0; k < FSK4_3200_DATA_SYMBOLS; k++)
	{
		unsigned r = lcg_next();
		unsigned level = ((r & 3) != 0) ? 3 : (r >> 2) % 3;
		int32_t noise =
			(int32_t)(lcg_next() % (SYNTHETIC_AMPLITUDE / 4 + 1)) - SYNTHETIC_AMPLITUDE / 8;
		int32_t dc = SYNTHETIC_DC_OFFSET -
					 (int32_t)((3 * SYNTHETIC_AMPLITUDE / 2) * (int32_t)k / FSK4_3200_DATA_SYMBOLS);

		write_sample(FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + k, levels[level] + dc + noise);
		expected[k / 4] |= (uint8_t)(level_to_dibit[level] << (6 - 2 * (k & 3)));
	}

	assert_int_equal(sync_synthetic(), FRAME_BYTES);

#if FLEX_4FSK_DC_TRACKING
	assert_memory_equal(demod_payload, expected, FRAME_BYTES);
#else
	assert_memory_not_equal(demod_payload, expected, FRAME_BYTES);
#endif
}

#pragma mark - Public Functions -

int fsk4_dc_tracking_tests(void)
{
	const struct CMUnitTest fsk4_dc_tracking_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_dc_tracking_convergence_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_dc_tracking_ramp_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_dc_tracking_step_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_dc_tracking_biased_data_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(fsk4_dc_tracking_test_list, NULL, NULL);
}
