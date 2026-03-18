/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "flex_decoder.h"
#include "tests.h"
#include <string.h>

/* Tests for recreate_crc() and validateBCH() */

static void test_recreate_crc_produces_valid_bch(void** state)
{
	/*
	 * recreate_crc() takes a 32-bit word with the upper 21 bits as data and
	 * fills in the lower 11 bits as the BCH check bits + parity.
	 * The result must always pass validateBCH().
	 */
	uint32_t payload_bits = 0x12345800; /* data in upper 21 bits */
	uint32_t valid_word = recreate_crc(payload_bits);
	assert_true(validateBCH(valid_word));
}

static void test_recreate_crc_preserves_data_bits(void** state)
{
	/* The upper 21 bits (data) should be unchanged after recreate_crc */
	uint32_t payload_bits = 0xABCDE800;
	uint32_t valid_word = recreate_crc(payload_bits);
	assert_int_equal(valid_word & 0xFFFFF800, payload_bits & 0xFFFFF800);
}

static void test_recreate_crc_all_zeros(void** state)
{
	/* All-zero payload should still produce a BCH-valid word */
	uint32_t valid_word = recreate_crc(0x00000000);
	assert_true(validateBCH(valid_word));
}

static void test_recreate_crc_all_ones_payload(void** state)
{
	/* All-ones in the data portion should produce a BCH-valid word */
	uint32_t valid_word = recreate_crc(0xFFFFF800);
	assert_true(validateBCH(valid_word));
}

static void test_validateBCH_multiple_valid_words(void** state)
{
	/* Verify validateBCH works for a range of payloads */
	uint32_t payloads[] = {
		0x00001800, 0x12345800, 0x55555800, 0x87654800, 0xAAAAA800,
	};

	for(unsigned i = 0; i < sizeof(payloads) / sizeof(payloads[0]); i++)
	{
		uint32_t valid_word = recreate_crc(payloads[i]);
		assert_true(validateBCH(valid_word));
	}
}

/* Tests for validateWord() */

static void test_validateWord_idle_word(void** state)
{
	/*
	 * The idle pattern 0xAAAAAAAA is treated specially - it bypasses BCH
	 * validation and always returns VALIDATE_PASS. It must also not be
	 * modified.
	 */
	uint32_t idle = 0xAAAAAAAA;
	flex_val_result_t result = validateWord(&idle, TASK_REPAIR_1 | TASK_REPAIR_2);
	assert_int_not_equal(result, VALIDATE_FAIL);
	assert_int_equal(idle, 0xAAAAAAAA);
}

static void test_validateWord_valid_bch_word_passes(void** state)
{
	/* A BCH-valid word should pass validateWord with any repair task */
	uint32_t valid_word = recreate_crc(0x55555800);
	flex_val_result_t result = validateWord(&valid_word, TASK_REPAIR_1 | TASK_REPAIR_2);
	assert_int_not_equal(result, VALIDATE_FAIL);
}

static void test_validateWord_no_task_fails_invalid(void** state)
{
	/*
	 * A word that fails BCH validation with no repair tasks should return
	 * VALIDATE_FAIL. The value 0x00000001 is not a valid BCH codeword.
	 */
	uint32_t bad_word = 0x00000001;
	/* Confirm it's actually invalid first */
	if(!validateBCH(bad_word))
	{
		uint32_t word_copy = bad_word;
		/* With task=0, no repair is attempted */
		flex_val_result_t result = validateWord(&word_copy, 0);
		assert_int_equal(result, VALIDATE_FAIL);
	}
}

/* Tests for attempt_repair() */

static void test_attempt_repair_single_bit_corrects(void** state)
{
	/*
	 * BCH (31,21) codes can detect and correct single-bit errors.
	 * Flipping one bit in a valid codeword must be repairable with TASK_REPAIR_1.
	 */
	uint32_t valid_word = recreate_crc(0x12345800);

	/* Flip bit 5 (a check bit in the lower 11-bit region) */
	uint32_t corrupted = valid_word ^ (1u << 5);

	/* BCH guarantees a single bit flip produces a non-codeword */
	assert_false(validateBCH(corrupted));

	flex_val_result_t result = attempt_repair(&corrupted, TASK_REPAIR_1);
	assert_int_not_equal(result, VALIDATE_FAIL);
	assert_true(validateBCH(corrupted));
}

static void test_attempt_repair_single_bit_in_data_region(void** state)
{
	/* Flipping a bit in the data region (upper 21 bits) should also be repairable */
	uint32_t valid_word = recreate_crc(0x87654800);

	/* Flip bit 15 (a data bit) */
	uint32_t corrupted = valid_word ^ (1u << 15);
	assert_false(validateBCH(corrupted));

	flex_val_result_t result = attempt_repair(&corrupted, TASK_REPAIR_1);
	assert_int_not_equal(result, VALIDATE_FAIL);
	assert_true(validateBCH(corrupted));
}

static void test_attempt_repair_double_bit_corrects(void** state)
{
	/*
	 * TASK_REPAIR_2 exhaustively tries all pairs of bits.
	 * Flipping two bits in a valid codeword should be repairable.
	 */
	uint32_t valid_word = recreate_crc(0x87654800);

	/* Flip two bits in the check region */
	uint32_t corrupted = valid_word ^ (1u << 3) ^ (1u << 8);
	assert_false(validateBCH(corrupted));

	flex_val_result_t result = attempt_repair(&corrupted, TASK_REPAIR_2);
	assert_int_not_equal(result, VALIDATE_FAIL);
	assert_true(validateBCH(corrupted));
}

static void test_attempt_repair_no_task_returns_fail(void** state)
{
	/*
	 * With no repair tasks, attempt_repair should immediately return
	 * VALIDATE_FAIL without modifying the word.
	 */
	uint32_t bad_word = 0x00000001;
	if(!validateBCH(bad_word))
	{
		uint32_t original = bad_word;
		flex_val_result_t result = attempt_repair(&bad_word, 0);
		assert_int_equal(result, VALIDATE_FAIL);
		/* Word must not be modified */
		assert_int_equal(bad_word, original);
	}
}

static void test_attempt_repair_task1_only_single_bit(void** state)
{
	/* TASK_REPAIR_1 alone should handle single bit errors */
	uint32_t valid_word = recreate_crc(0xAAAAA800);
	uint32_t corrupted = valid_word ^ (1u << 20);
	assert_false(validateBCH(corrupted));

	flex_val_result_t result = attempt_repair(&corrupted, TASK_REPAIR_1);
	assert_int_not_equal(result, VALIDATE_FAIL);
	assert_int_equal(result, VALIDATE_REPAIRED_1);
}

#pragma mark - Public Functions -

int validation_tests(void)
{
	const struct CMUnitTest validation_test_list[] = {
		cmocka_unit_test(test_recreate_crc_produces_valid_bch),
		cmocka_unit_test(test_recreate_crc_preserves_data_bits),
		cmocka_unit_test(test_recreate_crc_all_zeros),
		cmocka_unit_test(test_recreate_crc_all_ones_payload),
		cmocka_unit_test(test_validateBCH_multiple_valid_words),
		cmocka_unit_test(test_validateWord_idle_word),
		cmocka_unit_test(test_validateWord_valid_bch_word_passes),
		cmocka_unit_test(test_validateWord_no_task_fails_invalid),
		cmocka_unit_test(test_attempt_repair_single_bit_corrects),
		cmocka_unit_test(test_attempt_repair_single_bit_in_data_region),
		cmocka_unit_test(test_attempt_repair_double_bit_corrects),
		cmocka_unit_test(test_attempt_repair_no_task_returns_fail),
		cmocka_unit_test(test_attempt_repair_task1_only_single_bit),
	};

	return cmocka_run_group_tests(validation_test_list, NULL, NULL);
}
