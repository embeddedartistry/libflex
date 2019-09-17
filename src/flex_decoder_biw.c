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

// Debug BIW decoding
#define DEBUG_BIW

/******************
 * Implementations *
 ******************/

bool process_biw(uint32_t biw_raw, flex_frame_t* frame)
{
#ifdef DEBUG_BIW
	debug_printf("Raw BIW: 0x%x, reversed: 0x%x\n", biw_raw, reverse_bits_32(biw_raw));
#endif
	flex_val_result_t result = validateWord(&biw_raw, (TASK_VALIDATE_CHECKSUM | TASK_REPAIR_2));
	switch(result)
	{
		case VALIDATE_REPAIRED_1:
#ifdef DEBUG_BIW
			debug_printf("Recovered BIW with 1 bit error\n");
#endif
			break;
		case VALIDATE_REPAIRED_2:
#ifdef DEBUG_BIW
			debug_printf("Recovered BIW With 2 bits error\n");
#endif
			break;
		case VALIDATE_FAIL:
			debug_printf("Unable to validate/repair BIW for flex frame. Discarding frame.\n");
			return false;
			break;
		default:
			break;
	}

	biw_raw >>= 6;
	frame->biw.sys_frame_collapse = REVERSE_BITS_8((uint8_t)biw_raw) & 0x07;
	biw_raw >>= 2;
	frame->biw.carry_on = REVERSE_BITS_8((uint8_t)biw_raw) & 0x03;
	biw_raw >>= 6;
	frame->biw.vector_start = REVERSE_BITS_8((uint8_t)biw_raw) & 0x3F;
	biw_raw >>= 2;
	frame->biw.eob_info = REVERSE_BITS_8((uint8_t)biw_raw) & 0x03;
	frame->biw.address_start = frame->biw.eob_info + 1;
	biw_raw >>= 4;
	frame->biw.priority = REVERSE_BITS_8((uint8_t)biw_raw) & 0x0F;

#ifdef DEBUG_BIW
	debug_printf("Decoded BIW: Priority=%d, CarryOn=%d, VectorStart=%d, AddressStart=%d, "
				 "EOB=%d, Collapse=%d\n",
				 frame->biw.priority, frame->biw.carry_on, frame->biw.vector_start,
				 frame->biw.address_start, frame->biw.eob_info, frame->biw.sys_frame_collapse);
#endif

	return true;
}

void parse_for_additional_biws(flex_frame_t* frame)
{
	switch(frame->biw.eob_info)
	{
		case 3:
			if(validateWord(&(frame->blocks[0].word[3]), TASK_REPAIR_2 | TASK_VALIDATE_CHECKSUM))
			{
				process_biw_extra(frame->blocks[0].word[3]);
			}
			/* fall through */
		case 2:
			if(validateWord(&(frame->blocks[0].word[2]), TASK_REPAIR_2 | TASK_VALIDATE_CHECKSUM))
			{
				process_biw_extra(frame->blocks[0].word[2]);
			}
			/* fall through */
		case 1:
			if(validateWord(&(frame->blocks[0].word[1]), TASK_REPAIR_2 | TASK_VALIDATE_CHECKSUM))
			{
				process_biw_extra(frame->blocks[0].word[1]);
			}
			break;
		case 0:
#ifdef DEBUG_BIW
			debug_printf("No additional BIWs detected\n");
#endif
			break;
	}
}

// TODO: add in a time handler to deal with this?
void process_biw_extra(uint32_t biw_raw)
{
	uint32_t type = (biw_raw) >> 20;
	type = REVERSE_BITS_8((uint8_t)type) & 0x7;
	uint8_t month, day, seconds, minutes, hour;
	uint16_t year;

	switch(type)
	{
		// local id
		case 0x0:
			biw_raw >>= 17;
			debug_printf("LOCAL ID SET: TIMEZONE=0x%x\n",
						 (uint8_t)REVERSE_BITS_8((uint8_t)biw_raw) & 0x1F);
			debug_printf("WARNING: TIME NOT BEING HANDLED!\n");
			break;
		// MDY
		case 0x1:
			biw_raw >>= 7;
			month = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x0F;
			biw_raw >>= 5;
			day = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x1F;
			biw_raw >>= 5;
			year = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x1F;
			debug_printf("DATE SET: MONTH=%d, DAY=%d, YEAR=%d\n", month, day, year);
			debug_printf("WARNING: TIME NOT BEING HANDLED!\n");
			break;
		// HMS
		case 0x2:
			biw_raw >>= 6;
			seconds = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x07;
			seconds = (seconds * 7) + (seconds >> 1);
			biw_raw >>= 6;
			minutes = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x3F;
			biw_raw >>= 5;
			hour = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x1F;
			debug_printf("TIME SET: HOUR=%d, MIN=%d, SEC=%d\n", hour, minutes, seconds);
			debug_printf("WARNING: TIME NOT BEING HANDLED!\n");
		// Spare / offset
		case 0x3:
			debug_printf("SPARE/OFFSET SET\n");
			debug_printf("WARNING: THIS BIW IS IGNORED\n");
			break;
	}
}
