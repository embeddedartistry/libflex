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

/******************
 * Implementations *
 ******************/

/// Correlates an array of received samples with the inverted Sync C sequence (C-bar)
int flex_invc_correlator(const int16_t* p)
{
	int16_t acc = 0;
	int16_t x = *p++;

	acc -= x;
	x <<= 1;
	acc -= x;
	x = *p++;
	acc -= x;
	x = *p++;
	acc -= x;
	x <<= 1;
	acc -= x;
	x = *p++;
	acc += x;
	x <<= 1;
	acc += x;
	x = *p++;
	acc -= x;
	x = *p++;
	acc += x;
	x = *p++;
	acc += x;
	x <<= 1;
	acc += x;
	x = *p;
	acc += x;

	return acc;
}

/// Conditions the samples read from the AX5043 FIFO
/// Swaps bytes, scales the sample to avoid data path overflows in the following computations
void condition_data_4fsk(uint8_t* payload, size_t len, uint8_t* decoded)
{
	unsigned counter = 0;
	unsigned adjusted_length = len >> 1;

	assert(!(len & 1)); // Only even inputs!

	do
	{
		int16_t x = payload[counter];
		x <<= 8;
		x |= payload[counter + 1];
		x >>= 2;
		*((int16_t*)(&decoded[counter])) = x;
		counter += 2;
	} while(--adjusted_length);
}

/// Finds the exact symbol timing by searching for the best correlation with the inverted
/// Sync C sequence
unsigned sync_4fsk_find_peak(const uint8_t* payload, size_t len)
{
	unsigned best_index = 0;
	int best_corr = 0;

	assert(len >= 16);

	for(int i = 0; i < 8; i++)
	{
		int corr = flex_invc_correlator((int16_t*)(&payload[i * 2]));
		// debug_printf("Calculated corr: %d, index: %d\n", corr, i * 2);
		if(corr > best_corr)
		{
			best_corr = corr;
			best_index = i;
		}
	}

	return best_index; // TODO: check this in the math later - should we return best_index * 2 to
					   // make things easier?
}
