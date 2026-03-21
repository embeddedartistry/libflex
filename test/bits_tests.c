/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "flex_decoder.h"
#include "tests.h"

/* Tests for reverse_bits_32() */

static void test_reverse_bits_32_zero(void** state)
{
	assert_int_equal(reverse_bits_32(0x00000000), 0x00000000);
}

static void test_reverse_bits_32_all_ones(void** state)
{
	assert_int_equal(reverse_bits_32(0xFFFFFFFF), 0xFFFFFFFF);
}

static void test_reverse_bits_32_single_high_bit(void** state)
{
	/* 0x80000000 = 1000...0000, reversed = 0000...0001 */
	assert_int_equal(reverse_bits_32(0x80000000), 0x00000001);
}

static void test_reverse_bits_32_single_low_bit(void** state)
{
	/* 0x00000001 = 0000...0001, reversed = 1000...0000 */
	assert_int_equal(reverse_bits_32(0x00000001), 0x80000000);
}

static void test_reverse_bits_32_byte_pattern(void** state)
{
	/*
	 * The function reverses all 32 bits (byte-swap + in-byte reversal).
	 * 0xAB = 1010 1011, reversed = 1101 0101 = 0xD5
	 * reverse_bits_32(0xAB000000) => 0x000000D5
	 */
	assert_int_equal(reverse_bits_32(0xAB000000), 0x000000D5);
}

static void test_reverse_bits_32_known_word(void** state)
{
	/*
	 * reverse_bits_32(0x12345678):
	 *   bytes: 0x78, 0x56, 0x34, 0x12
	 *   0x78 = 0111 1000 -> 0001 1110 = 0x1E
	 *   0x56 = 0101 0110 -> 0110 1010 = 0x6A
	 *   0x34 = 0011 0100 -> 0010 1100 = 0x2C
	 *   0x12 = 0001 0010 -> 0100 1000 = 0x48
	 *   result: q[3]=0x1E, q[2]=0x6A, q[1]=0x2C, q[0]=0x48 => 0x1E6A2C48
	 */
	assert_int_equal(reverse_bits_32(0x12345678), 0x1E6A2C48);
}

static void test_reverse_bits_32_roundtrip(void** state)
{
	/* Double-reversing should recover the original value */
	uint32_t value = 0xDEADBEEF;
	assert_int_equal(reverse_bits_32(reverse_bits_32(value)), value);
}

static void test_reverse_bits_32_alternating(void** state)
{
	/*
	 * 0xAAAAAAAA = 1010 1010 ... repeated
	 * Reversed:   0101 0101 ... = 0x55555555
	 */
	assert_int_equal(reverse_bits_32(0xAAAAAAAA), 0x55555555);
	assert_int_equal(reverse_bits_32(0x55555555), 0xAAAAAAAA);
}

/* Tests for count_set_bits() */

static void test_count_set_bits_zero(void** state)
{
	assert_int_equal(count_set_bits(0x00000000), 0);
}

static void test_count_set_bits_all_ones(void** state)
{
	assert_int_equal(count_set_bits(0xFFFFFFFF), 32);
}

static void test_count_set_bits_boundary_values(void** state)
{
	/* Single bits at low and high ends */
	assert_int_equal(count_set_bits(0x00000001), 1);
	assert_int_equal(count_set_bits(0x80000000), 1);
	/* Nibbles at low and high ends */
	assert_int_equal(count_set_bits(0x0000000F), 4);
	assert_int_equal(count_set_bits(0xF0000000), 4);
}

static void test_count_set_bits_byte(void** state)
{
	assert_int_equal(count_set_bits(0x000000FF), 8);
}

static void test_count_set_bits_alternating(void** state)
{
	/* 0xAAAAAAAA = 1010...1010 = 16 bits set */
	assert_int_equal(count_set_bits(0xAAAAAAAA), 16);
	/* 0x55555555 = 0101...0101 = 16 bits set */
	assert_int_equal(count_set_bits(0x55555555), 16);
}

static void test_count_set_bits_known(void** state)
{
	/* 0x12345678: count individual bytes
	 *   0x78 = 0111 1000 = 4 bits
	 *   0x56 = 0101 0110 = 4 bits
	 *   0x34 = 0011 0100 = 3 bits
	 *   0x12 = 0001 0010 = 2 bits
	 *   total = 13 bits
	 */
	assert_int_equal(count_set_bits(0x12345678), 13);
}

/* Tests for REVERSE_BITS_8 macro */

static void test_reverse_bits_8_macro(void** state)
{
	/*
	 * REVERSE_BITS_8 uses a 64-bit intermediate, so mask to 8 bits to isolate
	 * the reversed byte.
	 */
	/* 0x01 = 0000 0001 -> 1000 0000 = 0x80 */
	assert_int_equal(REVERSE_BITS_8(0x01) & 0xFF, 0x80);
	/* 0x80 = 1000 0000 -> 0000 0001 = 0x01 */
	assert_int_equal(REVERSE_BITS_8(0x80) & 0xFF, 0x01);
	/* 0x0F = 0000 1111 -> 1111 0000 = 0xF0 */
	assert_int_equal(REVERSE_BITS_8(0x0F) & 0xFF, 0xF0);
	/* 0xFF = 1111 1111 -> 1111 1111 = 0xFF */
	assert_int_equal(REVERSE_BITS_8(0xFF) & 0xFF, 0xFF);
	/* 0x00 = 0000 0000 -> 0000 0000 = 0x00 */
	assert_int_equal(REVERSE_BITS_8(0x00) & 0xFF, 0x00);
	/* 0xAB = 1010 1011 -> 1101 0101 = 0xD5 */
	assert_int_equal(REVERSE_BITS_8(0xAB) & 0xFF, 0xD5);
}

#pragma mark - Public Functions -

int bits_tests(void)
{
	const struct CMUnitTest bits_test_list[] = {
		cmocka_unit_test(test_reverse_bits_32_zero),
		cmocka_unit_test(test_reverse_bits_32_all_ones),
		cmocka_unit_test(test_reverse_bits_32_single_high_bit),
		cmocka_unit_test(test_reverse_bits_32_single_low_bit),
		cmocka_unit_test(test_reverse_bits_32_byte_pattern),
		cmocka_unit_test(test_reverse_bits_32_known_word),
		cmocka_unit_test(test_reverse_bits_32_roundtrip),
		cmocka_unit_test(test_reverse_bits_32_alternating),
		cmocka_unit_test(test_count_set_bits_zero),
		cmocka_unit_test(test_count_set_bits_all_ones),
		cmocka_unit_test(test_count_set_bits_boundary_values),
		cmocka_unit_test(test_count_set_bits_byte),
		cmocka_unit_test(test_count_set_bits_alternating),
		cmocka_unit_test(test_count_set_bits_known),
		cmocka_unit_test(test_reverse_bits_8_macro),
	};

	return cmocka_run_group_tests(bits_test_list, NULL, NULL);
}
