#include "ps2_world_lazy.h"
/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// d_scan.c
//
// Portable C scan-level rasterization code, all pixel depths.

#include "quakedef.h"
#include "r_local.h"
#include "d_local.h"
#ifdef PS2_GS_WARP
#include "ps2_warp.h"
#endif
#ifdef PS2_WORLD_DEPTH_PROFILE
#include "ps2_frame_profile.h"
#endif

unsigned char	*r_turb_pbase, *r_turb_pdest;
fixed16_t		r_turb_s, r_turb_t, r_turb_sstep, r_turb_tstep;
int				*r_turb_turb;
int				r_turb_spancount;

void D_DrawTurbulent8Span (void);

#ifdef PS2_GS_WARP_NATIVE
void D_FinishNativeWarp(int native)
{
	const vrect_t *source = &r_refdef.vrect;
	byte *pixels = PS2_GS_WarpBuffer();
	const int *sine = intsintable + ((int)(cl.time * SPEED) & (CYCLE - 1));
	if (!PS2_GS_WarpQueue(scr_vrect.x, scr_vrect.y, scr_vrect.width, scr_vrect.height,
		source->x, source->y, source->width, source->height, sine, AMP2 * 2))
		Sys_Error("Underwater view exceeded the GS warp bounds");
	if (native)
		PS2_GS_WarpUseNativeScene();
	else
		for (int y = source->y; y < source->y + source->height; ++y)
			memcpy(pixels + y * WARP_WIDTH + source->x,
				vid.buffer + y * vid.rowbytes + source->x, source->width);
	for (int y = 0; y < scr_vrect.height; ++y)
		memset(vid.buffer + (scr_vrect.y + y) * vid.rowbytes + scr_vrect.x,
			255, scr_vrect.width);
}
#endif

/*
=============
D_WarpScreen

// this performs a slight compression of the screen at the same time as
// the sine warp, to keep the edges from wrapping
=============
*/
void D_WarpScreen (void)
{
	int		w, h;
	int		u,v;
	byte	*dest;
	int		*turb;
	int		*col;
	byte	**row;
	byte	*rowptr[MAXHEIGHT+(AMP2*2)];
	int		column[MAXWIDTH+(AMP2*2)];
	float	wratio, hratio;

	w = r_refdef.vrect.width;
	h = r_refdef.vrect.height;
	turb = intsintable + ((int)(cl.time*SPEED)&(CYCLE-1));
#ifdef PS2_GS_WARP
	if (d_viewbuffer == PS2_GS_WarpBuffer() && screenwidth == WARP_WIDTH &&
		PS2_GS_WarpQueue(scr_vrect.x, scr_vrect.y, scr_vrect.width, scr_vrect.height,
			r_refdef.vrect.x, r_refdef.vrect.y, w, h, turb, AMP2 * 2))
	{
		/* Preserve the 2D screen writers that run after the warp stage. */
		for (v = 0; v < scr_vrect.height; ++v)
			memset(vid.buffer + (scr_vrect.y + v) * vid.rowbytes + scr_vrect.x,
				255, scr_vrect.width);
		return;
	}
#endif

	wratio = w / (float)scr_vrect.width;
	hratio = h / (float)scr_vrect.height;

	for (v=0 ; v<scr_vrect.height+AMP2*2 ; v++)
	{
		rowptr[v] = d_viewbuffer + (r_refdef.vrect.y * screenwidth) +
				 (screenwidth * (int)((float)v * hratio * h / (h + AMP2 * 2)));
	}

	for (u=0 ; u<scr_vrect.width+AMP2*2 ; u++)
	{
		column[u] = r_refdef.vrect.x +
				(int)((float)u * wratio * w / (w + AMP2 * 2));
	}

	dest = vid.buffer + scr_vrect.y * vid.rowbytes + scr_vrect.x;

	for (v=0 ; v<scr_vrect.height ; v++, dest += vid.rowbytes)
	{
		col = &column[turb[v]];
		row = &rowptr[v];

		for (u=0 ; u<scr_vrect.width ; u+=4)
		{
			dest[u+0] = row[turb[u+0]][col[u+0]];
			dest[u+1] = row[turb[u+1]][col[u+1]];
			dest[u+2] = row[turb[u+2]][col[u+2]];
			dest[u+3] = row[turb[u+3]][col[u+3]];
		}
	}
}


#if	!id386

#ifndef PS2_SPAN_BLOCK
#define PS2_SPAN_BLOCK 16
#endif

#if PS2_SPAN_BLOCK == 16
#define PS2_SPAN_SHIFT 4
#elif PS2_SPAN_BLOCK == 8
#define PS2_SPAN_SHIFT 3
#else
#error Unsupported PS2_SPAN_BLOCK value
#endif

/*
=============
D_DrawTurbulent8Span
=============
*/
void D_DrawTurbulent8Span (void)
{
	int		sturb, tturb;

	do
	{
		sturb = ((r_turb_s + r_turb_turb[(r_turb_t>>16)&(CYCLE-1)])>>16)&63;
		tturb = ((r_turb_t + r_turb_turb[(r_turb_s>>16)&(CYCLE-1)])>>16)&63;
		*r_turb_pdest++ = *(r_turb_pbase + (tturb<<6) + sturb);
		r_turb_s += r_turb_sstep;
		r_turb_t += r_turb_tstep;
	} while (--r_turb_spancount > 0);
}

#endif	// !id386


/*
=============
Turbulent8
=============
*/
void Turbulent8 (espan_t *pspan)
{
	int				count;
	fixed16_t		snext, tnext;
	float			sdivz, tdivz, zi, z, du, dv, spancountminus1;
	float			sdivz16stepu, tdivz16stepu, zi16stepu;
	
	r_turb_turb = sintable + ((int)(cl.time*SPEED)&(CYCLE-1));

	r_turb_sstep = 0;	// keep compiler happy
	r_turb_tstep = 0;	// ditto

	r_turb_pbase = (unsigned char *)cacheblock;

	sdivz16stepu = d_sdivzstepu * 16;
	tdivz16stepu = d_tdivzstepu * 16;
	zi16stepu = d_zistepu * 16;

	do
	{
		r_turb_pdest = (unsigned char *)((byte *)d_viewbuffer +
				(screenwidth * pspan->v) + pspan->u);

		count = pspan->count;

	// calculate the initial s/z, t/z, 1/z, s, and t and clamp
		du = (float)pspan->u;
		dv = (float)pspan->v;

		sdivz = d_sdivzorigin + dv*d_sdivzstepv + du*d_sdivzstepu;
		tdivz = d_tdivzorigin + dv*d_tdivzstepv + du*d_tdivzstepu;
		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
		z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

		r_turb_s = (int)(sdivz * z) + sadjust;
		if (r_turb_s > bbextents)
			r_turb_s = bbextents;
		else if (r_turb_s < 0)
			r_turb_s = 0;

		r_turb_t = (int)(tdivz * z) + tadjust;
		if (r_turb_t > bbextentt)
			r_turb_t = bbextentt;
		else if (r_turb_t < 0)
			r_turb_t = 0;

		do
		{
		// calculate s and t at the far end of the span
			if (count >= 16)
				r_turb_spancount = 16;
			else
				r_turb_spancount = count;

			count -= r_turb_spancount;

			if (count)
			{
			// calculate s/z, t/z, zi->fixed s and t at far end of span,
			// calculate s and t steps across span by shifting
				sdivz += sdivz16stepu;
				tdivz += tdivz16stepu;
				zi += zi16stepu;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < 16)
					snext = 16;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < 16)
					tnext = 16;	// guard against round-off error on <0 steps

				r_turb_sstep = (snext - r_turb_s) >> 4;
				r_turb_tstep = (tnext - r_turb_t) >> 4;
			}
			else
			{
			// calculate s/z, t/z, zi->fixed s and t at last pixel in span (so
			// can't step off polygon), clamp, calculate s and t steps across
			// span by division, biasing steps low so we don't run off the
			// texture
				spancountminus1 = (float)(r_turb_spancount - 1);
				sdivz += d_sdivzstepu * spancountminus1;
				tdivz += d_tdivzstepu * spancountminus1;
				zi += d_zistepu * spancountminus1;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point
				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < 16)
					snext = 16;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < 16)
					tnext = 16;	// guard against round-off error on <0 steps

				if (r_turb_spancount > 1)
				{
					r_turb_sstep = (snext - r_turb_s) / (r_turb_spancount - 1);
					r_turb_tstep = (tnext - r_turb_t) / (r_turb_spancount - 1);
				}
			}

			r_turb_s = r_turb_s & ((CYCLE<<16)-1);
			r_turb_t = r_turb_t & ((CYCLE<<16)-1);

			D_DrawTurbulent8Span ();

			r_turb_s = snext;
			r_turb_t = tnext;

		} while (count > 0);

	} while ((pspan = pspan->pnext) != NULL);
}


#if	!id386

/*
=============
D_DrawSpans8
=============
*/
void D_DrawSpans8 (espan_t *pspan)
{
	int				count, spancount;
	unsigned char	*pbase, *pdest;
	fixed16_t		s, t, snext, tnext, sstep, tstep;
	float			sdivz, tdivz, zi, z, du, dv, spancountminus1;
	float			sdivzblockstepu, tdivzblockstepu, ziblockstepu;

#ifdef PS2_GS_LAZY_SKIP_PROJECT
	int pending_coordinates = 0;
#endif
	sstep = 0;	// keep compiler happy
	tstep = 0;	// ditto

	pbase = (unsigned char *)cacheblock;

	sdivzblockstepu = d_sdivzstepu * PS2_SPAN_BLOCK;
	tdivzblockstepu = d_tdivzstepu * PS2_SPAN_BLOCK;
	ziblockstepu = d_zistepu * PS2_SPAN_BLOCK;

	do
	{
		pdest = (unsigned char *)((byte *)d_viewbuffer +
				(screenwidth * pspan->v) + pspan->u);

		count = pspan->count;
#ifdef PS2_GS_LAZY_SKIP_PROJECT
		pending_coordinates = 0;
#endif

	// calculate the initial s/z, t/z, 1/z, s, and t and clamp
		du = (float)pspan->u;
		dv = (float)pspan->v;

		sdivz = d_sdivzorigin + dv*d_sdivzstepv + du*d_sdivzstepu;
		tdivz = d_tdivzorigin + dv*d_tdivzstepv + du*d_tdivzstepu;
		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
		z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

		s = (int)(sdivz * z) + sadjust;
		if (s > bbextents)
			s = bbextents;
		else if (s < 0)
			s = 0;

		t = (int)(tdivz * z) + tadjust;
		if (t > bbextentt)
			t = bbextentt;
		else if (t < 0)
			t = 0;

		do
		{
		// calculate s and t at the far end of the span
			if (count >= PS2_SPAN_BLOCK)
				spancount = PS2_SPAN_BLOCK;
			else
				spancount = count;

			count -= spancount;
#ifdef PS2_GS_LAZY_SKIP_PROJECT
			if (PS2_LazyBlock(pdest - (unsigned char *)d_viewbuffer, spancount))
			{
				/* Preserve each original floating-point addition: multiplying by
				 * the number of skipped blocks would change boundary rounding. */
				if (count)
				{
					sdivz += sdivzblockstepu;
					tdivz += tdivzblockstepu;
					zi += ziblockstepu;
				}
				pdest += spancount;
				pending_coordinates = 1;
				continue;
			}
			if (pending_coordinates)
			{
				/* Reconstruct the preceding block's endpoint exactly, including
				 * its minimum clamp (different from the initial span clamp). */
				z = (float)0x10000 / zi;
				s = (int)(sdivz * z) + sadjust;
				if (s > bbextents) s = bbextents;
				else if (s < PS2_SPAN_BLOCK) s = PS2_SPAN_BLOCK;
				t = (int)(tdivz * z) + tadjust;
				if (t > bbextentt) t = bbextentt;
				else if (t < PS2_SPAN_BLOCK) t = PS2_SPAN_BLOCK;
				pending_coordinates = 0;
			}
#endif

			if (count)
			{
			// calculate s/z, t/z, zi->fixed s and t at far end of span,
			// calculate s and t steps across span by shifting
				sdivz += sdivzblockstepu;
				tdivz += tdivzblockstepu;
				zi += ziblockstepu;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < PS2_SPAN_BLOCK)
					snext = PS2_SPAN_BLOCK;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < PS2_SPAN_BLOCK)
					tnext = PS2_SPAN_BLOCK;	// guard against round-off error on <0 steps

				sstep = (snext - s) >> PS2_SPAN_SHIFT;
				tstep = (tnext - t) >> PS2_SPAN_SHIFT;
			}
			else
			{
			// calculate s/z, t/z, zi->fixed s and t at last pixel in span (so
			// can't step off polygon), clamp, calculate s and t steps across
			// span by division, biasing steps low so we don't run off the
			// texture
				spancountminus1 = (float)(spancount - 1);
				sdivz += d_sdivzstepu * spancountminus1;
				tdivz += d_tdivzstepu * spancountminus1;
				zi += d_zistepu * spancountminus1;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point
				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < PS2_SPAN_BLOCK)
					snext = PS2_SPAN_BLOCK;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < PS2_SPAN_BLOCK)
					tnext = PS2_SPAN_BLOCK;	// guard against round-off error on <0 steps

				if (spancount > 1)
				{
					sstep = (snext - s) / (spancount - 1);
					tstep = (tnext - t) / (spancount - 1);
				}
			}

#if defined(PS2_GS_WORLD_LAZY_COLOR) && !defined(PS2_GS_LAZY_SKIP_PROJECT)
            if (PS2_LazyBlock(pdest - (unsigned char *)d_viewbuffer, spancount))
                pdest += spancount;
            else
#endif

#if defined(PS2_GS_LAZY_EDGE4) && !defined(PS2_GS_LAZY_FULL_ONLY)
			if (ps2_lazy_raster)
			{
				unsigned bits = PS2_LazyBits(pdest - (unsigned char *)d_viewbuffer, spancount);
				while (bits)
				{
					int lead = __builtin_ctz(bits);
					int skip;
					bits >>= lead;
					spancount -= lead;
					while (lead-- > 0)
					{
						*pdest++ = *(pbase + (s >> 16) + (t >> 16) * cachewidth);
						s += sstep; t += tstep;
					}
					skip = __builtin_ctz(~bits);
					/* At most 16 bits are set, so ctz never receives zero. */
					pdest += skip; s += sstep * skip; t += tstep * skip;
					spancount -= skip; bits >>= skip;
#ifdef PS2_LAZY_PROFILE
					ps2_lp_count[LP_PIXELS] += skip;
#endif
				}
			}
			if (spancount > 0)
#endif
			do
			{
				*pdest++ = *(pbase + (s >> 16) + (t >> 16) * cachewidth);
				s += sstep;
				t += tstep;
			} while (--spancount > 0);

			s = snext;
			t = tnext;

		} while (count > 0);

	} while ((pspan = pspan->pnext) != NULL);
}

#endif


#if	!id386

/*
=============
D_DrawZSpans
=============
*/
#ifdef PS2_WORLD_DEPTH_DEFER
#ifndef PS2_DEPTH_JOURNAL_CAPACITY
#define PS2_DEPTH_JOURNAL_CAPACITY 8192
#endif
typedef struct {
	unsigned short u, v, count, pad;
	float zu, zv, zo;
} depth_journal_span_t;
static depth_journal_span_t depth_journal[PS2_DEPTH_JOURNAL_CAPACITY];
static int depth_journal_count, depth_journal_active;
int ps2_depth_defer_status; /* 0 off, 1 pending, 2 discarded, 3 replayed, 4 full */

void D_PS2_DepthBegin(int enabled)
{
	depth_journal_count = 0;
	depth_journal_active = enabled;
	ps2_depth_defer_status = enabled ? 1 : 0;
}

void D_PS2_DepthResolve(int accepted)
{
	int i;
	float zu = d_zistepu, zv = d_zistepv, zo = d_ziorigin;
	if (!depth_journal_active) return;
	depth_journal_active = 0;
	if (!accepted)
	{
		for (i = 0; i < depth_journal_count; ++i)
		{
			depth_journal_span_t *r = &depth_journal[i];
			espan_t span;
			span.u = r->u; span.v = r->v; span.count = r->count; span.pnext = NULL;
			d_zistepu = r->zu; d_zistepv = r->zv; d_ziorigin = r->zo;
			D_DrawZSpans(&span);
		}
	}
	d_zistepu = zu; d_zistepv = zv; d_ziorigin = zo;
	depth_journal_count = 0;
	ps2_depth_defer_status = accepted ? 2 : 3;
}

static int D_PS2_DepthQueue(espan_t **remaining)
{
	espan_t *span;
	for (span = *remaining; span; span = span->pnext)
	{
		depth_journal_span_t *r;
		if (depth_journal_count >= PS2_DEPTH_JOURNAL_CAPACITY ||
			span->u < 0 || span->u > 65535 || span->v < 0 || span->v > 65535 ||
			span->count <= 0 || span->count > 65535)
		{
			/* Earlier entries may include a prefix of this very list. Restore
			 * them once, then raster only its uncopied suffix with original planes. */
			D_PS2_DepthResolve(0);
			ps2_depth_defer_status = 4;
			*remaining = span;
			return 0;
		}
		r = &depth_journal[depth_journal_count++];
		r->u = span->u; r->v = span->v; r->count = span->count;
		r->zu = d_zistepu; r->zv = d_zistepv; r->zo = d_ziorigin;
	}
	return 1;
}
#endif

void D_DrawZSpans (espan_t *pspan)
{
	#ifdef PS2_WORLD_DEPTH_DEFER
	if (depth_journal_active && D_PS2_DepthQueue(&pspan)) return;
	#endif
	#ifdef PS2_WORLD_DEPTH_PROFILE
	ps2_depth_current[0]++;
	#endif
	int				count, doublecount, izistep;
	int				izi;
	short			*pdest;
	unsigned		ltemp;
	/*
	 * All depth gradients are floats and the destination is a 16-bit Z value.
	 * Keeping this temporary as double only adds software-emulated FP64 work on
	 * the R5900 without preserving any useful source precision.
	 */
	float			zi;
	float			du, dv;

// FIXME: check for clamping/range problems
// we count on FP exceptions being turned off to avoid range problems
	izistep = (int)(d_zistepu * 0x8000 * 0x10000);

	do
	{
		pdest = d_pzbuffer + (d_zwidth * pspan->v) + pspan->u;

		count = pspan->count;
		#ifdef PS2_WORLD_DEPTH_PROFILE
		ps2_depth_current[1]++;
		ps2_depth_current[2] += count;
		#endif

	// calculate the initial 1/z
		du = (float)pspan->u;
		dv = (float)pspan->v;

		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
	// we count on FP exceptions being turned off to avoid range problems
		izi = (int)(zi * 0x8000 * 0x10000);

		if ((long)pdest & 0x02)
		{
			*pdest++ = (short)(izi >> 16);
			izi += izistep;
			count--;
		}

		if ((doublecount = count >> 1) > 0)
		{
			do
			{
				ltemp = izi >> 16;
				izi += izistep;
				ltemp |= izi & 0xFFFF0000;
				izi += izistep;
				*(int *)pdest = ltemp;
				pdest += 2;
			} while (--doublecount > 0);
		}

		if (count & 1)
			*pdest = (short)(izi >> 16);

	} while ((pspan = pspan->pnext) != NULL);
}

#endif

