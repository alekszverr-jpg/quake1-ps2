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
// d_part.c: software driver module for drawing particles

#include "quakedef.h"
#include "d_local.h"
#ifdef PS2_GS_PARTICLE_DEFER_RASTER
extern int r_particle_capture_only, r_particle_software_only;
#endif
#ifdef PS2_GS_PARTICLE_DIRECT
#include "ps2_gs_texture.h"
#endif


/*
==============
D_EndParticles
==============
*/
void D_EndParticles (void)
{
// not used by software driver
}


/*
==============
D_StartParticles
==============
*/
void D_StartParticles (void)
{
// not used by software driver
}


#if	!id386

/*
==============
D_DrawParticle
==============
*/
#ifdef PS2_A314P
#include "ps2_inverse_depth.h"

/* Match trunc((double)x + 0.5) even one float below a half pixel. */
static inline int ParticlePixel(float x)
{
    int i = (int)x;
    if (x < 0.0f)
        return i + (i < 0 && (float)i - x < 0.5f);
    return i + (x - (float)i >= 0.5f);
}
#endif

void D_DrawParticle (particle_t *pparticle)
{
	vec3_t	local, transformed;
	float	zi;
	byte	*pdest;
	short	*pz;
	int		i, izi, pix, count, u, v;

// transform point
	VectorSubtract (pparticle->org, r_origin, local);

	transformed[0] = DotProduct(local, r_pright);
	transformed[1] = DotProduct(local, r_pup);
	transformed[2] = DotProduct(local, r_ppn);		

	if (transformed[2] < PARTICLE_Z_CLIP)
		return;

// project the point
// FIXME: preadjust xcenter and ycenter
#ifdef PS2_A314P
	zi = PS2_InverseDepth(transformed[2]);
	u = ParticlePixel(xcenter + zi * transformed[0]);
	v = ParticlePixel(ycenter - zi * transformed[1]);
#else
	zi = 1.0 / transformed[2];
	u = (int)(xcenter + zi * transformed[0] + 0.5);
	v = (int)(ycenter - zi * transformed[1] + 0.5);
#endif

	if ((v > d_vrectbottom_particle) || 
		(u > d_vrectright_particle) ||
		(v < d_vrecty) ||
		(u < d_vrectx))
	{
		return;
	}

	pz = d_pzbuffer + (d_zwidth * v) + u;
	pdest = d_viewbuffer + d_scantable[v] + u;
	izi = (int)(zi * 0x8000);

	pix = izi >> d_pix_shift;

	if (pix < d_pix_min)
		pix = d_pix_min;
	else if (pix > d_pix_max)
		pix = d_pix_max;

#ifdef PS2_GS_PARTICLE_DIRECT
	#ifdef PS2_GS_PARTICLE_DEFER_RASTER
	if (r_particle_capture_only)
	{
		/* Capture every projected rectangle; shared GS depth owns per-pixel
		 * visibility. Failure rejects the entire frame, never a suffix. */
		PS2_GS_ParticleCapture(u, v, pix, pix << d_y_aspect_shift, zi,
			(int)pparticle->color);
		return;
	}
	#endif
	if (!r_dowarp
		#ifdef PS2_GS_PARTICLE_DEFER_RASTER
		&& !r_particle_software_only
		#endif
		)
	{
		int particle_height = pix << d_y_aspect_shift;
		int px, py;
		int fully_visible = 1;
		int gs_owned = 0;
		#ifdef PS2_GS_PARTICLE_DIRECT_FRAME_FIX
		/* Direct polygon frames deliberately skip the Software edge/span pass,
		 * so d_pzbuffer is stale there.  Let the shared GS depth buffer decide
		 * particle visibility, matching the validated direct-sprite path. */
		if (!r_drawpolys)
		#endif
		{
		for (py = 0; py < particle_height && fully_visible; ++py)
			for (px = 0; px < pix; ++px)
				if (pz[py * d_zwidth + px] > izi)
				{
					fully_visible = 0;
					break;
				}
		}
		if (fully_visible)
			gs_owned = PS2_GS_ParticleCapture(u, v, pix, particle_height, zi,
				(int)pparticle->color);
		#ifdef PS2_GS_EXCLUSIVE_OWNERSHIP
		if (gs_owned)
			return;
		#endif
	}
#endif

	switch (pix)
	{
	case 1:
		count = 1 << d_y_aspect_shift;

		for ( ; count ; count--, pz += d_zwidth, pdest += screenwidth)
		{
			if (pz[0] <= izi)
			{
				pz[0] = izi;
				pdest[0] = pparticle->color;
                PS2_LazyForeground(pdest + 0 - (byte *)d_viewbuffer);
			}
		}
		break;

	case 2:
		count = 2 << d_y_aspect_shift;

		for ( ; count ; count--, pz += d_zwidth, pdest += screenwidth)
		{
			if (pz[0] <= izi)
			{
				pz[0] = izi;
				pdest[0] = pparticle->color;
                PS2_LazyForeground(pdest + 0 - (byte *)d_viewbuffer);
			}

			if (pz[1] <= izi)
			{
				pz[1] = izi;
				pdest[1] = pparticle->color;
                PS2_LazyForeground(pdest + 1 - (byte *)d_viewbuffer);
			}
		}
		break;

	case 3:
		count = 3 << d_y_aspect_shift;

		for ( ; count ; count--, pz += d_zwidth, pdest += screenwidth)
		{
			if (pz[0] <= izi)
			{
				pz[0] = izi;
				pdest[0] = pparticle->color;
                PS2_LazyForeground(pdest + 0 - (byte *)d_viewbuffer);
			}

			if (pz[1] <= izi)
			{
				pz[1] = izi;
				pdest[1] = pparticle->color;
                PS2_LazyForeground(pdest + 1 - (byte *)d_viewbuffer);
			}

			if (pz[2] <= izi)
			{
				pz[2] = izi;
				pdest[2] = pparticle->color;
                PS2_LazyForeground(pdest + 2 - (byte *)d_viewbuffer);
			}
		}
		break;

	case 4:
		count = 4 << d_y_aspect_shift;

		for ( ; count ; count--, pz += d_zwidth, pdest += screenwidth)
		{
			if (pz[0] <= izi)
			{
				pz[0] = izi;
				pdest[0] = pparticle->color;
                PS2_LazyForeground(pdest + 0 - (byte *)d_viewbuffer);
			}

			if (pz[1] <= izi)
			{
				pz[1] = izi;
				pdest[1] = pparticle->color;
                PS2_LazyForeground(pdest + 1 - (byte *)d_viewbuffer);
			}

			if (pz[2] <= izi)
			{
				pz[2] = izi;
				pdest[2] = pparticle->color;
                PS2_LazyForeground(pdest + 2 - (byte *)d_viewbuffer);
			}

			if (pz[3] <= izi)
			{
				pz[3] = izi;
				pdest[3] = pparticle->color;
                PS2_LazyForeground(pdest + 3 - (byte *)d_viewbuffer);
			}
		}
		break;

	default:
		count = pix << d_y_aspect_shift;

		for ( ; count ; count--, pz += d_zwidth, pdest += screenwidth)
		{
			for (i=0 ; i<pix ; i++)
			{
				if (pz[i] <= izi)
				{
					pz[i] = izi;
					pdest[i] = pparticle->color;
                PS2_LazyForeground(pdest + i - (byte *)d_viewbuffer);
				}
			}
		}
		break;
	}
}

#endif	// !id386

