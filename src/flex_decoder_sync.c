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

/***************
 * Declarations *
 ***************/

static const uint16_t sync_a1_inverse[FLEX_MODE_MAX] = {
	(uint16_t)~FLEX_SYNC_A11, (uint16_t)~FLEX_SYNC_A12,		(uint16_t)~FLEX_SYNC_A13,
	(uint16_t)~FLEX_SYNC_A14, (uint16_t)~FLEX_SYNC_ARESYNC,
};

/******************
 * Implementations *
 ******************/

flex_state_t check_sync_a1(flex_payload_t* flex_payload, uint16_t value)
{
	flex_state_t next_state = FLEX_STATE_WAIT_FOR_RX;
	flex_mode_t mode;

	uint16_t value_swapped = SWAP_ENDIAN_16(value);

	for(mode = FLEX_MODE_2FSK_1600BPS; mode < FLEX_MODE_MAX; mode++)
	{
		if(count_set_bits(value_swapped ^ sync_a1_inverse[mode]) < 4)
		{
			break;
		}
	}

	switch(mode)
	{
		case FLEX_MODE_2FSK_1600BPS:
			debug_printf("Mode identified: 2FSK, 1600bps\n");
			flex_payload->mode = FLEX_MODE_2FSK_1600BPS;
			next_state = FLEX_STATE_2FSK_PREPARE_RX_AT_1600_BPS;
			break;
		case FLEX_MODE_2FSK_3200BPS:
			debug_printf("Mode identified: 2FSK, 3200bps\n");
			flex_payload->mode = FLEX_MODE_2FSK_3200BPS;
			next_state = FLEX_STATE_2FSK_PREPARE_RX_AT_3200_BPS;
			break;
		case FLEX_MODE_4FSK_3200BPS:
			debug_printf("Mode identified: 4FSK, 3200bps\n");
			flex_payload->mode = FLEX_MODE_4FSK_3200BPS;
			next_state = FLEX_STATE_4FSK_PREPARE_RX_3200_BPS;
			break;
		case FLEX_MODE_4FSK_6400BPS:
			debug_printf("Mode identified: 4FSK, 6400bps\n");
			flex_payload->mode = FLEX_MODE_4FSK_6400BPS;
			next_state = FLEX_STATE_4FSK_PREPARE_RX_6400_BPS;
			break;
		case FLEX_MODE_RESYNC:
#ifdef DEBUG_RESYNC
			debug_printf("Resync message - returning to RX\n");
#endif
			next_state = FLEX_STATE_WAIT_FOR_RX;
			break;
		case FLEX_MODE_MAX:
		default:
			debug_printf("No valid sync match found for 0x%x\n", value_swapped);
			next_state = FLEX_STATE_WAIT_FOR_RX;
	};

	return next_state;
}
