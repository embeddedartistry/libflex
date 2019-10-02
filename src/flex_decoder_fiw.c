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

// Debug FIW decoding
#define DEBUG_FIW

/******************
 * Implementations *
 ******************/

flex_state_t process_fiw(uint32_t fiw_raw, flex_frame_t* frame, flex_state_t next_state)
{
	debug_printf("FIW Raw: 0x%x\n", fiw_raw);
	// Make sure this is valid BCH
	bool valid_bch = validateBCH(fiw_raw);
	if(!valid_bch)
	{
		debug_printf("FIW error: invalid BCH, returning to wait state\n");
		return FLEX_STATE_WAIT_FOR_RX;
	}

	// Check the Motorola Checksum to ensure payload is good
	bool valid_fiw = validateMotorolaChecksum(fiw_raw);
	if(!valid_fiw)
	{
		debug_printf("FIW error: motorola checksum mismatch, returning to wait state\n");
		return FLEX_STATE_WAIT_FOR_RX;
	}

	// Process FIW data
	fiw_raw >>= 11; // Get rid of CRC + Parity
	frame->fiw.traffic = fiw_raw & 0x0F;
	frame->fiw.repeat = fiw_raw * 0x10;
	fiw_raw >>= 5; // shift off reserved bit, traffic, and repeat
	frame->fiw.frame = REVERSE_BITS_8((uint8_t)fiw_raw);
	fiw_raw >>= 4; // Shift off frame
	frame->fiw.cycle = REVERSE_BITS_8((uint8_t)(fiw_raw & 0xF0));

#ifdef DEBUG_FIW
	debug_printf("Decoded FIW: Traffic=%d, Repeat=%d, Frame=%d, cycle=%d\n", frame->fiw.traffic,
				 frame->fiw.repeat, frame->fiw.frame, frame->fiw.cycle);
#endif

	return next_state;
}
