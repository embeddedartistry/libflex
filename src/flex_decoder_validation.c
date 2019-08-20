#include "am_util.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include <assert.h>

/**************
 * Definitions *
 **************/

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_debug_printf
#else
#define debug_printf(...)
#endif

// Debug BCH validation, checksum validation, error correction
//#define DEBUG_VALIDATION_CHECKS

/******************
 * Implementations *
 ******************/

bool validateBCH(uint32_t input)
{
	uint32_t test_word =
		input & 0xFFFFF800; // Select only first 21 bits - other 10 are CRC + Parity
	return input == recreate_crc(test_word);
}

// Motorola checksum is the 4-bit checksum used by FIW and BIW
bool validateMotorolaChecksum(uint32_t word)
{
	uint8_t checksum;
	uint8_t totalizer = 0;

	checksum = ((uint8_t)(word >> 28)) & 0x0F;
	word >>= 4;
	totalizer = REVERSE_BITS_8((uint8_t)word) & 0x01;
	word >>= 4;
	totalizer += REVERSE_BITS_8((uint8_t)word) & 0x0F;
	word >>= 4;
	totalizer += REVERSE_BITS_8((uint8_t)word) & 0x0F;
	word >>= 4;
	totalizer += REVERSE_BITS_8((uint8_t)word) & 0x0F;
	word >>= 4;
	totalizer += REVERSE_BITS_8((uint8_t)word) & 0x0F;
	totalizer &= 0x0F;
	totalizer = REVERSE_BITS_8(totalizer);
	totalizer ^= 0xFF;
	totalizer >>= 4;

	return (totalizer == checksum);
}

flex_val_result_t validateWord(uint32_t* word, flex_val_task_t task)
{
	flex_val_result_t result = VALIDATE_PASS;
	uint32_t value = *word;

	if(*word == 0xAAAAAAAA)
	{
		// We can't actually repair Idle words :)
#ifdef DEBUG_VALIDATION_CHECKS
		debug_printf("Idle word detected: aborting validation\n");
#endif
		return VALIDATE_PASS;
	}

	if(validateBCH(value))
	{
		// If we need to validate the checksum, the second argument will run
		// and if it is false (checksum failed), then we will change the result to fail.
		if((task & TASK_VALIDATE_CHECKSUM) && !validateMotorolaChecksum(value))
		{
			result = VALIDATE_FAIL;
		}
	}
	else
	{
#ifdef DEBUG_VALIDATION_CHECKS
		debug_printf("BCH Invalid for word 0x%x, attempting repair\n", value);
#endif
		result = attempt_repair(word, task);
	}

	return result;
}

void validate_single_block(flex_block_t* block)
{
	flex_val_result_t result;

	for(int i = 0; i < 8; i++)
	{
		result = validateWord(&block->word[i], TASK_REPAIR_2 /*| TASK_VALIDATE_CHECKSUM*/);
		if(result != VALIDATE_FAIL)
		{
			block->checksum |= (1 << i);
		}
#ifdef DEBUG_VALIDATION_CHECKS
		else
		{
			debug_printf("Could not recover error in word %d\n", i);
		}
#endif
	}
#if 0
    for(unsigned i = 0; i < 8; i++)
    {
        if(validateBCH(block->word[i]))
        {
            block->checksum |= (1 << i);
        }
        else
        {
            // Attempt to recover invalid blocks
            block->word[i] = recoverError(block->word[i]);
            if(validateBCH(block->word[i]))
            {
                debug_printf("Recovered error in word %d\n", i);
                block->checksum |= (1 << i);
            }
            else
            {
                debug_printf("Could not recover error in word %d\n", i);
            }
        }
    }
#endif
}

void validate_blocks(flex_frame_t* frame)
{
	for(int i = 0; i < 11; i++)
	{
#ifdef DEBUG_VALIDATION_CHECKS
		debug_printf("Validating block %d\n", i);
#endif
		if(check_for_idle_block(frame, i) == false)
		{
			// IDLE blocks can't actually be validated - only validate non-IDLE
			validate_single_block(&(frame->blocks[i]));
		}
	}
}

flex_val_result_t validateNonBCHWord(uint32_t* word, flex_val_task_t task)
{
	flex_val_result_t result = VALIDATE_PASS;
	uint32_t value = *word;

	if(*word == 0xAAAAAAAA)
	{
		// We can't actually repair Idle words :)
#ifdef DEBUG_VALIDATION_CHECKS
		debug_printf("Idle word detected: aborting validation\n");
#endif
		return VALIDATE_PASS;
	}

	if(!validateMotorolaChecksum(value))
	{
#ifdef DEBUG_VALIDATION_CHECKS
		debug_printf("Motorola checksum Invalid for word 0x%x, attempting repair\n", value);
#endif
		result = attempt_repair_nonBCH(word, task);
	}

	return result;
}

flex_val_result_t attempt_repair(uint32_t* word, flex_val_task_t task)
{
	flex_val_result_t result = VALIDATE_FAIL;
	uint8_t counter;
	uint8_t counter2;
	uint32_t value = *word;

	if(task & TASK_REPAIR_1)
	{
		for(counter = 0; counter < 31; counter++)
		{
			if(validateBCH(value ^ (1 << counter)))
			{
				value = (value ^ (1 << counter));
				*word = value;
				if((task & TASK_VALIDATE_CHECKSUM))
				{
					return validateMotorolaChecksum(value) ? VALIDATE_REPAIRED_1 : VALIDATE_FAIL;
				}
				else
				{
					return VALIDATE_REPAIRED_1;
				}
			}
		}
	}

	if(task & TASK_REPAIR_2)
	{
		for(counter2 = 0; counter2 < 31; counter2++)
		{
			for(counter = counter2 + 1; counter < 31; counter++)
			{
				if(validateBCH((value ^ (1 << counter)) ^ (1 << counter2)))
				{
#ifdef DEBUG_VALIDATION_CHECKS
					debug_printf("BCH validated after correction\n");
#endif
					value = (value ^ (1 << counter)) ^ (1 << counter2);
					*word = value;
					if((task & TASK_VALIDATE_CHECKSUM))
					{
#ifdef DEBUG_VALIDATION_CHECKS
						debug_printf("Validating checksum after repair\n");
#endif
						return validateMotorolaChecksum(value) ? VALIDATE_REPAIRED_2
															   : VALIDATE_FAIL;
					}
					else
					{
						return VALIDATE_REPAIRED_2;
					}
				}
			}
		}
	}

	return result;
}

uint32_t recreate_crc(uint32_t input)
{
	uint32_t codeword = input;
	uint32_t local_codeword = input; // BCH
	uint32_t parity = 0;

	for(int bit = 1; bit <= 21; bit++, codeword <<= 1)
	{
		if(codeword & 0x80000000)
		{
			codeword ^= 0xED200000;
		}
	}

	local_codeword |= (codeword >> 21);

	// calculate parity
	codeword = local_codeword;
	for(int bit = 1; bit <= 32; bit++, codeword <<= 1)
	{
		if(codeword & 0x80000000)
		{
			parity++;
		}
	}

	// make even parity
	if(parity & 1)
	{
		local_codeword++;
	}

	return local_codeword;
}

flex_val_result_t attempt_repair_nonBCH(uint32_t* word, flex_val_task_t task)
{
	flex_val_result_t result = VALIDATE_FAIL;
	uint8_t counter;
	uint8_t counter2;
	uint32_t value = *word;

	/**
	 * We're differing here from the BCH-based approach because we want to assume
	 * first that the checksum is correct... we can start modifying the checksum first,
	 * but then we tend to make things "repaired" but wrong by changing the checksum and
	 * not the data...
	 */

	if(task & TASK_REPAIR_1)
	{
		for(counter = 32; counter > 0; counter--)
		{
			if(validateMotorolaChecksum(value ^ (1 << (counter - 1))))
			{
				value = (value ^ (1 << (counter - 1)));
				*word = value;
#ifdef DEBUG_VALIDATION_CHECKS
				debug_printf("Repaired value with 1 bit error, now: 0x%x\n", value);
#endif
				return VALIDATE_REPAIRED_1;
			}
		}
	}

	if(task & TASK_REPAIR_2)
	{
		for(counter2 = 32; counter2 > 0; counter2--)
		{
			for(counter = counter2 - 1; counter > 0; counter--)
			{
				if(validateMotorolaChecksum((value ^ (1 << (counter - 1))) ^ (1 << (counter2 - 1))))
				{
					value = (value ^ (1 << (counter - 1))) ^ (1 << (counter2 - 1));
					*word = value;
#ifdef DEBUG_VALIDATION_CHECKS
					debug_printf("Repaired value with 2 bit error, now: 0x%x\n", value);
#endif
					return VALIDATE_REPAIRED_2;
				}
			}
		}
	}

	return result;
}
