#ifndef PS2_WORLD_LAZY_H
#define PS2_WORLD_LAZY_H
#ifdef PS2_LAZY_PROFILE
enum { LP_QUEUE, LP_RASTER, LP_REPLAY, LP_TRIED, LP_QUEUED, LP_CAPACITY,
LP_BLOCKS, LP_SKIPPED, LP_PIXELS, LP_FALLBACK,
#ifdef PS2_LAZY_REJECT_PROFILE
LP_UNSUPPORTED, LP_NARROW, LP_NEIGHBOURS, LP_SPANS, LP_SAVED_SPANS,
#endif
#ifdef PS2_GS_LAZY_VALUE_FILTER
LP_VALUE,
#endif
LP_BUCKETS };
extern double ps2_lp_time[3], ps2_lp_sum[LP_BUCKETS];
extern unsigned ps2_lp_count[LP_BUCKETS];
#endif
#ifdef PS2_GS_WORLD_LAZY_COLOR
#define PS2_LAZY_PIXELS (640 * 256)
extern unsigned char ps2_lazy_mask[PS2_LAZY_PIXELS / 8];
extern int ps2_lazy_raster, ps2_lazy_active;
void D_PS2_LazyBegin(void);
void D_PS2_LazyResolve(void);
static inline void PS2_LazyForeground(int offset)
{
	if (ps2_lazy_active && (unsigned)offset < PS2_LAZY_PIXELS)
		ps2_lazy_mask[offset >> 3] &= ~(1u << (offset & 7));
}
#ifdef PS2_GS_LAZY_EDGE4
static inline unsigned PS2_LazyBits(int offset, int count)
{
	const unsigned char *p = ps2_lazy_mask + (offset >> 3);
	unsigned bits = p[0];
	int shift = offset & 7;
	if (shift + count > 8) bits |= (unsigned)p[1] << 8;
	if (shift + count > 16) bits |= (unsigned)p[2] << 16;
	return (bits >> shift) & ((1u << count) - 1);
}
#endif
static inline int PS2_LazyBlock(int offset, int count)
{
	if (!ps2_lazy_raster) return 0;
#ifdef PS2_LAZY_PROFILE
	int pixels = count;
	ps2_lp_count[LP_BLOCKS]++;
#endif
#ifdef PS2_GS_LAZY_BLOCK16
	if (count == 16)
	{
		const unsigned char *p = ps2_lazy_mask + (offset >> 3);
		unsigned shift = offset & 7;
		unsigned bits = (unsigned)p[0] | ((unsigned)p[1] << 8);
		/* A shifted 16-pixel range touches three bytes; an aligned range
		 * touches only two, including at the very end of the mask. Byte
		 * loads avoid alignment and aliasing assumptions on EE. */
		if (shift) bits |= (unsigned)p[2] << 16;
		if (((bits >> shift) & 0xffffu) != 0xffffu) return 0;
	}
	else
#endif
	while (count > 0)
	{
		int n = 8 - (offset & 7);
		unsigned mask;
		if (n > count) n = count;
		mask = ((1u << n) - 1) << (offset & 7);
		if ((ps2_lazy_mask[offset >> 3] & mask) != mask) return 0;
		offset += n; count -= n;
	}
#ifdef PS2_LAZY_PROFILE
	ps2_lp_count[LP_SKIPPED]++;
	ps2_lp_count[LP_PIXELS] += pixels;
#endif
	return 1;
}
#else
#define PS2_LazyForeground(offset) ((void)0)
#endif
#endif
