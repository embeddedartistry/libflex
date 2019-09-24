#include "am_util.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include <assert.h>

/**************
 * Definitions *
 **************/

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_stdio_printf
#else
#define debug_printf(...)
#endif

/******************
 * Implementations *
 ******************/

uint32_t get_flex_word(const uint8_t* payload, uint8_t word_position, flex_mode_t mode,
					   uint8_t phase)
{
	uint32_t word = 0;
	uint8_t bit_mask;
	uint8_t advancement;

	assert(word_position < 8);

	word_position = word_position | (phase << 3);

	switch(mode)
	{
		case FLEX_MODE_2FSK_1600BPS:
			bit_mask = 0x80 >> word_position;
			advancement = 1;
			break;
		case FLEX_MODE_2FSK_3200BPS:
		case FLEX_MODE_4FSK_3200BPS:
			// 2 Blocks are interleaved so this math makes sense :)
			word_position = (word_position << 1) | ((word_position >> 3) & 1); // From AXSem Example
			if(word_position & 8)
			{
				payload++;
			}
			bit_mask = 0x80 >> (word_position & 7);
			advancement = 2;
			break;
		case FLEX_MODE_4FSK_6400BPS:
			// 4 Blocks are interleaved so this math makes sense :)
			word_position = (word_position << 2) | ((word_position >> 3) & 3); // From AXSem Example
			payload += ((word_position >> 3) & 3);
			bit_mask = 0x80 >> (word_position & 7);
			advancement = 4;
			break;
		default:
			assert(0); // Invalid mode
	};

	for(unsigned i = 0; i < 32; i++)
	{
		word <<= 1;
		if(*payload & bit_mask)
		{
			word |= 1;
		}
		payload += advancement;
	}

	return word;
}

void convert_to_blocks(const uint8_t* payload, size_t len, flex_mode_t mode, flex_frame_t* frame,
					   uint8_t phase)
{
	assert(len >= (11 * 8 * 4));
	unsigned bytes_per_block;

	switch(mode)
	{
		case FLEX_MODE_2FSK_1600BPS:
			debug_printf("Converting to blocks for 1600bps\n");
			bytes_per_block = BYTES_TO_ADVANCE_PER_BLOCK_1600BPS;
			assert(phase < 1); // 2-FSK 1600bps only has one phase per frame
			break;
		case FLEX_MODE_2FSK_3200BPS:
		case FLEX_MODE_4FSK_3200BPS:
			debug_printf("Converting to blocks for 3200bps, phase: %d\n", phase);
			bytes_per_block = BYTES_TO_ADVANCE_PER_BLOCK_3200BPS;
			assert(phase < 2); // 3200bps modes have two phases per frame
			break;
		case FLEX_MODE_4FSK_6400BPS:
			debug_printf("Converting to blocks for 6400bps, phase: %d\n", phase);
			bytes_per_block = BYTES_TO_ADVANCE_PER_BLOCK_6400BPS;
			assert(phase < 4); // 6400bps mode has four phases per frame
			break;
		default:
			assert(0);
			break;
	}

	for(int block_counter = 0; block_counter < 11; block_counter++)
	{
		for(int word_counter = 0; word_counter < 8; word_counter++)
		{
			frame->blocks[block_counter].word[word_counter] = get_flex_word(
				&(payload[block_counter * bytes_per_block]), word_counter, mode, phase);
		}
	}
}

bool check_for_idle_block(flex_frame_t* frame, uint8_t block)
{
	bool result = false;

	if((frame->blocks[block].word[0] == 0xAAAAAAAA) && (frame->blocks[block].word[1] == 0xAAAAAAAA))
	{
#ifdef DEBUG_VALIDATION_CHECKS
		debug_printf("Block %d is an IDLE block\n", block);
#endif
		result = true;
	}

	return result;
}
