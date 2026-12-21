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
// r_surf.c: surface-related refresh code

#include "quakedef.h"
#include "r_local.h"

drawsurf_t	r_drawsurf;

int				lightleft, sourcesstep, blocksize, sourcetstep;
int				lightdelta, lightdeltastep;
int				lightright, lightleftstep, lightrightstep, blockdivshift;
unsigned		blockdivmask;
void			*prowdestbase;
unsigned char	*pbasesource;
int				surfrowbytes;	// used by ASM files
unsigned		*r_lightptr;
int				r_stepback;
#ifdef PS2_GS_WORLD_CACHE_FULLBRIGHT
extern int ps2_gs_cache_fullbright;
#endif
#ifdef PS2_GS_WORLD_CACHE_FLATLIGHT
extern int ps2_gs_cache_flatlight;
#endif
#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
extern int ps2_gs_cache_highcolor;
extern unsigned short ps2_gs_cache_highcolor_pixels[256 * 256];
extern unsigned char ps2_gs_cache_highcolor_written[256 * 256];
extern int ps2_gs_cache_highcolor_written_count;
#endif
int				r_lightwidth;
int				r_numhblocks, r_numvblocks;
unsigned char	*r_source, *r_sourcemax;

void R_DrawSurfaceBlock8_mip0 (void);
void R_DrawSurfaceBlock8_mip1 (void);
void R_DrawSurfaceBlock8_mip2 (void);
void R_DrawSurfaceBlock8_mip3 (void);

static void	(*surfmiptable[4])(void) = {
	R_DrawSurfaceBlock8_mip0,
	R_DrawSurfaceBlock8_mip1,
	R_DrawSurfaceBlock8_mip2,
	R_DrawSurfaceBlock8_mip3
};



unsigned		blocklights[18*18];

#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
/* Keep the normal paletted cache for fallback, and additionally preserve the
 * continuous 8.8 light intensity in an RGB16 cache before it is quantized. */
static void R_SurfaceStorePixel (unsigned char *destination,
	unsigned char source, int light)
{
	int grade = light >> 8;
	int shade;
	int palette0;
	int offset;
	int r, g, b;

	if (grade < 0)
		grade = 0;
	else if (grade >= VID_GRADES)
		grade = VID_GRADES - 1;
	palette0 = ((unsigned char *)vid.colormap)[(grade << 8) + source];
	*destination = (unsigned char)palette0;

	if (!ps2_gs_cache_highcolor || !r_drawsurf.surfdat ||
		r_drawsurf.surfwidth <= 0 || r_drawsurf.surfheight <= 0)
		return;
	offset = destination - (unsigned char *)r_drawsurf.surfdat;
	if (offset < 0 || offset >= r_drawsurf.surfwidth * r_drawsurf.surfheight ||
		offset >= 256 * 256)
		return;
	/* Adjacent Quake colormap rows are palette remaps, not a continuous colour
	 * ramp. Some ordinary colours jump through unrelated/fullbright indices;
	 * blending those indices produced A108H's pink image and black bands.
	 * Keep Quake's fullbright range exact and apply the original 8.8 light as
	 * a continuous intensity to every other source colour. */
	shade = (VID_GRADES << 8) - light;
	if (shade < 0)
		shade = 0;
	else if (shade > (VID_GRADES << 8))
		shade = VID_GRADES << 8;
	if (source >= 224)
		shade = VID_GRADES << 8;
	r = host_basepal[source * 3] * shade / (VID_GRADES << 8);
	g = host_basepal[source * 3 + 1] * shade / (VID_GRADES << 8);
	b = host_basepal[source * 3 + 2] * shade / (VID_GRADES << 8);
	ps2_gs_cache_highcolor_pixels[offset] = (unsigned short)(
		((r >> 3) & 0x001f) | ((g << 2) & 0x03e0) |
		((b << 7) & 0x7c00) | 0x8000);
	if (!ps2_gs_cache_highcolor_written[offset])
	{
		ps2_gs_cache_highcolor_written[offset] = 1;
		ps2_gs_cache_highcolor_written_count++;
	}
}
#define R_SURFACE_STORE_PIXEL(destination, source, light) \
	R_SurfaceStorePixel((destination), (source), (light))
#else
#define R_SURFACE_STORE_PIXEL(destination, source, light) \
	(*(destination) = ((unsigned char *)vid.colormap) \
		[((light) & 0xFF00) + (source)])
#endif

#ifdef PS2_GS_SURFACE_LIGHT_DITHER
static int ps2_surface_dither_x;

/* Quake's surface cache stores 64 lighting grades in an 8-bit palette.  A
 * direct GS polygon magnifies the hard truncation between those grades into
 * long contour lines.  Preserve the original palette and cache footprint,
 * but distribute the fractional grade spatially instead of discarding it. */
static unsigned char R_SurfaceDitheredPixel (unsigned char pixel, int light,
	int x, int y)
{
	static const unsigned char bayer8[64] =
	{
		 0, 48, 12, 60,  3, 51, 15, 63,
		32, 16, 44, 28, 35, 19, 47, 31,
		 8, 56,  4, 52, 11, 59,  7, 55,
		40, 24, 36, 20, 43, 27, 39, 23,
		 2, 50, 14, 62,  1, 49, 13, 61,
		34, 18, 46, 30, 33, 17, 45, 29,
		10, 58,  6, 54,  9, 57,  5, 53,
		42, 26, 38, 22, 41, 25, 37, 21
	};
	int grade = light >> 8;
	int fraction = light & 255;
	int threshold = bayer8[((y & 7) << 3) | (x & 7)] * 4 + 2;

	if (fraction > threshold && grade < VID_GRADES - 1)
		grade++;
	if (grade < 0)
		grade = 0;
	else if (grade >= VID_GRADES)
		grade = VID_GRADES - 1;
	return ((unsigned char *)vid.colormap)[(grade << 8) + pixel];
}
#endif

/*
===============
R_AddDynamicLights
===============
*/
void R_AddDynamicSurfaceLights (msurface_t *surf, unsigned *light_values)
{
	int			lnum;
	int			sd, td;
	float		dist, rad, minlight;
	vec3_t		impact, local;
	int			s, t;
	int			i;
	int			smax, tmax;
	mtexinfo_t	*tex;

	smax = (surf->extents[0]>>4)+1;
	tmax = (surf->extents[1]>>4)+1;
	tex = surf->texinfo;

	for (lnum=0 ; lnum<MAX_DLIGHTS ; lnum++)
	{
#ifdef PS2_A319B
		if (!((unsigned)surf->dlightbits >> lnum)) break;
#endif
		if ( !(surf->dlightbits & (1u<<lnum) ) )
			continue;		// not lit by this light

		rad = cl_dlights[lnum].radius;
		dist = DotProduct (cl_dlights[lnum].origin, surf->plane->normal) -
				surf->plane->dist;
		rad -= fabs(dist);
		minlight = cl_dlights[lnum].minlight;
		if (rad < minlight)
			continue;
		minlight = rad - minlight;

		for (i=0 ; i<3 ; i++)
		{
			impact[i] = cl_dlights[lnum].origin[i] -
					surf->plane->normal[i]*dist;
		}

		local[0] = DotProduct (impact, tex->vecs[0]) + tex->vecs[0][3];
		local[1] = DotProduct (impact, tex->vecs[1]) + tex->vecs[1][3];

		local[0] -= surf->texturemins[0];
		local[1] -= surf->texturemins[1];
		
		for (t = 0 ; t<tmax ; t++)
		{
			td = local[1] - t*16;
			if (td < 0)
				td = -td;
#ifdef PS2_A319B
			/* max(sd,td) + min(sd,td)/2 is never smaller than td.
			 * Use the same truncated distance and strict radius as below. */
			if (td >= minlight) continue;
#endif
			for (s=0 ; s<smax ; s++)
			{
				sd = local[0] - s*16;
				if (sd < 0)
					sd = -sd;
				if (sd > td)
					dist = sd + (td>>1);
				else
					dist = td + (sd>>1);
				if (dist < minlight)
#ifdef QUAKE2
				{
					unsigned temp;
					temp = (rad - dist)*256;
					i = t*smax + s;
					if (!cl_dlights[lnum].dark)
						light_values[i] += temp;
					else
					{
						if (light_values[i] > temp)
							light_values[i] -= temp;
						else
							light_values[i] = 0;
					}
				}
#else
					light_values[t*smax + s] += (rad - dist)*256;
#endif
			}
		}
	}
}

void R_AddDynamicLights (void)
{
	R_AddDynamicSurfaceLights (r_drawsurf.surf, blocklights);
}

/*
===============
R_BuildLightMap

Combine and scale multiple lightmaps into the 8.8 format in blocklights
===============
*/
void R_BuildLightMap (void)
{
	int			smax, tmax;
	int			t;
	int			i, size;
	byte		*lightmap;
	unsigned	scale;
	int			maps;
	msurface_t	*surf;

	surf = r_drawsurf.surf;

	smax = (surf->extents[0]>>4)+1;
	tmax = (surf->extents[1]>>4)+1;
	size = smax*tmax;
	lightmap = surf->samples;

	if (r_fullbright.value || !cl.worldmodel->lightdata
		#ifdef PS2_GS_WORLD_CACHE_FULLBRIGHT
		|| ps2_gs_cache_fullbright
		#endif
		)
	{
		for (i=0 ; i<size ; i++)
			blocklights[i] = 0;
		return;
	}

// clear to ambient
	for (i=0 ; i<size ; i++)
		blocklights[i] = r_refdef.ambientlight<<8;


// add all the lightmaps
	if (lightmap)
		for (maps = 0 ; maps < MAXLIGHTMAPS && surf->styles[maps] != 255 ;
			 maps++)
		{
			scale = r_drawsurf.lightadj[maps];	// 8.8 fraction		
			for (i=0 ; i<size ; i++)
				blocklights[i] += lightmap[i] * scale;
			lightmap += size;	// skip to next lightmap
		}

// add all the dynamic lights
	if (surf->dlightframe == r_framecount)
		R_AddDynamicLights ();

// bound, invert, and shift
	for (i=0 ; i<size ; i++)
	{
		t = (255*256 - (int)blocklights[i]) >> (8 - VID_CBITS);

		if (t < (1 << 6))
			t = (1 << 6);

		blocklights[i] = t;
	}
}


/*
===============
R_TextureAnimation

Returns the proper texture for a given time and base texture
===============
*/
texture_t *R_TextureAnimation (texture_t *base)
{
	int		reletive;
	int		count;

	if (currententity->frame)
	{
		if (base->alternate_anims)
			base = base->alternate_anims;
	}
	
	if (!base->anim_total)
		return base;

	reletive = (int)(cl.time*10) % base->anim_total;

	count = 0;	
	while (base->anim_min > reletive || base->anim_max <= reletive)
	{
		base = base->anim_next;
		if (!base)
			Sys_Error ("R_TextureAnimation: broken cycle");
		if (++count > 100)
			Sys_Error ("R_TextureAnimation: infinite cycle");
	}

	return base;
}


/*
===============
R_DrawSurface
===============
*/
void R_DrawSurface (void)
{
	unsigned char	*basetptr;
	int				smax, tmax, twidth;
	int				u;
	int				soffset, basetoffset, texwidth;
	int				horzblockstep;
	unsigned char	*pcolumndest;
	void			(*pblockdrawer)(void);
	texture_t		*mt;

// calculate the lightings
	R_BuildLightMap ();
	#ifdef PS2_GS_WORLD_CACHE_FLATLIGHT
	if (ps2_gs_cache_flatlight)
	{
		int i;
		int size = ((r_drawsurf.surf->extents[0] >> 4) + 1) *
			((r_drawsurf.surf->extents[1] >> 4) + 1);
		unsigned total = 0;
		unsigned average;

		/* Preserve the surface's static-light level while removing every
		 * within-surface gradient. This distinguishes bad lightmap sampling /
		 * interpolation from a bad atlas coordinate or per-face light value. */
		for (i = 0; i < size; i++)
			total += blocklights[i];
		average = size > 0 ? total / (unsigned)size : 0;
		for (i = 0; i < size; i++)
			blocklights[i] = average;
	}
	#endif
	
	surfrowbytes = r_drawsurf.rowbytes;

	mt = r_drawsurf.texture;
	
	r_source = (byte *)mt + mt->offsets[r_drawsurf.surfmip];
	
// the fractional light values should range from 0 to (VID_GRADES - 1) << 16
// from a source range of 0 - 255
	
	texwidth = mt->width >> r_drawsurf.surfmip;

	blocksize = 16 >> r_drawsurf.surfmip;
	blockdivshift = 4 - r_drawsurf.surfmip;
	blockdivmask = (1 << blockdivshift) - 1;
	
	r_lightwidth = (r_drawsurf.surf->extents[0]>>4)+1;

	r_numhblocks = r_drawsurf.surfwidth >> blockdivshift;
	r_numvblocks = r_drawsurf.surfheight >> blockdivshift;

//==============================

	if (r_pixbytes == 1)
	{
		pblockdrawer = surfmiptable[r_drawsurf.surfmip];
	// TODO: only needs to be set when there is a display settings change
		horzblockstep = blocksize;
	}
	else
	{
		pblockdrawer = R_DrawSurfaceBlock16;
	// TODO: only needs to be set when there is a display settings change
		horzblockstep = blocksize << 1;
	}

	smax = mt->width >> r_drawsurf.surfmip;
	twidth = texwidth;
	tmax = mt->height >> r_drawsurf.surfmip;
	sourcetstep = texwidth;
	r_stepback = tmax * twidth;

	r_sourcemax = r_source + (tmax * smax);

	soffset = r_drawsurf.surf->texturemins[0];
	basetoffset = r_drawsurf.surf->texturemins[1];

// << 16 components are to guarantee positive values for %
	soffset = ((soffset >> r_drawsurf.surfmip) + (smax << 16)) % smax;
	basetptr = &r_source[((((basetoffset >> r_drawsurf.surfmip) 
		+ (tmax << 16)) % tmax) * twidth)];

	pcolumndest = r_drawsurf.surfdat;

	for (u=0 ; u<r_numhblocks; u++)
	{
		r_lightptr = blocklights + u;

		prowdestbase = pcolumndest;

		pbasesource = basetptr + soffset;

		#ifdef PS2_GS_SURFACE_LIGHT_DITHER
		ps2_surface_dither_x = u * blocksize;
		#endif

#if defined(PS2_A313B) && !defined(PS2_A315B)
		/* Each column depends only on the two adjacent lightmap columns.
		 * Compare the actual interpolator inputs, including dynamic lights. */
		if (r_drawsurf.previous_lights) {
			int row;
			const unsigned *old = r_drawsurf.previous_lights + u;
			for (row = 0; row <= r_numvblocks; ++row) {
				int i = row * r_lightwidth;
				if (old[i] != r_lightptr[i] || old[i+1] != r_lightptr[i+1]) break;
			}
			if (row <= r_numvblocks) (*pblockdrawer)();
		} else
#endif
		(*pblockdrawer)();

		soffset = soffset + blocksize;
		if (soffset >= smax)
			soffset = 0;

		pcolumndest += horzblockstep;
	}
}


//=============================================================================

#if	!id386

#ifdef PS2_SURFACE_CACHE_LOCAL_DRAW
/* The destination is separate surface-cache storage, not renderer metadata.
 * Capture invariant pointers/strides once so byte stores cannot force the
 * compiler to reload the palette per pixel and globals per row. Keep the
 * original 32-bit interpolation, including unsigned vertical shifts. */
static inline __attribute__((always_inline)) void R_DrawSurfaceBlock8Local(int shift)
{
	const unsigned char *colormap = (const unsigned char *)vid.colormap;
	unsigned char *source = pbasesource;
	unsigned char *dest = prowdestbase;
	unsigned *lights = r_lightptr;
	const int lightwidth = r_lightwidth;
	const int blocks = r_numvblocks;
	const int source_stride = sourcetstep;
	const int dest_stride = surfrowbytes;
	unsigned char *source_end = r_sourcemax;
	const int source_wrap = r_stepback;
	const int size = 1 << shift;
	int left = 0, right = 0, left_step = 0, right_step = 0;
	int v, y, x;

	if (blocks <= 0)
		return;
	for (v = 0; v < blocks; ++v)
	{
		left = lights[0];
		right = lights[1];
		lights += lightwidth;
		left_step = (lights[0] - (unsigned)left) >> shift;
		right_step = (lights[1] - (unsigned)right) >> shift;
#ifdef PS2_A315B
		/* Only the four corner samples feed this tile. Preserve source
		 * wrapping and the legacy final interpolator state on a hit. */
		if (r_drawsurf.previous_lights) {
			const unsigned *old = r_drawsurf.previous_lights + (lights - blocklights);
			if (old[-lightwidth] == (unsigned)left && old[1-lightwidth] == (unsigned)right &&
			    old[0] == lights[0] && old[1] == lights[1]) {
				source += source_stride * size;
				if (source >= source_end) source -= source_wrap;
				dest += dest_stride * size;
				left = (int)((unsigned)left + ((unsigned)left_step << shift));
				right = (int)((unsigned)right + ((unsigned)right_step << shift));
				continue;
			}
		}
#endif
		for (y = 0; y < size; ++y)
		{
			int step = (int)((unsigned)left - (unsigned)right) >> shift;
			int light = right;
			#ifdef PS2_SURFACE_CACHE_UNROLL4
			#pragma GCC unroll 4
			#endif
			for (x = size - 1; x >= 0; --x)
			{
				dest[x] = colormap[(light & 0xFF00) + source[x]];
				light = (int)((unsigned)light + (unsigned)step);
			}
			source += source_stride;
			dest += dest_stride;
			right = (int)((unsigned)right + (unsigned)right_step);
			left = (int)((unsigned)left + (unsigned)left_step);
		}
		if (source >= source_end)
			source -= source_wrap;
	}
	/* Preserve the legacy block drawer's observable final state. */
	r_lightptr = lights;
	lightleft = left;
	lightright = right;
	lightleftstep = left_step;
	lightrightstep = right_step;
}
#endif

/*
================
R_DrawSurfaceBlock8_mip0
================
*/
void R_DrawSurfaceBlock8_mip0 (void)
{
	#ifdef PS2_SURFACE_CACHE_LOCAL_DRAW
	R_DrawSurfaceBlock8Local(4);
	#else
	int				v, i, b, lightstep, lighttemp, light;
	unsigned char	pix, *psource, *prowdest;

	psource = pbasesource;
	prowdest = prowdestbase;

	for (v=0 ; v<r_numvblocks ; v++)
	{
	// FIXME: make these locals?
	// FIXME: use delta rather than both right and left, like ASM?
		lightleft = r_lightptr[0];
		lightright = r_lightptr[1];
		r_lightptr += r_lightwidth;
		lightleftstep = (r_lightptr[0] - lightleft) >> 4;
		lightrightstep = (r_lightptr[1] - lightright) >> 4;

		for (i=0 ; i<16 ; i++)
		{
			lighttemp = lightleft - lightright;
			lightstep = lighttemp >> 4;

			light = lightright;

			for (b=15; b>=0; b--)
			{
				pix = psource[b];
				#ifdef PS2_GS_SURFACE_LIGHT_DITHER
				prowdest[b] = R_SurfaceDitheredPixel (pix, light,
					ps2_surface_dither_x + b, v * 16 + i);
				#else
				R_SURFACE_STORE_PIXEL (&prowdest[b], pix, light);
				#endif
				light += lightstep;
			}
	
			psource += sourcetstep;
			lightright += lightrightstep;
			lightleft += lightleftstep;
			prowdest += surfrowbytes;
		}

		if (psource >= r_sourcemax)
			psource -= r_stepback;
	}
	#endif
}


/*
================
R_DrawSurfaceBlock8_mip1
================
*/
void R_DrawSurfaceBlock8_mip1 (void)
{
	#ifdef PS2_SURFACE_CACHE_LOCAL_DRAW
	R_DrawSurfaceBlock8Local(3);
	#else
	int				v, i, b, lightstep, lighttemp, light;
	unsigned char	pix, *psource, *prowdest;

	psource = pbasesource;
	prowdest = prowdestbase;

	for (v=0 ; v<r_numvblocks ; v++)
	{
	// FIXME: make these locals?
	// FIXME: use delta rather than both right and left, like ASM?
		lightleft = r_lightptr[0];
		lightright = r_lightptr[1];
		r_lightptr += r_lightwidth;
		lightleftstep = (r_lightptr[0] - lightleft) >> 3;
		lightrightstep = (r_lightptr[1] - lightright) >> 3;

		for (i=0 ; i<8 ; i++)
		{
			lighttemp = lightleft - lightright;
			lightstep = lighttemp >> 3;

			light = lightright;

			for (b=7; b>=0; b--)
			{
				pix = psource[b];
				#ifdef PS2_GS_SURFACE_LIGHT_DITHER
				prowdest[b] = R_SurfaceDitheredPixel (pix, light,
					ps2_surface_dither_x + b, v * 8 + i);
				#else
				R_SURFACE_STORE_PIXEL (&prowdest[b], pix, light);
				#endif
				light += lightstep;
			}
	
			psource += sourcetstep;
			lightright += lightrightstep;
			lightleft += lightleftstep;
			prowdest += surfrowbytes;
		}

		if (psource >= r_sourcemax)
			psource -= r_stepback;
	}
	#endif
}


/*
================
R_DrawSurfaceBlock8_mip2
================
*/
void R_DrawSurfaceBlock8_mip2 (void)
{
	#ifdef PS2_SURFACE_CACHE_LOCAL_DRAW
	R_DrawSurfaceBlock8Local(2);
	#else
	int				v, i, b, lightstep, lighttemp, light;
	unsigned char	pix, *psource, *prowdest;

	psource = pbasesource;
	prowdest = prowdestbase;

	for (v=0 ; v<r_numvblocks ; v++)
	{
	// FIXME: make these locals?
	// FIXME: use delta rather than both right and left, like ASM?
		lightleft = r_lightptr[0];
		lightright = r_lightptr[1];
		r_lightptr += r_lightwidth;
		lightleftstep = (r_lightptr[0] - lightleft) >> 2;
		lightrightstep = (r_lightptr[1] - lightright) >> 2;

		for (i=0 ; i<4 ; i++)
		{
			lighttemp = lightleft - lightright;
			lightstep = lighttemp >> 2;

			light = lightright;

			for (b=3; b>=0; b--)
			{
				pix = psource[b];
				#ifdef PS2_GS_SURFACE_LIGHT_DITHER
				prowdest[b] = R_SurfaceDitheredPixel (pix, light,
					ps2_surface_dither_x + b, v * 4 + i);
				#else
				R_SURFACE_STORE_PIXEL (&prowdest[b], pix, light);
				#endif
				light += lightstep;
			}
	
			psource += sourcetstep;
			lightright += lightrightstep;
			lightleft += lightleftstep;
			prowdest += surfrowbytes;
		}

		if (psource >= r_sourcemax)
			psource -= r_stepback;
	}
	#endif
}


/*
================
R_DrawSurfaceBlock8_mip3
================
*/
void R_DrawSurfaceBlock8_mip3 (void)
{
	#ifdef PS2_SURFACE_CACHE_LOCAL_DRAW
	R_DrawSurfaceBlock8Local(1);
	#else
	int				v, i, b, lightstep, lighttemp, light;
	unsigned char	pix, *psource, *prowdest;

	psource = pbasesource;
	prowdest = prowdestbase;

	for (v=0 ; v<r_numvblocks ; v++)
	{
	// FIXME: make these locals?
	// FIXME: use delta rather than both right and left, like ASM?
		lightleft = r_lightptr[0];
		lightright = r_lightptr[1];
		r_lightptr += r_lightwidth;
		lightleftstep = (r_lightptr[0] - lightleft) >> 1;
		lightrightstep = (r_lightptr[1] - lightright) >> 1;

		for (i=0 ; i<2 ; i++)
		{
			lighttemp = lightleft - lightright;
			lightstep = lighttemp >> 1;

			light = lightright;

			for (b=1; b>=0; b--)
			{
				pix = psource[b];
				#ifdef PS2_GS_SURFACE_LIGHT_DITHER
				prowdest[b] = R_SurfaceDitheredPixel (pix, light,
					ps2_surface_dither_x + b, v * 2 + i);
				#else
				R_SURFACE_STORE_PIXEL (&prowdest[b], pix, light);
				#endif
				light += lightstep;
			}
	
			psource += sourcetstep;
			lightright += lightrightstep;
			lightleft += lightleftstep;
			prowdest += surfrowbytes;
		}

		if (psource >= r_sourcemax)
			psource -= r_stepback;
	}
	#endif
}


/*
================
R_DrawSurfaceBlock16

FIXME: make this work
================
*/
void R_DrawSurfaceBlock16 (void)
{
	int				k;
	unsigned char	*psource;
	int				lighttemp, lightstep, light;
	unsigned short	*prowdest;

	prowdest = (unsigned short *)prowdestbase;

	for (k=0 ; k<blocksize ; k++)
	{
		unsigned short	*pdest;
		unsigned char	pix;
		int				b;

		psource = pbasesource;
		lighttemp = lightright - lightleft;
		lightstep = lighttemp >> blockdivshift;

		light = lightleft;
		pdest = prowdest;

		for (b=0; b<blocksize; b++)
		{
			pix = *psource;
			*pdest = vid.colormap16[(light & 0xFF00) + pix];
			psource += sourcesstep;
			pdest++;
			light += lightstep;
		}

		pbasesource += sourcetstep;
		lightright += lightrightstep;
		lightleft += lightleftstep;
		prowdest = (unsigned short *)((long)prowdest + surfrowbytes);
	}

	prowdestbase = prowdest;
}

#endif


//============================================================================

/*
================
R_GenTurbTile
================
*/
void R_GenTurbTile (pixel_t *pbasetex, void *pdest)
{
	int		*turb;
	int		i, j, s, t;
	byte	*pd;
	
	turb = sintable + ((int)(cl.time*SPEED)&(CYCLE-1));
	pd = (byte *)pdest;

	for (i=0 ; i<TILE_SIZE ; i++)
	{
		for (j=0 ; j<TILE_SIZE ; j++)
		{	
			s = (((j << 16) + turb[i & (CYCLE-1)]) >> 16) & 63;
			t = (((i << 16) + turb[j & (CYCLE-1)]) >> 16) & 63;
			*pd++ = *(pbasetex + (t<<6) + s);
		}
	}
}


/*
================
R_GenTurbTile16
================
*/
void R_GenTurbTile16 (pixel_t *pbasetex, void *pdest)
{
	int				*turb;
	int				i, j, s, t;
	unsigned short	*pd;

	turb = sintable + ((int)(cl.time*SPEED)&(CYCLE-1));
	pd = (unsigned short *)pdest;

	for (i=0 ; i<TILE_SIZE ; i++)
	{
		for (j=0 ; j<TILE_SIZE ; j++)
		{	
			s = (((j << 16) + turb[i & (CYCLE-1)]) >> 16) & 63;
			t = (((i << 16) + turb[j & (CYCLE-1)]) >> 16) & 63;
			*pd++ = d_8to16table[*(pbasetex + (t<<6) + s)];
		}
	}
}


/*
================
R_GenTile
================
*/
void R_GenTile (msurface_t *psurf, void *pdest)
{
	if (psurf->flags & SURF_DRAWTURB)
	{
		if (r_pixbytes == 1)
		{
			R_GenTurbTile ((pixel_t *)
				((byte *)psurf->texinfo->texture + psurf->texinfo->texture->offsets[0]), pdest);
		}
		else
		{
			R_GenTurbTile16 ((pixel_t *)
				((byte *)psurf->texinfo->texture + psurf->texinfo->texture->offsets[0]), pdest);
		}
	}
	else if (psurf->flags & SURF_DRAWSKY)
	{
		if (r_pixbytes == 1)
		{
			R_GenSkyTile (pdest);
		}
		else
		{
			R_GenSkyTile16 (pdest);
		}
	}
	else
	{
		Sys_Error ("Unknown tile type");
	}
}

