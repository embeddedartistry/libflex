/*
 * Copyright © 2026 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "flex_decoder.h"
#include "flex_state_machine.h"
#include "tests.h"
#include <string.h>

// Block information words from fsk2_3200_alpha (phase A) and fsk2_3200_short_addr_phase_b
#define BIW_PHASE_A 0x84300791
#define BIW_PHASE_B 0x68100633

static flex_frame_t frame = {0};
static unsigned msg_count = 0;

static uint8_t enqueue_msg(uint8_t radio_id, uint32_t address, pager_time_t timestamp,
						   flex_supported_format_e format, uint8_t length, uint8_t* message)
{
	msg_count++;

	return 1;
}

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&frame, 0, sizeof(flex_frame_t));
	msg_count = 0;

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

static void validate_word_pass_test(void** state)
{
	uint32_t word = BIW_PHASE_A;

	assert_int_equal(validateWord(&word, TASK_VALIDATE_CHECKSUM | TASK_REPAIR_2), VALIDATE_PASS);
	assert_int_equal(word, BIW_PHASE_A);
}

static void validate_word_one_bit_error_test(void** state)
{
	for(unsigned bit = 0; bit < 32; bit++)
	{
		uint32_t word = BIW_PHASE_A ^ (1UL << bit);

		assert_int_equal(validateWord(&word, TASK_REPAIR_2), VALIDATE_REPAIRED_1);
		assert_int_equal(word, BIW_PHASE_A);
	}
}

static void validate_word_two_bit_error_test(void** state)
{
	for(unsigned bit1 = 0; bit1 < 32; bit1++)
	{
		for(unsigned bit2 = bit1 + 1; bit2 < 32; bit2++)
		{
			uint32_t word = BIW_PHASE_A ^ (1UL << bit1) ^ (1UL << bit2);

			assert_int_equal(validateWord(&word, TASK_REPAIR_2), VALIDATE_REPAIRED_2);
			assert_int_equal(word, BIW_PHASE_A);
		}
	}
}

static void validate_word_no_repair_test(void** state)
{
	uint32_t word = BIW_PHASE_A ^ (1UL << 20);

	assert_int_equal(validateWord(&word, TASK_VALIDATE_CHECKSUM), VALIDATE_FAIL);
}

static void validate_word_idle_test(void** state)
{
	uint32_t word = 0xAAAAAAAA;

	assert_int_equal(validateWord(&word, TASK_REPAIR_2), VALIDATE_PASS);
}

static void biw_phase_a_test(void** state)
{
	assert_true(process_biw(BIW_PHASE_A, &frame));

	assert_int_equal(frame.biw.priority, 2);
	assert_int_equal(frame.biw.carry_on, 0);
	assert_int_equal(frame.biw.eob_info, 0);
	assert_int_equal(frame.biw.address_start, 1);
	assert_int_equal(frame.biw.vector_start, 3);
}

static void biw_phase_b_test(void** state)
{
	assert_true(process_biw(BIW_PHASE_B, &frame));

	assert_int_equal(frame.biw.priority, 1);
	assert_int_equal(frame.biw.carry_on, 0);
	assert_int_equal(frame.biw.eob_info, 0);
	assert_int_equal(frame.biw.address_start, 1);
	assert_int_equal(frame.biw.vector_start, 2);
}

static void biw_bit_errors_test(void** state)
{
	// One bit error in the data bits and one in the check bits
	assert_true(process_biw(BIW_PHASE_B ^ (1UL << 31) ^ (1UL << 0), &frame));

	assert_int_equal(frame.biw.priority, 1);
	assert_int_equal(frame.biw.address_start, 1);
	assert_int_equal(frame.biw.vector_start, 2);
}

static void biw_invalid_test(void** state)
{
	assert_false(process_biw(0xD57117D1, &frame));
}

static void biw_no_vectors_test(void** state)
{
	// A valid BIW whose vector field starts at the end of the BIW block (no vectors)
	assert_true(process_biw(0xF5529951, &frame));
	assert_int_equal(frame.biw.eob_info, 2);
	assert_int_equal(frame.biw.vector_start, 2);

	find_all_non_instruction_vectors(&frame);

	assert_int_equal(msg_count, 0);
}

#pragma mark - Public Functions -

int validation_tests(void)
{
	const struct CMUnitTest validation_test_list[] = {
		cmocka_unit_test_setup_teardown(validate_word_pass_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(validate_word_one_bit_error_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(validate_word_two_bit_error_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(validate_word_no_repair_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(validate_word_idle_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(biw_phase_a_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(biw_phase_b_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(biw_bit_errors_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(biw_invalid_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(biw_no_vectors_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(validation_test_list, NULL, NULL);
}
