/*
 * Copyright © 2026 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "data/fsk2_3200.h"
#include "data/fsk4_variants/fsk4_3200_v01_min_amp_no_preamble.h"
#include "data/fsk4_variants/fsk4_3200_v02_max_amp_neg_dc.h"
#include "data/fsk4_variants/fsk4_3200_v03_odd_preamble_trailing.h"
#include "data/fsk4_variants/fsk4_3200_v04_phase_b_clean.h"
#include "data/fsk4_variants/fsk4_3200_v05_phase_b_long_preamble_odd_len.h"
#include "data/fsk4_variants/fsk4_3200_v06_one_symbol_preamble.h"
#include "data/fsk4_variants/fsk4_3200_v07_phase_b_neg_dc.h"
#include "data/fsk4_variants/fsk4_3200_v08_max_amp_clean.h"
#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

#define FRAME_BYTES 704
#define MAX_MSGS 8

// Each variant must decode to the same messages as its 2-FSK 3200 bps source frame

typedef struct
{
	const char* name;
	const uint8_t* data;
	size_t size;
	size_t c_bar_start;
	const uint8_t* source; // 2-FSK 3200 bps source frame
} variant_t;

static const variant_t variants[] = {
	{"v01_min_amp_no_preamble", fsk4_3200_v01_min_amp_no_preamble,
	 FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_SIZE, FSK4_3200_V01_MIN_AMP_NO_PREAMBLE_C_BAR_START,
	 fsk2_3200_alpha},
	{"v02_max_amp_neg_dc", fsk4_3200_v02_max_amp_neg_dc, FSK4_3200_V02_MAX_AMP_NEG_DC_SIZE,
	 FSK4_3200_V02_MAX_AMP_NEG_DC_C_BAR_START, fsk2_3200_alpha},
	{"v03_odd_preamble_trailing", fsk4_3200_v03_odd_preamble_trailing,
	 FSK4_3200_V03_ODD_PREAMBLE_TRAILING_SIZE, FSK4_3200_V03_ODD_PREAMBLE_TRAILING_C_BAR_START,
	 fsk2_3200_alpha},
	{"v04_phase_b_clean", fsk4_3200_v04_phase_b_clean, FSK4_3200_V04_PHASE_B_CLEAN_SIZE,
	 FSK4_3200_V04_PHASE_B_CLEAN_C_BAR_START, fsk2_3200_short_addr_phase_b},
	{"v05_phase_b_long_preamble_odd_len", fsk4_3200_v05_phase_b_long_preamble_odd_len,
	 FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_SIZE,
	 FSK4_3200_V05_PHASE_B_LONG_PREAMBLE_ODD_LEN_C_BAR_START, fsk2_3200_short_addr_phase_b},
	{"v06_one_symbol_preamble", fsk4_3200_v06_one_symbol_preamble,
	 FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_SIZE, FSK4_3200_V06_ONE_SYMBOL_PREAMBLE_C_BAR_START,
	 fsk2_3200_alpha},
	{"v07_phase_b_neg_dc", fsk4_3200_v07_phase_b_neg_dc, FSK4_3200_V07_PHASE_B_NEG_DC_SIZE,
	 FSK4_3200_V07_PHASE_B_NEG_DC_C_BAR_START, fsk2_3200_short_addr_phase_b},
	{"v08_max_amp_clean", fsk4_3200_v08_max_amp_clean, FSK4_3200_V08_MAX_AMP_CLEAN_SIZE,
	 FSK4_3200_V08_MAX_AMP_CLEAN_C_BAR_START, fsk2_3200_alpha},
};

typedef struct
{
	uint32_t addr;
	flex_supported_format_e format;
	uint8_t length;
	uint8_t text[MAX_FLEX_MSG_BUF_LEN];
} msg_t;

static msg_t* capture_target;
static unsigned capture_count;

static uint8_t enqueue_msg(uint8_t radio_id, uint32_t address, pager_time_t timestamp,
						   flex_supported_format_e format, uint8_t length, uint8_t* message)
{
	if(capture_count < MAX_MSGS)
	{
		msg_t* m = &capture_target[capture_count];
		m->addr = address;
		m->format = format;
		m->length = length;
		memcpy(m->text, message, length < sizeof(m->text) ? length : sizeof(m->text));
	}
	capture_count++;
	return 1;
}

static unsigned decode_source(const uint8_t* source, msg_t* out)
{
	static uint8_t buf[FLEX_WORKING_PAYLOAD_SIZE];
	flex_payload_t payload;
	memset(&payload, 0, sizeof(payload));
	memset(out, 0, sizeof(msg_t) * MAX_MSGS);
	memcpy(buf, source, sizeof(buf));
	payload.mode = FLEX_MODE_2FSK_3200BPS;
	capture_target = out;
	capture_count = 0;
	interpret_message(FLEX_STATE_2FSK_RX, &payload, buf, sizeof(buf));
	return capture_count;
}

static unsigned decode_variant(const variant_t* v, msg_t* out, size_t* demod_bytes)
{
	static uint8_t raw[8192];
	static uint8_t frame[2 + FRAME_BYTES];
	flex_payload_t payload;

	// Whole samples only (a trailing odd byte is ignored), plus one pad sample for the DFE delay
	size_t even = v->size & ~(size_t)1;
	assert_true(even + 2 <= sizeof(raw));
	memset(raw, 0, sizeof(raw));
	memcpy(raw, v->data, even);

	// flex_4fsk_sync() searches the first 8 samples for C-bar
	size_t start = v->c_bar_start > 4 ? v->c_bar_start - 4 : 0;
	memset(&payload, 0, sizeof(payload));
	frame[0] = 0x12;
	frame[1] = 0x7b;
	*demod_bytes =
		flex_4fsk_sync(&payload, &raw[start * 2], even + 2 - start * 2, &frame[2], FRAME_BYTES);

	memset(&payload, 0, sizeof(payload));
	memset(out, 0, sizeof(msg_t) * MAX_MSGS);
	payload.mode = FLEX_MODE_4FSK_3200BPS;
	capture_target = out;
	capture_count = 0;
	interpret_message(FLEX_STATE_4FSK_RX, &payload, frame, sizeof(frame));
	return capture_count;
}

static void fsk4_variant_decode_test(void** state)
{
	static msg_t expected[MAX_MSGS];
	static msg_t actual[MAX_MSGS];

	flex_decoder_register_enqueue_func(enqueue_msg);

	for(size_t i = 0; i < sizeof(variants) / sizeof(variants[0]); i++)
	{
		const variant_t* v = &variants[i];
		size_t demod_bytes = 0;
		unsigned n_expected = decode_source(v->source, expected);
		unsigned n_actual = decode_variant(v, actual, &demod_bytes);

		print_message("%s: %zu bytes demodulated, %u message(s)\n", v->name, demod_bytes, n_actual);
		assert_int_equal(demod_bytes, FRAME_BYTES);
		assert_true(n_expected > 0);
		assert_int_equal(n_actual, n_expected);
		for(unsigned m = 0; m < n_actual && m < MAX_MSGS; m++)
		{
			assert_int_equal(actual[m].addr, expected[m].addr);
			assert_int_equal(actual[m].format, expected[m].format);
			assert_int_equal(actual[m].length, expected[m].length);
			assert_memory_equal(actual[m].text, expected[m].text, expected[m].length);
		}
	}

	flex_decoder_register_enqueue_func(NULL);
}

static void fsk4_variant_payload_reuse_test(void** state)
{
	static msg_t expected[MAX_MSGS];
	static msg_t actual[MAX_MSGS];
	static uint8_t raw[8192];
	static uint8_t frame[2 + FRAME_BYTES];
	static flex_payload_t payload;
	const size_t order[] = {0, 6, 0, 3, 7};

	flex_decoder_register_enqueue_func(enqueue_msg);
	memset(&payload, 0, sizeof(payload));

	// The same payload is used for every frame without being cleared in between
	for(size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++)
	{
		const variant_t* v = &variants[order[i]];
		unsigned n_expected = decode_source(v->source, expected);

		size_t even = v->size & ~(size_t)1;
		memset(raw, 0, sizeof(raw));
		memcpy(raw, v->data, even);
		size_t start = v->c_bar_start > 4 ? v->c_bar_start - 4 : 0;
		frame[0] = 0x12;
		frame[1] = 0x7b;

		size_t demod_bytes =
			flex_4fsk_sync(&payload, &raw[start * 2], even + 2 - start * 2, &frame[2], FRAME_BYTES);
		assert_int_equal(demod_bytes, FRAME_BYTES);

		memset(actual, 0, sizeof(actual));
		capture_target = actual;
		capture_count = 0;
		payload.mode = FLEX_MODE_4FSK_3200BPS;
		interpret_message(FLEX_STATE_4FSK_RX, &payload, frame, sizeof(frame));

		assert_int_equal(capture_count, n_expected);
		for(unsigned m = 0; m < n_expected && m < MAX_MSGS; m++)
		{
			assert_int_equal(actual[m].addr, expected[m].addr);
			assert_int_equal(actual[m].format, expected[m].format);
			assert_int_equal(actual[m].length, expected[m].length);
			assert_memory_equal(actual[m].text, expected[m].text, expected[m].length);
		}
	}

	flex_decoder_register_enqueue_func(NULL);
}

#pragma mark - Public Functions -

int fsk4_variant_tests(void)
{
	const struct CMUnitTest fsk4_variant_test_list[] = {
		cmocka_unit_test(fsk4_variant_decode_test),
		cmocka_unit_test(fsk4_variant_payload_reuse_test),
	};

	return cmocka_run_group_tests(fsk4_variant_test_list, NULL, NULL);
}
