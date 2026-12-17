#include "flex_decoder.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#ifdef DEBUG
#include <stdio.h>
#define debug_printf printf
#else
#define debug_printf(...)
#endif

/*********************
 * Sync & Conditioning *
 *********************/
/// Correlates an array of received samples with the inverted Sync C sequence (C-bar)
int flex_invc_correlator(const int16_t* p)
{
	int acc = 0;
	int x = *p++;

	acc -= x;
	x *= 2;
	acc -= x;
	x = *p++;
	acc -= x;
	x = *p++;
	acc -= x;
	x *= 2;
	acc -= x;
	x = *p++;
	acc += x;
	x *= 2;
	acc += x;
	x = *p++;
	acc -= x;
	x = *p++;
	acc += x;
	x = *p++;
	acc += x;
	x *= 2;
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
		int16_t x = (int16_t)(uint16_t)((payload[counter] << 8) | payload[counter + 1]);
		x >>= 2;
		memcpy(&decoded[counter], &x, sizeof(x));
		counter += 2;
	} while(--adjusted_length);
}

/// Finds the exact symbol timing by searching for the best correlation with the inverted
/// Sync C sequence
unsigned sync_4fsk_find_peak(const uint8_t* payload, size_t len)
{
	unsigned best_index = 0;
	int best_corr = 0;

	// 8 offsets of an 8-sample correlation
	assert(len >= (15 * sizeof(int16_t)));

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

/******
 * CSI *
 ******/

// CSI must be an array of len 4
void csi_compute(int16_t csi[4], const int16_t* p)
{
	// The estimates are accumulated at 16x scale, which needs more than 16 bits at large amplitudes
	int32_t acc[4];
	int32_t x, t;

	acc[0] = 0;
	acc[1] = 0;
	acc[2] = 0;
	acc[3] = 0;
	x = *p;
	// Tap 1 Factor -0.030206 (-0.030212 = -2^-1+2^-6+2^-10) [-1980]
	// Tap 2 Factor -0.072622 (-0.072266 = -1-2^-3-2^-5) [-4736]
	// Tap 3 Factor -0.134319 (-0.134766 = -2^1-2^-3-2^-5) [-8832]
	// Tap 4 Factor 0.260283 (0.259766 = 2^2+2^-3+2^-5) [17024]
	x *= 4;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x >>= 1;
	t = acc[1];
	t -= x;
	acc[1] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x >>= 2;
	t = acc[1];
	t -= x;
	acc[1] = t;
	t = acc[2];
	t -= x;
	acc[2] = t;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 2;
	t = acc[1];
	t -= x;
	acc[1] = t;
	t = acc[2];
	t -= x;
	acc[2] = t;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[0];
	t += x;
	acc[0] = t;
	x >>= 4;
	t = acc[0];
	t += x;
	acc[0] = t;
	x = *++p;
	// Tap 1 Factor -0.066838 (-0.066895 = -1-2^-4-2^-7) [-4384]
	// Tap 2 Factor -0.102185 (-0.101562 = -2^1+2^-1-2^-3) [-6656]
	// Tap 3 Factor 0.096401 (0.095703 = 2^1-2^-1+2^-5) [6272]
	// Tap 4 Factor 0.091902 (0.091797 = 2^1-2^-1-2^-5) [6016]
	x *= 2;
	t = acc[1];
	t -= x;
	acc[1] = t;
	t = acc[2];
	t += x;
	acc[2] = t;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	t = acc[2];
	t -= x;
	acc[2] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 2;
	t = acc[1];
	t -= x;
	acc[1] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x >>= 1;
	t = acc[2];
	t += x;
	acc[2] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 2;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x = *++p;
	// Tap 1 Factor -0.071979 (-0.072266 = -1-2^-3-2^-5) [-4736]
	// Tap 2 Factor 0.082262 (0.082031 = 1+2^-2+2^-4) [5376]
	// Tap 3 Factor -0.011568 (-0.011597 = -2^-2+2^-4+2^-9) [-760]
	// Tap 4 Factor 0.098972 (0.097656 = 2^1-2^-1+2^-4) [6400]
	x *= 2;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	t = acc[1];
	t += x;
	acc[1] = t;
	x >>= 1;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	t = acc[2];
	t += x;
	acc[2] = t;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x >>= 4;
	t = acc[2];
	t += x;
	acc[2] = t;
	x = *++p;
	// Tap 1 Factor 0.163239 (0.164062 = 2^1+2^-1+2^-3) [10752]
	// Tap 2 Factor -0.043702 (-0.042969 = -1+2^-2+2^-4) [-2816]
	// Tap 3 Factor -0.071979 (-0.072266 = -1-2^-3-2^-5) [-4736]
	// Tap 4 Factor 0.338046 (0.343750 = 2^3-2^1-2^-1) [22528]
	x *= 8;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 2;
	t = acc[0];
	t += x;
	acc[0] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 1;
	t = acc[1];
	t -= x;
	acc[1] = t;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x >>= 1;
	t = acc[0];
	t += x;
	acc[0] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	x >>= 1;
	t = acc[0];
	t += x;
	acc[0] = t;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	x >>= 1;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x = *++p;
	// Tap 1 Factor -0.065553 (-0.065430 = -1-2^-4+2^-6) [-4288]
	// Tap 2 Factor 0.039203 (0.039185 = 2^-1+2^-3+2^-9) [2568]
	// Tap 3 Factor 0.123393 (0.123291 = 2^1-2^-5+2^-8) [8080]
	// Tap 4 Factor 0.027635 (0.027588 = 2^-1-2^-4+2^-8) [1808]
	x *= 2;
	t = acc[2];
	t += x;
	acc[2] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 2;
	t = acc[1];
	t += x;
	acc[1] = t;
	x >>= 1;
	t = acc[0];
	t -= x;
	acc[0] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 1;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x >>= 1;
	t = acc[0];
	t += x;
	acc[0] = t;
	x >>= 2;
	t = acc[2];
	t += x;
	acc[2] = t;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	x = *++p;
	// Tap 1 Factor 0.071337 (0.071289 = 1+2^-3+2^-6) [4672]
	// Tap 2 Factor 0.097044 (0.097656 = 2^1-2^-1+2^-4) [6400]
	// Tap 3 Factor -0.001928 (-0.001923 = -2^-5+2^-11) [-126]
	// Tap 4 Factor 0.183162 (0.183594 = 2^2-1-2^-4) [12032]
	x *= 4;
	t = acc[3];
	t += x;
	acc[3] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	x >>= 1;
	t = acc[0];
	t += x;
	acc[0] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 1;
	t = acc[1];
	t -= x;
	acc[1] = t;
	x >>= 2;
	t = acc[0];
	t += x;
	acc[0] = t;
	x >>= 1;
	t = acc[1];
	t += x;
	acc[1] = t;
	t = acc[3];
	t -= x;
	acc[3] = t;
	x >>= 1;
	t = acc[2];
	t -= x;
	acc[2] = t;
	x >>= 1;
	t = acc[0];
	t += x;
	acc[0] = t;
	x >>= 5;
	t = acc[2];
	t += x;
	acc[2] = t;
	// Final Shift
	t = acc[0];
	t >>= 4;
	acc[0] = t;
	t = acc[1];
	t >>= 4;
	acc[1] = t;
	t = acc[2];
	t >>= 4;
	acc[2] = t;
	t = acc[3];
	t >>= 4;
	acc[3] = t;

	csi[0] = (int16_t)acc[0];
	csi[1] = (int16_t)acc[1];
	csi[2] = (int16_t)acc[2];
	csi[3] = (int16_t)acc[3];

	debug_printf("Calculated CSI: %d %d %d %d\n", csi[0], csi[1], csi[2], csi[3]);
}

bool csi_is_valid(const int16_t csi[4])
{
	// The main tap must be large enough for the forward coefficient (2^19 / csi[1]) to fit in
	// an int16_t
	if(csi[1] <= ((1 << 19) / INT16_MAX))
	{
		return false;
	}

	// The ISI taps must be smaller than the main tap
	if((abs(csi[0]) >= csi[1]) || (abs(csi[2]) >= csi[1]))
	{
		return false;
	}

	return true;
}

/******
 * DFE *
 ******/

/// Decision-directed DC offset tracking.
///
/// csi_compute() estimates the DC offset (csi[3]) once, from C-bar, and the caller subtracts
/// it from every sample. Any drift after sync (e.g., LO or AFC drift over a 1.875 s frame) is
/// not seen by that estimate. With tracking enabled, dfe_compute() also removes a residual
/// offset, which starts at 0 (i.e., at csi[3]) and is updated after every decision from the
/// error between the equalizer output and the ideal level of the decided symbol:
///
///     offset -= clamp(dp - ideal, -2^19, 2^19) >> DFE_DC_TRACKING_SHIFT
///
/// dp is scaled so that the inner levels sit at +/-2^19, so the loop gain does not depend on
/// the signal amplitude. The error is clamped to half the decision distance so a single
/// wrong (or wrapped) decision moves the estimate by at most 2^-SHIFT of the inner level.
/// The loop time constant is 2^SHIFT symbols. Enabled by FLEX_4FSK_DC_TRACKING (see
/// flex_decoder.h).
#ifndef DFE_DC_TRACKING_SHIFT
#define DFE_DC_TRACKING_SHIFT 6
#endif
#define DFE_DC_TRACKING_ERR_MAX ((int32_t)1 << 19)

void dfe_compute_coeff(dfe_t* dfe)
{
	// 64-bit intermediates: with ISI, the products below exceed 32 bits at typical amplitudes
	int64_t m00, m10, m11, v0, v1;

	// construct linear equation system to be solved
	m00 = dfe->csi[1] * (int64_t)dfe->csi[1];
	// add noise estimate (relative to tx deviation)
	m00 += m00 >> 3;
	m00 += dfe->csi[2] * (int64_t)dfe->csi[2];
	m11 = m00 + dfe->csi[0] * (int64_t)dfe->csi[0];
	m10 = dfe->csi[0] * (int64_t)dfe->csi[1] + dfe->csi[1] * (int64_t)dfe->csi[2];
	v0 = (int64_t)dfe->csi[1] * (1 << 19);
	v1 = (int64_t)dfe->csi[0] * (1 << 19);

	// zero out m01
	{
		int64_t x = (m10 * 4096) / m11;
		m00 -= (m10 * x) >> 12;
		v0 -= (v1 * x) >> 12;
	}
	// compute dfe_f[0] and dfe_b[1], and back substitute into lower eq
	dfe->dfe_f[0] = (int16_t)(v0 / m00);
	v1 -= dfe->dfe_f[0] * m10;
	dfe->dfe_b[1] = dfe->dfe_f[0] * (int32_t)dfe->csi[0];

	// compute dfe_f[1]
	dfe->dfe_f[1] = (int16_t)(v1 / m11);

	// compute bias and scale
	{
		int32_t x = dfe->csi[1] * (int32_t)dfe->dfe_f[0] + dfe->csi[0] * (int32_t)dfe->dfe_f[1];
		if(x == 0)
		{
			x = 1;
		}
		x = (int32_t)((1L << (19 + 8)) / x);
		dfe->dfe_f[0] = (int16_t)((dfe->dfe_f[0] * x) >> 8);
		dfe->dfe_f[1] = (int16_t)((dfe->dfe_f[1] * x) >> 8);
		dfe->dfe_b[1] = (dfe->dfe_b[1] * x) >> 8;
	}

	// complete dfe->dfe_b table
	dfe->dfe_b[0] = 3 * dfe->dfe_b[1];
	dfe->dfe_b[2] = -dfe->dfe_b[0];
	dfe->dfe_b[3] = -dfe->dfe_b[1];

	dfe->offset = 0;
}

void dfe_compute(dfe_t* dfe, int16_t sample)
{
	uint8_t dec;
	int32_t dp = dfe->dfe_b[dfe->shift_reg & 3];
#if FLEX_4FSK_DC_TRACKING
	dp += dfe->offset;
#endif
	dp += dfe->sample * (int32_t)dfe->dfe_f[0];
	dfe->sample = sample;
	dp += dfe->sample * (int32_t)dfe->dfe_f[1];
	// Saturate before truncating to 8 bits so large samples can't wrap to the opposite level
	{
		int32_t level = dp >> 16;
		if(level < -32)
		{
			level = -32;
		}
		else if(level > 95)
		{
			level = 95;
		}
		dec = (uint8_t)level;
	}
	dfe->shift_reg <<= 2;
	dec += 0x20;
	if(dec & 0x80)
		dec = 0;
	dec >>= 4;
	if(dec & 0xfc)
		dec = 3;
#if FLEX_4FSK_DC_TRACKING
	{
		// Ideal levels for dec = 0..3 are -3, -1, +1, +3 (x 2^19)
		int32_t err = dp - ((int32_t)dec * 2 - 3) * ((int32_t)1 << 19);
		if(err > DFE_DC_TRACKING_ERR_MAX)
			err = DFE_DC_TRACKING_ERR_MAX;
		else if(err < -DFE_DC_TRACKING_ERR_MAX)
			err = -DFE_DC_TRACKING_ERR_MAX;
		dfe->offset -= err >> DFE_DC_TRACKING_SHIFT;
	}
#endif
	dec ^= (dec >> 1);
	dfe->shift_reg |= dec;
	++dfe->count;
}

// for CSI [ 30 300 30 ]
// f*2^13 = [ 27.5183 -2.1158 ]
// b*2^13 = 825.55
// f*2^19 = [ 1761.17 -135.41 ]
// b*2^19 = 52835.0
