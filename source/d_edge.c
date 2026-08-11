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
// d_edge.c

#include "quakedef.h"
#include "d_local.h"
#ifdef PS2_EXPERIMENTAL_GS
#include <math.h>
#include "ps2_gs_mesh.h"
#include "ps2_gs_texture.h"
extern texture_t *R_TextureAnimation(texture_t *base);
#endif

static int	miplevel;

#if defined(PS2_GS_WORLD_PROBE) || defined(PS2_GS_WORLD_BATCH)
static void PS2_GS_ConsiderWorldSurface(surf_t *draw_surface,
	msurface_t *surface, texture_t *texture, int texture_slot)
{
	ps2_gs_poly_t *poly = surface->ps2_gs_poly;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
	espan_t *span;
	float area = 0.0f;
	float visible_area = 0.0f;
	float min_s = 999999.0f;
	float min_t = 999999.0f;
	float s_offset;
	float t_offset;
	int lightmap_width = (surface->extents[0] >> 4) + 1;
	int lightmap_height = (surface->extents[1] >> 4) + 1;
	int lightmap_pow2_width = 1;
	int lightmap_pow2_height = 1;
	int lightmap_scales[MAXLIGHTMAPS];
	int i;

	if (!poly || poly->numverts < 3 ||
		poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS)
		return;

	for (i = 0; i < poly->numverts; ++i)
	{
		vec3_t local;
		vec3_t transformed;
		float screen_x;
		float screen_y;
		float inverse_z;

		VectorSubtract(poly->verts[i].position, r_origin, local);
		TransformVector(local, transformed);
		if (transformed[2] < 8.0f)
			return;

		inverse_z = 1.0f / transformed[2];
		screen_x = xcenter + xscale * transformed[0] * inverse_z;
		screen_y = ycenter - yscale * transformed[1] * inverse_z;
		if (screen_x < r_refdef.fvrectx_adj ||
			screen_x > r_refdef.fvrectright_adj ||
			screen_y < r_refdef.fvrecty_adj ||
			screen_y > r_refdef.fvrectbottom_adj)
			return;

		vertices[i].x = (unsigned short)(screen_x * 16.0f);
		vertices[i].y = (unsigned short)(screen_y * 16.0f);
		vertices[i].q = inverse_z;
		if (poly->verts[i].texcoord[0] < min_s)
			min_s = poly->verts[i].texcoord[0];
		if (poly->verts[i].texcoord[1] < min_t)
			min_t = poly->verts[i].texcoord[1];
	}

	s_offset = floorf(min_s);
	t_offset = floorf(min_t);
	while (lightmap_pow2_width < lightmap_width)
		lightmap_pow2_width <<= 1;
	while (lightmap_pow2_height < lightmap_height)
		lightmap_pow2_height <<= 1;
	for (i = 0; i < poly->numverts; ++i)
	{
		int next = (i + 1) % poly->numverts;
		float s = poly->verts[i].texcoord[0] - s_offset;
		float t = poly->verts[i].texcoord[1] - t_offset;

		/* Keep the diagnostic sample bounded to a few repeated texture cycles. */
		if (s < 0.0f || t < 0.0f || s >= 16.0f || t >= 16.0f)
			return;
		/* GS interpolates S, T and Q, then samples at S/Q and T/Q. */
		vertices[i].s = s * vertices[i].q;
		vertices[i].t = t * vertices[i].q;
		vertices[i].lightmap_s = poly->verts[i].lightmapcoord[0] *
			lightmap_width / lightmap_pow2_width * vertices[i].q;
		vertices[i].lightmap_t = poly->verts[i].lightmapcoord[1] *
			lightmap_height / lightmap_pow2_height * vertices[i].q;
		area += (vertices[i].x / 16.0f) * (vertices[next].y / 16.0f) -
			(vertices[next].x / 16.0f) * (vertices[i].y / 16.0f);
	}
	area = fabsf(area) * 0.5f;
	if (area < 256.0f)
		return;

	/*
	 * A surf can own a large polygon while only a small, irregular portion of
	 * it survives Quake's edge scan.  The one-polygon GS probe has no world
	 * depth buffer yet, so drawing such a polygon would cover its occluders.
	 * Prefer surfaces whose projected polygon is substantially visible.
	 */
	for (span = draw_surface->spans; span; span = span->pnext)
		visible_area += span->count;
	if (visible_area < area * 0.70f)
		return;

	#ifdef PS2_GS_WORLD_BATCH
	for (i = 0; i < MAXLIGHTMAPS; ++i)
		lightmap_scales[i] = surface->styles[i] == 255 ? 0 :
			d_lightstylevalue[surface->styles[i]];
	PS2_GS_WorldBatchAdd(texture_slot, texture, texture->width,
		texture->height, (byte *)texture + texture->offsets[0],
		lightmap_width, lightmap_height, surface->samples,
		surface->styles, lightmap_scales, r_refdef.ambientlight,
		surface->dlightframe == r_framecount,
		surface,
		vertices, poly->numverts);
	#else
	PS2_GS_WorldProbeConsider(texture_slot, texture, texture->width,
		texture->height, vertices, poly->numverts, visible_area);
	#endif
}
#endif

float		scale_for_mip;
int			screenwidth;
int			ubasestep, errorterm, erroradjustup, erroradjustdown;
int			vstartscan;

// FIXME: should go away
extern void			R_RotateBmodel (void);
extern void			R_TransformFrustum (void);

vec3_t		transformed_modelorg;

#ifdef PS2_DIAGNOSTIC_METRICS
float ps2_surface_cache_time;
float ps2_surface_color_time;
float ps2_surface_z_time;

#define PS2_TIME_SURFACE(accumulator, call) \
	do { \
		float ps2_time_start = Sys_FloatTime (); \
		call; \
		accumulator += Sys_FloatTime () - ps2_time_start; \
	} while (0)
#else
#define PS2_TIME_SURFACE(accumulator, call) call
#endif

/*
==============
D_DrawPoly

==============
*/
void D_DrawPoly (void)
{
// this driver takes spans, not polygons
}


/*
=============
D_MipLevelForScale
=============
*/
int D_MipLevelForScale (float scale)
{
	int		lmiplevel;

	if (scale >= d_scalemip[0] )
		lmiplevel = 0;
	else if (scale >= d_scalemip[1] )
		lmiplevel = 1;
	else if (scale >= d_scalemip[2] )
		lmiplevel = 2;
	else
		lmiplevel = 3;

	if (lmiplevel < d_minmip)
		lmiplevel = d_minmip;

	return lmiplevel;
}


/*
==============
D_DrawSolidSurface
==============
*/

// FIXME: clean this up

void D_DrawSolidSurface (surf_t *surf, int color)
{
	espan_t	*span;
	byte	*pdest;
	int		u, u2, pix;
	
	pix = (color<<24) | (color<<16) | (color<<8) | color;
	for (span=surf->spans ; span ; span=span->pnext)
	{
		pdest = (byte *)d_viewbuffer + screenwidth*span->v;
		u = span->u;
		u2 = span->u + span->count - 1;
		((byte *)pdest)[u] = pix;

		if (u2 - u < 8)
		{
			for (u++ ; u <= u2 ; u++)
				((byte *)pdest)[u] = pix;
		}
		else
		{
			for (u++ ; u & 3 ; u++)
				((byte *)pdest)[u] = pix;

			u2 -= 4;
			for ( ; u <= u2 ; u+=4)
				*(int *)((byte *)pdest + u) = pix;
			u2 += 4;
			for ( ; u <= u2 ; u++)
				((byte *)pdest)[u] = pix;
		}
	}
}


/*
==============
D_CalcGradients
==============
*/
void D_CalcGradients (msurface_t *pface)
{
	mplane_t	*pplane;
	float		mipscale;
	vec3_t		p_temp1;
	vec3_t		p_saxis, p_taxis;
	float		t;

	pplane = pface->plane;

	mipscale = 1.0 / (float)(1 << miplevel);

	TransformVector (pface->texinfo->vecs[0], p_saxis);
	TransformVector (pface->texinfo->vecs[1], p_taxis);

	t = xscaleinv * mipscale;
	d_sdivzstepu = p_saxis[0] * t;
	d_tdivzstepu = p_taxis[0] * t;

	t = yscaleinv * mipscale;
	d_sdivzstepv = -p_saxis[1] * t;
	d_tdivzstepv = -p_taxis[1] * t;

	d_sdivzorigin = p_saxis[2] * mipscale - xcenter * d_sdivzstepu -
			ycenter * d_sdivzstepv;
	d_tdivzorigin = p_taxis[2] * mipscale - xcenter * d_tdivzstepu -
			ycenter * d_tdivzstepv;

	VectorScale (transformed_modelorg, mipscale, p_temp1);

	t = 0x10000*mipscale;
	sadjust = ((fixed16_t)(DotProduct (p_temp1, p_saxis) * 0x10000 + 0.5)) -
			((pface->texturemins[0] << 16) >> miplevel)
			+ pface->texinfo->vecs[0][3]*t;
	tadjust = ((fixed16_t)(DotProduct (p_temp1, p_taxis) * 0x10000 + 0.5)) -
			((pface->texturemins[1] << 16) >> miplevel)
			+ pface->texinfo->vecs[1][3]*t;

//
// -1 (-epsilon) so we never wander off the edge of the texture
//
	bbextents = ((pface->extents[0] << 16) >> miplevel) - 1;
	bbextentt = ((pface->extents[1] << 16) >> miplevel) - 1;
}


/*
==============
D_DrawSurfaces
==============
*/
void D_DrawSurfaces (void)
{
	surf_t			*s;
	msurface_t		*pface;
	surfcache_t		*pcurrentcache;
	vec3_t			world_transformed_modelorg;
	vec3_t			local_modelorg;

	currententity = &cl_entities[0];
	TransformVector (modelorg, transformed_modelorg);
	VectorCopy (transformed_modelorg, world_transformed_modelorg);

#ifdef PS2_EXPERIMENTAL_GS
	PS2_GS_TextureCacheBeginFrame();
#endif

// TODO: could preset a lot of this at mode set time
	if (r_drawflat.value)
	{
		for (s = &surfaces[1] ; s<surface_p ; s++)
		{
			if (!s->spans)
				continue;

			d_zistepu = s->d_zistepu;
			d_zistepv = s->d_zistepv;
			d_ziorigin = s->d_ziorigin;

			PS2_TIME_SURFACE (ps2_surface_color_time,
				D_DrawSolidSurface (s, (int)s->data & 0xFF));
			PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));
		}
	}
	else
	{
		for (s = &surfaces[1] ; s<surface_p ; s++)
		{
			if (!s->spans)
				continue;

			r_drawnpolycount++;

			d_zistepu = s->d_zistepu;
			d_zistepv = s->d_zistepv;
			d_ziorigin = s->d_ziorigin;

			if (s->flags & SURF_DRAWSKY)
			{
				if (!r_skymade)
				{
					R_MakeSky ();
				}

				PS2_TIME_SURFACE (ps2_surface_color_time,
					D_DrawSkyScans8 (s->spans));
				PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));
			}
			else if (s->flags & SURF_DRAWBACKGROUND)
			{
			// set up a gradient for the background surface that places it
			// effectively at infinity distance from the viewpoint
				d_zistepu = 0;
				d_zistepv = 0;
				d_ziorigin = -0.9;

				PS2_TIME_SURFACE (ps2_surface_color_time,
					D_DrawSolidSurface (s, (int)r_clearcolor.value & 0xFF));
				PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));
			}
			else if (s->flags & SURF_DRAWTURB)
			{
				pface = s->data;
				miplevel = 0;
				cacheblock = (pixel_t *)
						((byte *)pface->texinfo->texture +
						pface->texinfo->texture->offsets[0]);
				cachewidth = 64;

				if (s->insubmodel)
				{
				// FIXME: we don't want to do all this for every polygon!
				// TODO: store once at start of frame
					currententity = s->entity;	//FIXME: make this passed in to
												// R_RotateBmodel ()
					VectorSubtract (r_origin, currententity->origin,
							local_modelorg);
					TransformVector (local_modelorg, transformed_modelorg);

					R_RotateBmodel ();	// FIXME: don't mess with the frustum,
										// make entity passed in
				}

				D_CalcGradients (pface);
				PS2_TIME_SURFACE (ps2_surface_color_time,
					Turbulent8 (s->spans));
				PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));

				if (s->insubmodel)
				{
				//
				// restore the old drawing state
				// FIXME: we don't want to do this every time!
				// TODO: speed up
				//
					currententity = &cl_entities[0];
					VectorCopy (world_transformed_modelorg,
								transformed_modelorg);
					VectorCopy (base_vpn, vpn);
					VectorCopy (base_vup, vup);
					VectorCopy (base_vright, vright);
					VectorCopy (base_modelorg, modelorg);
					R_TransformFrustum ();
				}
			}
			else
			{
				#ifdef PS2_EXPERIMENTAL_GS
				texture_t *gs_texture;
				#endif
				if (s->insubmodel)
				{
				// FIXME: we don't want to do all this for every polygon!
				// TODO: store once at start of frame
					currententity = s->entity;	//FIXME: make this passed in to
												// R_RotateBmodel ()
					VectorSubtract (r_origin, currententity->origin, local_modelorg);
					TransformVector (local_modelorg, transformed_modelorg);

					R_RotateBmodel ();	// FIXME: don't mess with the frustum,
										// make entity passed in
				}

				pface = s->data;
				#ifdef PS2_EXPERIMENTAL_GS
				gs_texture = R_TextureAnimation(pface->texinfo->texture);
				{
				int gs_texture_slot = PS2_GS_TextureCacheTouch(gs_texture,
					gs_texture->width,
					gs_texture->height,
					(byte *)gs_texture + gs_texture->offsets[0]);
				#if defined(PS2_GS_WORLD_PROBE) || defined(PS2_GS_WORLD_BATCH)
				if (!s->insubmodel)
					PS2_GS_ConsiderWorldSurface(s, pface, gs_texture,
						gs_texture_slot);
				#endif
				}
				#endif
				miplevel = D_MipLevelForScale (s->nearzi * scale_for_mip
				* pface->texinfo->mipadjust);

			// FIXME: make this passed in to D_CacheSurface
			#ifdef PS2_DIAGNOSTIC_METRICS
				{
					float ps2_time_start = Sys_FloatTime ();
					pcurrentcache = D_CacheSurface (pface, miplevel);
					ps2_surface_cache_time += Sys_FloatTime () - ps2_time_start;
				}
			#else
				pcurrentcache = D_CacheSurface (pface, miplevel);
			#endif

				cacheblock = (pixel_t *)pcurrentcache->data;
				cachewidth = pcurrentcache->width;

				D_CalcGradients (pface);

				PS2_TIME_SURFACE (ps2_surface_color_time,
					(*d_drawspans) (s->spans));

				PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));

				if (s->insubmodel)
				{
				//
				// restore the old drawing state
				// FIXME: we don't want to do this every time!
				// TODO: speed up
				//
					currententity = &cl_entities[0];
					VectorCopy (world_transformed_modelorg,
								transformed_modelorg);
					VectorCopy (base_vpn, vpn);
					VectorCopy (base_vup, vup);
					VectorCopy (base_vright, vright);
					VectorCopy (base_modelorg, modelorg);
					R_TransformFrustum ();
				}
			}
		}
	}
}

