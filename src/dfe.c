#include "flex_decoder.h"

#undef DFE_DCOFFSET
#define DFE_DCOFFSET_SHIFT 7

void dfe_compute_coeff(dfe_t* dfe)
{
    int32_t m00, m10, m11, v0, v1;

    // construct linear equation system to be solved
    m00 = dfe->csi[1] * (int32_t)dfe->csi[1];
    // add noise estimate (relative to tx deviation)
    m00 += m00 >> 3;
    m00 += dfe->csi[2] * (int32_t)dfe->csi[2];
    m11 = m00 + dfe->csi[0] * (int32_t)dfe->csi[0];
    m10 = dfe->csi[0] * (int32_t)dfe->csi[1] + dfe->csi[1] * (int32_t)dfe->csi[2];
    v0 = (int32_t)dfe->csi[1] << 19;
    v1 = (int32_t)dfe->csi[0] << 19;

    // zero out m01
    {
        int32_t x = (m10 << 12) / m11;
        m00 -= (m10 * x) >> 12;
        v0 -= (v1 * x) >> 12;
    }
    // compute dfe_f[0] and dfe_b[1], and back substitute into lower eq
    dfe->dfe_f[0] = v0 / m00;
    v1 -= dfe->dfe_f[0] * m10;
    dfe->dfe_b[1] = dfe->dfe_f[0] * (int32_t)dfe->csi[0];

    // compute dfe_f[1]
    dfe->dfe_f[1] = v1 / m11;

    // compute bias and scale
    {
        int32_t x = dfe->csi[1] * (int32_t)dfe->dfe_f[0] + dfe->csi[0] * (int32_t)dfe->dfe_f[1];
        m10 = x;
        x = (1L << (19+8)) / x;
        dfe->dfe_f[0] = (dfe->dfe_f[0] * x) >> 8;
        dfe->dfe_f[1] = (dfe->dfe_f[1] * x) >> 8;
        dfe->dfe_b[1] = (dfe->dfe_b[1] * x) >> 8;
    }

    // complete dfe->dfe_b table
    dfe->dfe_b[0] = (dfe->dfe_b[1] << 1) + dfe->dfe_b[1];
    dfe->dfe_b[2] = -dfe->dfe_b[0];
    dfe->dfe_b[3] = -dfe->dfe_b[1];

    dfe->offset = 0;
}

void dfe_compute(dfe_t* dfe, int16_t sample)
{
    uint8_t dec;
    int32_t dp = dfe->dfe_b[dfe->shift_reg & 3];
#if defined(DFE_DCOFFSET)
    dp += ((int32_t)dfe->offset) << 8;
#endif
    dp += dfe->sample * (int32_t)dfe->dfe_f[0];
    dfe->sample = sample;
    dp += dfe->sample * (int32_t)dfe->dfe_f[1];
    dec = dp >> 16;
    {
        int16_t x = dfe->offset + (dp >> 8);
        x >>= DFE_DCOFFSET_SHIFT;
        x = dfe->offset - x;
        dfe->offset = x;
    }
    dfe->shift_reg <<= 2;
    dec += 0x20;
    if (dec & 0x80)
        dec = 0;
    dec >>= 4;
    if (dec & 0xfc)
        dec = 3;
    dec ^= (dec >> 1);
    dfe->shift_reg |= dec;
    ++dfe->count;
}


// for CSI [ 30 300 30 ]
// f*2^13 = [ 27.5183 -2.1158 ]
// b*2^13 = 825.55
// f*2^19 = [ 1761.17 -135.41 ]
// b*2^19 = 52835.0
