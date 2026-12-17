/*
 * Copyright © 2026 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "flex_decoder.h"
#include "tests.h"
#include <string.h>

static flex_frame_t frame = {0};
static flex_alpha_msg_header_t hdr = {0};

// The message is followed by a guard region to detect writes past the end of its buffer
static struct
{
	flex_parsed_msg_t msg;
	uint8_t guard[256];
} output;

/**
 * This is run once before one given test
 */
static int testSetup(void** state)
{
	(void)state;

	memset(&frame, 0, sizeof(flex_frame_t));
	memset(&hdr, 0, sizeof(flex_alpha_msg_header_t));
	memset(&output, 0, sizeof(output));
	memset(output.guard, 0xA5, sizeof(output.guard));

	return 0;
}

/**
 * This is run once after one given test
 */
static int testTeardown(void** state)
{
	return 0;
}

static uint8_t reverse_8(uint8_t value)
{
	uint8_t result = 0;

	for(unsigned i = 0; i < 8; i++)
	{
		result = (uint8_t)((result << 1) | ((value >> i) & 1));
	}

	return result;
}

// Packs three 7-bit characters into a message word, in the order decode_alpha_msg() reads them
static uint32_t alpha_word(char c0, char c1, char c2)
{
	const char chars[3] = {c0, c1, c2};
	uint32_t word = 0;

	for(unsigned i = 0; i < 3; i++)
	{
		word |= (uint32_t)reverse_8((uint8_t)chars[i]) << (24 - (7 * i));
	}

	return word;
}

static void alpha_word_round_trip_test(void** state)
{
	*getWord(&frame, 0) = alpha_word('F', 'L', 'X');
	hdr.fragmentnumber = 0x02; // Not the first fragment, so there is no signature character

	decode_alpha_msg(&frame, &hdr, 0, 1, &output.msg);

	assert_int_equal(output.msg.length, 4);
	assert_string_equal((const char*)output.msg.buffer, "FLX");
}

static void alpha_long_message_test(void** state)
{
	// 84 message words hold 251 characters after the signature, more than the buffer can hold
	const uint8_t length = 84;
	for(unsigned i = 0; i < length; i++)
	{
		*getWord(&frame, i) = alpha_word('A', 'B', 'C');
	}
	hdr.fragmentnumber = 0x03;

	decode_alpha_msg(&frame, &hdr, 0, length, &output.msg);

	// The message is truncated to fit, including its terminating NUL
	assert_int_equal(output.msg.length, MAX_FLEX_MSG_BUF_LEN);
	assert_int_equal(output.msg.buffer[MAX_FLEX_MSG_BUF_LEN - 1], 0);
	assert_memory_equal(output.msg.buffer, "BCABCABC", 8);

	for(size_t i = 0; i < sizeof(output.guard); i++)
	{
		assert_int_equal(output.guard[i], 0xA5);
	}
}

static void reverse_bits_8_test(void** state)
{
	for(unsigned value = 0; value < 256; value++)
	{
		assert_int_equal(REVERSE_BITS_8(value), reverse_8((uint8_t)value));
	}

	// Only the low 8 bits are reversed
	assert_int_equal(REVERSE_BITS_8(0x12345601UL), 0x80);
	assert_int_equal(REVERSE_BITS_8(0x1FFUL), 0xFF);
}

static void alpha_header_fragment_check_test(void** state)
{
	// The fragment check is k0-k7 from the top byte and k8-k9 from the next
	flex_alpha_msg_header_t parsed = decode_alpha_header(0x5AC1FFFF, 0);

	assert_int_equal(parsed.fragmentcheck, 0x35A);
}

// Leaves non-zero values on the stack, where a later call's uninitialized locals may land
static void __attribute__((noinline)) fill_stack(void)
{
	volatile uint8_t junk[512];

	for(size_t i = 0; i < sizeof(junk); i++)
	{
		junk[i] = 0xFF;
	}
}

static void alpha_header_continued_fragment_test(void** state)
{
	fill_stack();

	// A fragment other than the first (fragment number 0 here) has no signature
	flex_alpha_msg_header_t parsed = decode_alpha_header(0, 0xFFFFFFFF);

	assert_int_equal(parsed.fragmentnumber, 0);
	assert_int_equal(parsed.signature, 0);
}

static void binary_long_message_test(void** state)
{
	// A binary vector spanning 80 words carries about 200 bytes, more than the buffer can hold
	flex_vector_t vec = {0};
	vec.address = 1588792; // Short address
	vec.start = 1;
	vec.length = 80;
	for(unsigned i = 0; i < 11 * 8; i++)
	{
		*getWord(&frame, i) = 0xFFFFFFFF;
	}

	decode_binary_msg(&frame, &vec, 0, &output.msg);

	assert_int_equal(output.msg.length, MAX_FLEX_MSG_BUF_LEN);

	for(size_t i = 0; i < sizeof(output.guard); i++)
	{
		assert_int_equal(output.guard[i], 0xA5);
	}
}

static void alpha_vector_past_frame_end_test(void** state)
{
	// The words after the frame decode as 'Z' if they are read
	static struct
	{
		flex_frame_t frame;
		uint32_t after[64];
	} padded;
	memset(&padded, 0, sizeof(padded));
	for(size_t i = 0; i < sizeof(padded.after) / sizeof(padded.after[0]); i++)
	{
		padded.after[i] = alpha_word('Z', 'Z', 'Z');
	}

	// The last 8 words of the frame, then 32 words past its end
	for(unsigned i = 80; i < 88; i++)
	{
		*getWord(&padded.frame, i) = alpha_word('A', 'B', 'C');
	}
	hdr.fragmentnumber = 0x02;

	decode_alpha_msg(&padded.frame, &hdr, 80, 40, &output.msg);

	assert_int_equal(output.msg.length, 8 * 3 + 1);
	assert_null(memchr(output.msg.buffer, 'Z', output.msg.length));
}

#pragma mark - Public Functions -

int message_tests(void)
{
	const struct CMUnitTest message_test_list[] = {
		cmocka_unit_test_setup_teardown(alpha_word_round_trip_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(alpha_long_message_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(reverse_bits_8_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(alpha_header_fragment_check_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(alpha_header_continued_fragment_test, testSetup,
										testTeardown),
		cmocka_unit_test_setup_teardown(binary_long_message_test, testSetup, testTeardown),
		cmocka_unit_test_setup_teardown(alpha_vector_past_frame_end_test, testSetup, testTeardown),
	};

	return cmocka_run_group_tests(message_test_list, NULL, NULL);
}
