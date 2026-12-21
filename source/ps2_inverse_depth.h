#ifndef PS2_INVERSE_DEPTH_H
#define PS2_INVERSE_DEPTH_H
/* Positive normal depth after near clipping. Divide 2^47 by its 24-bit
 * significand in base 256 so the EE needs only 32-bit unsigned divisions.
 * Round once to binary32. Exact halves are impossible for this numerator.
 * A power of two carries into the next exponent automatically. */
static inline float PS2_InverseDepth(float z)
{
    union { float f; unsigned u; } bits = { z };
    unsigned exponent = bits.u >> 23;
    unsigned m = (bits.u & 0x7fffffu) | 0x800000u;
    unsigned n = 1u << 31;
    unsigned q = n / m;
    n = (n % m) << 8;
    q = (q << 8) | (n / m);
    n = (n % m) << 8;
    q = (q << 8) | (n / m);
    q += (n % m) * 2 >= m;
    bits.u = ((252u - exponent) << 23) + q;
    return bits.f;
}

#endif
