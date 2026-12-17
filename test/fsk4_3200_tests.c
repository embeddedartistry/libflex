/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
#include "data/fsk4_3200_captured.h"
#include "data/fsk4_3200_synthetic.h"
#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

// Skip the sync B byte and C-bar to get the frame that fsk4_3200_synthetic was modulated from
#define SOURCE_FRAME (&fsk2_3200_alpha[3])
#define FRAME_BYTES 704
#define SYNTHETIC_AMPLITUDE 200
#define SYNTHETIC_DC_OFFSET 20

static flex_payload_t payload = {0};
static uint8_t working_raw_payload[FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE + 2] = {0};
static uint8_t demod_payload[2 + FRAME_BYTES] = {0};

static struct
{
	unsigned count;
	uint32_t addr;
	flex_supported_format_e format;
	uint8_t length;
	char text[MAX_FLEX_MSG_BUF_LEN];
} msg;

static uint8_t enqueue_msg(uint8_t radio_id, uint32_t address, pager_time_t timestamp,
						   flex_supported_format_e format, uint8_t length, uint8_t* message)
{
	msg.count++;
	msg.addr = address;
	msg.format = format;
	msg.length = length;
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

	// rx_fsk_handler() expects the demodulated frame to start with C-bar
	demod_payload[0] = 0x12;
	demod_payload[1] = 0x7b;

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

static flex_state_t decode_demod_payload(void)
{
	memset(&payload, 0, sizeof(flex_payload_t));
	payload.mode = FLEX_MODE_4FSK_3200BPS;

	return interpret_message(FLEX_STATE_4FSK_RX, &payload, demod_payload, sizeof(demod_payload));
}

// Demodulates fsk4_3200_synthetic_aligned with the known channel parameters
static size_t demod_synthetic_aligned(void)
{
	// The DFE decides each symbol one sample late, so the trailing zero sample is included
	memcpy(working_raw_payload, fsk4_3200_synthetic_aligned, FSK4_3200_SYNTHETIC_ALIGNED_SIZE);

	payload.dfe.csi[1] = SYNTHETIC_AMPLITUDE;
	payload.dfe.csi[3] = SYNTHETIC_DC_OFFSET;
	dfe_compute_coeff(&payload.dfe);

	int16_t first;
	condition_data_4fsk(working_raw_payload, 2, (uint8_t*)&first);
	payload.dfe.sample = first - payload.dfe.csi[3];
	payload.dfe.count = 0;

	return handle_4fsk_rx(&payload, &demod_payload[2], FRAME_BYTES, &working_raw_payload[2],
						  FSK4_3200_SYNTHETIC_ALIGNED_SIZE);
}

// Builds a noise-free stream (preamble, C-bar, SOURCE_FRAME) through a channel where each sample
// also picks up a fraction of the previous and next symbols
static size_t build_isi_stream(int32_t amplitude, int32_t prev_tap_percent,
							   int32_t next_tap_percent)
{
	static const int8_t cbar_levels[8] = {-3, -1, -3, 3, -1, 1, 3, 1};
	static const int8_t dibit_to_level[4] = {-3, -1, 3, 1};
	static int8_t levels[FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + FSK4_3200_DATA_SYMBOLS];
	const size_t count = sizeof(levels);

	for(size_t i = 0; i < FSK4_3200_SYNTHETIC_C_BAR_START; i++)
	{
		levels[i] = (i & 1) ? -3 : 3;
	}
	memcpy(&levels[FSK4_3200_SYNTHETIC_C_BAR_START], cbar_levels, sizeof(cbar_levels));
	for(size_t i = 0; i < FSK4_3200_DATA_SYMBOLS; i++)
	{
		uint8_t dibit = (SOURCE_FRAME[i / 4] >> (6 - 2 * (i % 4))) & 0x3;
		levels[FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + i] = dibit_to_level[dibit];
	}

	for(size_t i = 0; i < count; i++)
	{
		int32_t prev = (i > 0) ? levels[i - 1] : 0;
		int32_t next = (i < count - 1) ? levels[i + 1] : 0;
		int32_t value = amplitude *
							(prev_tap_percent * prev + 100 * levels[i] + next_tap_percent * next) /
							100 +
						SYNTHETIC_DC_OFFSET;
		uint16_t raw = (uint16_t)(value * 4);
		working_raw_payload[2 * i] = (uint8_t)(raw >> 8);
		working_raw_payload[2 * i + 1] = (uint8_t)raw;
	}

	return (count + 1) * 2;
}

static void fsk4_3200_condition_data_test(void** state)
{
	uint8_t raw[6] = {0x03, 0x20, 0xfc, 0xe0, 0x00, 0x04};
	int16_t conditioned[3];

	condition_data_4fsk(raw, sizeof(raw), (uint8_t*)conditioned);

	assert_int_equal(conditioned[0], 200);
	assert_int_equal(conditioned[1], -200);
	assert_int_equal(conditioned[2], 1);
}

static void fsk4_3200_dfe_coeff_test(void** state)
{
	payload.dfe.csi[1] = SYNTHETIC_AMPLITUDE;

	dfe_compute_coeff(&payload.dfe);

	// With no ISI, there is a single forward tap and no feedback
	assert_int_equal(payload.dfe.dfe_f[0], (1 << 19) / SYNTHETIC_AMPLITUDE);
	assert_int_equal(payload.dfe.dfe_f[1], 0);
	for(int i = 0; i < 4; i++)
	{
		assert_int_equal(payload.dfe.dfe_b[i], 0);
	}
}

static void fsk4_3200_synthetic_demod_test(void** state)
{
	assert_int_equal(demod_synthetic_aligned(), FRAME_BYTES);
	assert_memory_equal(&demod_payload[2], SOURCE_FRAME, FRAME_BYTES);
}

static void fsk4_3200_synthetic_decode_test(void** state)
{
	assert_int_equal(demod_synthetic_aligned(), FRAME_BYTES);

	flex_state_t current_state = decode_demod_payload();

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.carry_on, 0);
	assert_int_equal(payload.frame.biw.eob_info, 0);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 123455555);
	assert_int_equal(msg.format, FLEX_FORMAT_ALPHANUMERIC);
	assert_int_equal(msg.length, 37);
	assert_string_equal(msg.text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
}

static void fsk4_3200_synthetic_sync_test(void** state)
{
	// flex_4fsk_sync() searches the first 8 samples for the start of C-bar
	for(size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 7;
		start <= FSK4_3200_SYNTHETIC_C_BAR_START; start++)
	{
		memset(&payload, 0, sizeof(flex_payload_t));
		memset(working_raw_payload, 0, sizeof(working_raw_payload));
		memset(&demod_payload[2], 0, FRAME_BYTES);
		memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync,
			   FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE);

		size_t len =
			flex_4fsk_sync(&payload, &working_raw_payload[start * 2],
						   sizeof(working_raw_payload) - start * 2, &demod_payload[2], FRAME_BYTES);

		// Check CSI: main tap near the amplitude, small ISI taps, DC near the offset
		assert_in_range(payload.dfe.csi[1], SYNTHETIC_AMPLITUDE - 10, SYNTHETIC_AMPLITUDE + 10);
		assert_in_range(payload.dfe.csi[0] + 20, 0, 40);
		assert_in_range(payload.dfe.csi[2] + 20, 0, 40);
		assert_in_range(payload.dfe.csi[3], SYNTHETIC_DC_OFFSET - 10, SYNTHETIC_DC_OFFSET + 10);

		assert_int_equal(len, FRAME_BYTES);
		assert_memory_equal(&demod_payload[2], SOURCE_FRAME, FRAME_BYTES);
	}
}

static void fsk4_3200_captured_numeric_test(void** state)
{
	for(size_t i = 0; i < FSK4_3200_CAPTURED_SAMPLES; i++)
	{
		working_raw_payload[2 * i] = (uint8_t)(fsk4_3200_captured_softbits[i] >> 8);
		working_raw_payload[2 * i + 1] = (uint8_t)(fsk4_3200_captured_softbits[i] & 0xFF);
	}

	// Fill the rest of the frame with idle bits, since the capture ends in block 1
	memset(&demod_payload[2], 0xAA, FRAME_BYTES);

	const size_t start = FSK4_3200_CAPTURED_C_BAR_START - 4;
	size_t len = flex_4fsk_sync(&payload, &working_raw_payload[start * 2],
								(FSK4_3200_CAPTURED_SAMPLES + 1 - start) * 2, &demod_payload[2],
								FRAME_BYTES);

	// Check CSI: strong main tap, small ISI taps, positive DC offset
	assert_in_range(payload.dfe.csi[1], 170, 210);
	assert_in_range(payload.dfe.csi[0] + 20, 0, 40);
	assert_in_range(payload.dfe.csi[2] + 20, 0, 40);
	assert_in_range(payload.dfe.csi[3], 40, 80);

	// 373 data symbols follow C-bar
	assert_int_equal(len, 93);

	flex_state_t current_state = decode_demod_payload();

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);

	// Every word in block 0 is valid
	assert_int_equal(payload.frame.blocks[0].checksum, 0xFF);

	// Check BIW
	assert_int_equal(payload.frame.biw.priority, 2);
	assert_int_equal(payload.frame.biw.address_start, 1);
	assert_int_equal(payload.frame.biw.vector_start, 3);

	// Check message
	assert_int_equal(msg.count, 1);
	assert_int_equal(msg.addr, 123456789);
	assert_int_equal(msg.format, FLEX_FORMAT_NUMERIC);
	assert_int_equal(msg.length, 16);
	assert_memory_equal(msg.text, "800 555 1212   ", 16);
}

static void fsk4_3200_csi_valid_test(void** state)
{
	const int16_t clean[4] = {0, 200, 0, 20};
	const int16_t isi[4] = {-30, 64, -12, 15};
	const int16_t large_dc[4] = {4, 64, 33, 104};
	const int16_t small_main_tap[4] = {0, 16, 0, 0};
	const int16_t negative_main_tap[4] = {0, -200, 0, 0};
	const int16_t large_pre_cursor[4] = {-111, 55, 143, -20};
	const int16_t large_post_cursor[4] = {10, 100, -100, 0};

	assert_true(csi_is_valid(clean));
	assert_true(csi_is_valid(isi));
	assert_true(csi_is_valid(large_dc));
	assert_false(csi_is_valid(small_main_tap));
	assert_false(csi_is_valid(negative_main_tap));
	assert_false(csi_is_valid(large_pre_cursor));
	assert_false(csi_is_valid(large_post_cursor));
}

static void fsk4_3200_no_cbar_test(void** state)
{
	// The aligned samples start with block 0, so there is no C-bar to find
	memcpy(working_raw_payload, fsk4_3200_synthetic_aligned, FSK4_3200_SYNTHETIC_ALIGNED_SIZE);

	size_t len = flex_4fsk_sync(&payload, working_raw_payload, FSK4_3200_SYNTHETIC_ALIGNED_SIZE,
								&demod_payload[2], FRAME_BYTES);

	assert_int_equal(len, 0);
}

static void fsk4_3200_corrupted_cbar_test(void** state)
{
	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync, FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE);

	// Move one C-bar symbol from -A to +A
	uint8_t* sample = &working_raw_payload[(FSK4_3200_SYNTHETIC_C_BAR_START + 4) * 2];
	int16_t value = (int16_t)((sample[0] << 8) | sample[1]) >> 2;
	value = (int16_t)(2 * SYNTHETIC_DC_OFFSET - value);
	sample[0] = (uint8_t)((uint16_t)(value * 4) >> 8);
	sample[1] = (uint8_t)(value * 4);

	const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;
	flex_4fsk_sync(&payload, &working_raw_payload[start * 2],
				   sizeof(working_raw_payload) - start * 2, &demod_payload[2], FRAME_BYTES);

	flex_state_t current_state = decode_demod_payload();

	// The CSI estimate assumes an error-free C-bar, so the frame is lost, but no page is
	// falsely received
	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);
	assert_int_equal(msg.count, 0);
}

static void fsk4_3200_random_frame_test(void** state)
{
	static const int16_t levels[4] = {-3 * SYNTHETIC_AMPLITUDE, -SYNTHETIC_AMPLITUDE,
									  SYNTHETIC_AMPLITUDE, 3 * SYNTHETIC_AMPLITUDE};
	uint32_t lcg = 42;

	// Keep the preamble and C-bar, then replace the frame with random symbols
	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync,
		   FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS * 2);
	for(size_t i = FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS;
		i < FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + FSK4_3200_DATA_SYMBOLS; i++)
	{
		lcg = lcg * 1103515245 + 12345;
		uint16_t value = (uint16_t)((levels[(lcg >> 16) & 3] + SYNTHETIC_DC_OFFSET) * 4);
		working_raw_payload[2 * i] = (uint8_t)(value >> 8);
		working_raw_payload[2 * i + 1] = (uint8_t)value;
	}

	const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;
	size_t len =
		flex_4fsk_sync(&payload, &working_raw_payload[start * 2],
					   sizeof(working_raw_payload) - start * 2, &demod_payload[2], FRAME_BYTES);

	assert_int_equal(len, FRAME_BYTES);

	flex_state_t current_state = decode_demod_payload();

	assert_int_equal(current_state, FLEX_STATE_PREPARE_FOR_RX);
	assert_int_equal(msg.count, 0);
}

static void fsk4_3200_degenerate_input_test(void** state)
{
	const size_t len = (FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + 64) * 2;

	// No signal
	size_t demod_len =
		flex_4fsk_sync(&payload, working_raw_payload, len, &demod_payload[2], FRAME_BYTES);
	assert_int_equal(demod_len, 0);

	// Constant DC offset
	for(size_t i = 0; i < len; i += 2)
	{
		working_raw_payload[i] = (uint8_t)((SYNTHETIC_DC_OFFSET << 2) >> 8);
		working_raw_payload[i + 1] = (uint8_t)(SYNTHETIC_DC_OFFSET << 2);
	}
	memset(&payload, 0, sizeof(flex_payload_t));
	demod_len = flex_4fsk_sync(&payload, working_raw_payload, len, &demod_payload[2], FRAME_BYTES);
	assert_int_equal(demod_len, 0);

	// Inverted polarity
	memcpy(working_raw_payload, fsk4_3200_synthetic_with_sync, len);
	for(size_t i = 0; i < len; i += 2)
	{
		int16_t value = (int16_t)((working_raw_payload[i] << 8) | working_raw_payload[i + 1]) >> 2;
		value = (int16_t)(2 * SYNTHETIC_DC_OFFSET - value);
		working_raw_payload[i] = (uint8_t)((uint16_t)(value * 4) >> 8);
		working_raw_payload[i + 1] = (uint8_t)(value * 4);
	}
	const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;
	memset(&payload, 0, sizeof(flex_payload_t));
	demod_len = flex_4fsk_sync(&payload, &working_raw_payload[start * 2], len - start * 2,
							   &demod_payload[2], FRAME_BYTES);
	assert_int_equal(demod_len, 0);
}

static void fsk4_3200_isi_test(void** state)
{
	static const int32_t channels[][3] = {
		// amplitude, previous symbol tap (%), next symbol tap (%)
		{180, 0, 0}, {180, 20, 0}, {180, 0, 30}, {180, 40, 40}, {900, 20, 0}, {900, 40, 40},
	};

	for(size_t i = 0; i < sizeof(channels) / sizeof(channels[0]); i++)
	{
		memset(&payload, 0, sizeof(flex_payload_t));
		memset(working_raw_payload, 0, sizeof(working_raw_payload));
		memset(&demod_payload[2], 0, FRAME_BYTES);

		size_t len = build_isi_stream(channels[i][0], channels[i][1], channels[i][2]);
		const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;
		size_t demod_len = flex_4fsk_sync(&payload, &working_raw_payload[start * 2],
										  len - start * 2, &demod_payload[2], FRAME_BYTES);

		print_message("amplitude %d, taps %d%%/%d%%: csi %d %d %d %d\n", channels[i][0],
					  channels[i][1], channels[i][2], payload.dfe.csi[0], payload.dfe.csi[1],
					  payload.dfe.csi[2], payload.dfe.csi[3]);
		assert_int_equal(demod_len, FRAME_BYTES);
		assert_memory_equal(&demod_payload[2], SOURCE_FRAME, FRAME_BYTES);
	}
}

static void fsk4_3200_spike_test(void** state)
{
	const int32_t amplitude = 180;
	size_t len = build_isi_stream(amplitude, 0, 0);
	bool positive_done = false;
	bool negative_done = false;

	// Put a large spike on one +3A and one -3A data symbol, keeping its sign. Stay clear of the
	// samples that the C-bar peak search reads.
	for(size_t i = FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS + 16; !(positive_done && negative_done); i++)
	{
		int16_t value =
			(int16_t)((working_raw_payload[2 * i] << 8) | working_raw_payload[2 * i + 1]) >> 2;
		int16_t spike = 0;

		if(!positive_done && value > 2 * amplitude)
		{
			spike = 20 * amplitude;
			positive_done = true;
		}
		else if(!negative_done && value < -2 * amplitude)
		{
			spike = -21 * amplitude;
			negative_done = true;
		}

		if(spike)
		{
			uint16_t raw = (uint16_t)((spike + SYNTHETIC_DC_OFFSET) * 4);
			working_raw_payload[2 * i] = (uint8_t)(raw >> 8);
			working_raw_payload[2 * i + 1] = (uint8_t)raw;
		}
	}

	const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;
	size_t demod_len = flex_4fsk_sync(&payload, &working_raw_payload[start * 2], len - start * 2,
									  &demod_payload[2], FRAME_BYTES);

	assert_int_equal(demod_len, FRAME_BYTES);
	assert_memory_equal(&demod_payload[2], SOURCE_FRAME, FRAME_BYTES);
}

static void fsk4_3200_amplitude_range_test(void** state)
{
	// The smallest amplitude with a representable forward coefficient, and the largest that fits
	// the soft-bit sample format
	static const int32_t amplitudes[] = {20, 2700};
	const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;

	for(size_t i = 0; i < sizeof(amplitudes) / sizeof(amplitudes[0]); i++)
	{
		memset(&payload, 0, sizeof(flex_payload_t));
		memset(working_raw_payload, 0, sizeof(working_raw_payload));
		memset(&demod_payload[2], 0, FRAME_BYTES);

		size_t len = build_isi_stream(amplitudes[i], 0, 0);
		size_t demod_len = flex_4fsk_sync(&payload, &working_raw_payload[start * 2],
										  len - start * 2, &demod_payload[2], FRAME_BYTES);

		assert_int_equal(demod_len, FRAME_BYTES);
		assert_memory_equal(&demod_payload[2], SOURCE_FRAME, FRAME_BYTES);
	}

	// Below the range, sync is rejected rather than producing garbage
	memset(&payload, 0, sizeof(flex_payload_t));
	size_t len = build_isi_stream(12, 0, 0);
	size_t demod_len = flex_4fsk_sync(&payload, &working_raw_payload[start * 2], len - start * 2,
									  &demod_payload[2], FRAME_BYTES);
	assert_int_equal(demod_len, 0);
}

static void fsk4_3200_unaligned_test(void** state)
{
	// Soft-bit samples are read from a byte buffer that need not be aligned for int16_t
	static uint8_t unaligned[1 + FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE + 2];
	memset(unaligned, 0, sizeof(unaligned));
	memcpy(&unaligned[1], fsk4_3200_synthetic_with_sync, FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE);

	const size_t start = FSK4_3200_SYNTHETIC_C_BAR_START - 4;
	size_t demod_len =
		flex_4fsk_sync(&payload, &unaligned[1 + start * 2], sizeof(unaligned) - 1 - start * 2,
					   &demod_payload[2], FRAME_BYTES);

	assert_int_equal(demod_len, FRAME_BYTES);
	assert_memory_equal(&demod_payload[2], SOURCE_FRAME, FRAME_BYTES);
}

#pragma mark - Public Functions -

int fsk4_3200_tests(void)
{
	const struct CMUnitTest fsk4_3200_test_list[] = {
		cmocka_unit_test_setup_teardown(fsk4_3200_condition_data_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_dfe_coeff_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_synthetic_demod_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_synthetic_decode_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_synthetic_sync_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_captured_numeric_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_csi_valid_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_no_cbar_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_corrupted_cbar_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_random_frame_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_degenerate_input_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_isi_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_spike_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_amplitude_range_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(fsk4_3200_unaligned_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(fsk4_3200_test_list, NULL, NULL);
}
