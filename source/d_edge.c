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
#include "ps2_hall_audit.h"
#include "ps2_world_audit.h"
#include "ps2_a305p.h"
#ifdef PS2_SCENE_BENCH
#include "ps2_scene_bench.h"
#endif

#ifdef PS2_GS_WORLD_SUBPIXEL_ROUND
/* GS screen coordinates use 12.4 fixed point.  Truncating independently
 * projected BSP faces gives their shared edges a systematic negative bias;
 * T-junctions can then choose different coverage at the same map boundary.
 * Round to the nearest subpixel in both polygon-producing paths. */
#define PS2_GS_WORLD_COORD(value) \
	((unsigned short)(((value) + 2048.0f) * 16.0f + 0.5f))
#else
#define PS2_GS_WORLD_COORD(value) \
	((unsigned short)(((value) + 2048.0f) * 16.0f))
#endif
#include "r_local.h"
#ifdef PS2_EXPERIMENTAL_GS
#include <math.h>
#include "ps2_gs_mesh.h"
#include "ps2_gs_texture.h"
extern texture_t *R_TextureAnimation(texture_t *base);
#endif

static int	miplevel;

#if defined(PS2_GS_WORLD_PROBE) || defined(PS2_GS_WORLD_BATCH)
typedef struct ps2_gs_world_clip_vertex_s
{
	float x, y, z;
	float view_z;
	float s, t;
	float lightmap_s, lightmap_t;
} ps2_gs_world_clip_vertex_t;

static float PS2_GS_WorldClipDistance(
	const ps2_gs_world_clip_vertex_t *vertex, int plane)
{
	return vertex->x * view_clipplanes[plane].normal[0] +
		vertex->y * view_clipplanes[plane].normal[1] +
		vertex->z * view_clipplanes[plane].normal[2] -
		view_clipplanes[plane].dist;
}

static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp(
	const ps2_gs_world_clip_vertex_t *a,
	const ps2_gs_world_clip_vertex_t *b, float fraction)
{
	ps2_gs_world_clip_vertex_t out;
#define PS2_GS_CLIP_LERP(field) out.field = a->field + (b->field - a->field) * fraction
	PS2_GS_CLIP_LERP(x); PS2_GS_CLIP_LERP(y); PS2_GS_CLIP_LERP(z);
	PS2_GS_CLIP_LERP(view_z);
	PS2_GS_CLIP_LERP(s); PS2_GS_CLIP_LERP(t);
	PS2_GS_CLIP_LERP(lightmap_s); PS2_GS_CLIP_LERP(lightmap_t);
#undef PS2_GS_CLIP_LERP
	return out;
}

#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_WorldClipNear PS2_GS_WorldClipNear_wa_raw
#endif
static int PS2_GS_WorldClipNear(
	const ps2_gs_world_clip_vertex_t *input, int input_count,
	ps2_gs_world_clip_vertex_t *output, int *was_clipped, int capacity)
{
	const float near_z = 5.0f;
	int output_count = 0;
	int i;
	for (i = 0; i < input_count; ++i)
	{
		const ps2_gs_world_clip_vertex_t *a = &input[i];
		const ps2_gs_world_clip_vertex_t *b = &input[(i + 1) % input_count];
		float da = a->view_z - near_z;
		float db = b->view_z - near_z;
		int a_inside = da >= 0.0f;
		int b_inside = db >= 0.0f;
		if (a_inside)
		{
			if (output_count >= capacity)
				return -1;
			output[output_count++] = *a;
		}
		if (a_inside != b_inside)
		{
			float fraction = da / (da - db);
			if (output_count >= capacity)
				return -1;
			output[output_count] = PS2_GS_WorldClipLerp(a, b, fraction);
			output[output_count].view_z = near_z;
			output_count++;
			*was_clipped = 1;
		}
		else if (!a_inside)
			*was_clipped = 1;
	}
	return output_count;
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_WorldClipNear
static int PS2_GS_WorldClipNear(
	const ps2_gs_world_clip_vertex_t *input, int input_count,
	ps2_gs_world_clip_vertex_t *output, int *was_clipped, int capacity)
{
    PS2_WABegin(WA_CLIP);
    int result = PS2_GS_WorldClipNear_wa_raw(input, input_count, output, was_clipped, capacity);
    PS2_WAEnd();
    return result;
}
#endif


#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_WorldClipPlane PS2_GS_WorldClipPlane_wa_raw
#endif
static int PS2_GS_WorldClipPlane(const ps2_gs_world_clip_vertex_t *input,
	int input_count, ps2_gs_world_clip_vertex_t *output, int plane,
	int *was_clipped, int capacity)
{
	int output_count = 0;
	int i;
	for (i = 0; i < input_count; ++i)
	{
		const ps2_gs_world_clip_vertex_t *a = &input[i];
		const ps2_gs_world_clip_vertex_t *b = &input[(i + 1) % input_count];
		float da = PS2_GS_WorldClipDistance(a, plane);
		float db = PS2_GS_WorldClipDistance(b, plane);
		int a_inside = da >= 0.0f;
		int b_inside = db >= 0.0f;
		if (a_inside)
		{
			if (output_count >= capacity)
				return -1;
			output[output_count++] = *a;
		}
		if (a_inside != b_inside)
		{
			float fraction = da / (da - db);
			if (output_count >= capacity)
				return -1;
			output[output_count++] = PS2_GS_WorldClipLerp(a, b, fraction);
			*was_clipped = 1;
		}
		else if (!a_inside)
			*was_clipped = 1;
	}
	return output_count;
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_WorldClipPlane
static int PS2_GS_WorldClipPlane(const ps2_gs_world_clip_vertex_t *input,
	int input_count, ps2_gs_world_clip_vertex_t *output, int plane,
	int *was_clipped, int capacity)
{
    PS2_WABegin(WA_CLIP);
    int result = PS2_GS_WorldClipPlane_wa_raw(input, input_count, output, plane, was_clipped, capacity);
    PS2_WAEnd();
    return result;
}
#endif


typedef struct ps2_gs_area_vertex_s
{
	float x, y;
} ps2_gs_area_vertex_t;

static int PS2_GS_AreaInside(const ps2_gs_area_vertex_t *vertex, int plane)
{
	switch (plane)
	{
	case 0: return vertex->x >= r_refdef.fvrectx_adj;
	case 1: return vertex->x <= r_refdef.fvrectright_adj;
	case 2: return vertex->y >= r_refdef.fvrecty_adj;
	default: return vertex->y <= r_refdef.fvrectbottom_adj;
	}
}

static ps2_gs_area_vertex_t PS2_GS_AreaIntersect(
	const ps2_gs_area_vertex_t *a, const ps2_gs_area_vertex_t *b, int plane)
{
	ps2_gs_area_vertex_t out;
	float boundary;
	float fraction;
	if (plane < 2)
	{
		boundary = plane == 0 ? r_refdef.fvrectx_adj :
			r_refdef.fvrectright_adj;
		fraction = (boundary - a->x) / (b->x - a->x);
		out.x = boundary;
		out.y = a->y + (b->y - a->y) * fraction;
	}
	else
	{
		boundary = plane == 2 ? r_refdef.fvrecty_adj :
			r_refdef.fvrectbottom_adj;
		fraction = (boundary - a->y) / (b->y - a->y);
		out.x = a->x + (b->x - a->x) * fraction;
		out.y = boundary;
	}
	return out;
}

static int PS2_GS_WorldScissorVisibilitySafe(surf_t *draw_surface,
	const float *screen_x, const float *screen_y, int vertex_count)
{
	ps2_gs_area_vertex_t clip_a[PS2_GS_WORLD_PROBE_MAX_VERTS + 8];
	ps2_gs_area_vertex_t clip_b[PS2_GS_WORLD_PROBE_MAX_VERTS + 8];
	ps2_gs_area_vertex_t *input = clip_a;
	ps2_gs_area_vertex_t *output = clip_b;
	float polygon_area = 0.0f;
	float visible_area = 0.0f;
	espan_t *span;
	int count = vertex_count;
	int plane;
	int i;

	for (i = 0; i < vertex_count; ++i)
	{
		clip_a[i].x = screen_x[i];
		clip_a[i].y = screen_y[i];
	}
	for (plane = 0; plane < 4 && count >= 3; ++plane)
	{
		int output_count = 0;
		for (i = 0; i < count; ++i)
		{
			const ps2_gs_area_vertex_t *a = &input[i];
			const ps2_gs_area_vertex_t *b = &input[(i + 1) % count];
			int a_inside = PS2_GS_AreaInside(a, plane);
			int b_inside = PS2_GS_AreaInside(b, plane);
			if (a_inside)
				output[output_count++] = *a;
			if (a_inside != b_inside)
				output[output_count++] = PS2_GS_AreaIntersect(a, b, plane);
		}
		count = output_count;
		{
			ps2_gs_area_vertex_t *swap = input;
			input = output;
			output = swap;
		}
	}
	if (count < 3)
		return 0;
	for (i = 0; i < count; ++i)
	{
		int next = (i + 1) % count;
		polygon_area += input[i].x * input[next].y -
			input[next].x * input[i].y;
	}
	polygon_area = fabsf(polygon_area) * 0.5f;
	for (span = draw_surface->spans; span; span = span->pnext)
		visible_area += span->count;

	/* A GS polygon has no depth information for software-only occluders. Keep
	 * it on software when its final edge-scan coverage is materially smaller
	 * than the same polygon clipped to the viewport. The 64-pixel allowance
	 * absorbs raster edge rounding without admitting large hidden regions. */
	return visible_area + 32.0f >= polygon_area * 0.98f;
}

static void PS2_GS_SurfaceCandidate(int brush_capture)
{
	if (brush_capture)
		PS2_GS_BrushCaptureCandidate();
	else
		PS2_GS_WorldBatchCandidate();
}

static void PS2_GS_SurfaceReject(int brush_capture, int reason)
{
	if (brush_capture)
	{
		PS2_GS_BrushCaptureReject();
		return;
	}
	switch (reason)
	{
	case 1: PS2_GS_WorldBatchUVReject(); break;
	case 2: PS2_GS_WorldBatchNearReject(); break;
	case 3: PS2_GS_WorldBatchRangeReject(); break;
	default: PS2_GS_WorldBatchReject(); break;
	}
}

#ifdef PS2_GS_GLQUAKE_POLYGON_PLANES
static void PS2_GS_WorldPolygonPlanes(ps2_gs_screen_vertex_t *vertex,
 int texture_width, int texture_height, int lightmap_pow2_width,
 int lightmap_pow2_height, int texture_min_s, int texture_min_t,
 int mip_level, float s_offset, float t_offset)
{
 /* Evaluate every attribute at the XY that the GS actually receives.
  * Fitting pre-round Q to rounded XY tilts independently clipped coplanar
  * faces. Use the same authoritative planes as the near-span path. */
 float x = ((int)vertex->x - 32768) / 16.0f;
 float y = ((int)vertex->y - 32768) / 16.0f;
 float q = d_ziorigin + x * d_zistepu + y * d_zistepv;
 float mip_factor = (float)(1 << mip_level);
 float raw_s_q = (d_sdivzorigin + x * d_sdivzstepu +
  y * d_sdivzstepv + q * (sadjust / 65536.0f)) * mip_factor +
  q * texture_min_s;
 float raw_t_q = (d_tdivzorigin + x * d_tdivzstepu +
  y * d_tdivzstepv + q * (tadjust / 65536.0f)) * mip_factor +
  q * texture_min_t;
 vertex->q = q;
 vertex->s = raw_s_q / texture_width - q * s_offset;
 vertex->t = raw_t_q / texture_height - q * t_offset;
 vertex->lightmap_s = (raw_s_q - q * texture_min_s + q * 8.0f) /
  (16.0f * lightmap_pow2_width);
 vertex->lightmap_t = (raw_t_q - q * texture_min_t + q * 8.0f) /
  (16.0f * lightmap_pow2_height);
}
#endif

#ifdef PS2_GS_WATER_NEAR_FALLBACK
/* 0: proven absent; 1: normal; 2: project close water; -1: retain Software. */
static int PS2_GS_WaterNearSafe(msurface_t *surface)
{
 ps2_gs_world_clip_vertex_t a[PS2_GS_WORLD_PROBE_MAX_VERTS], b[PS2_GS_WORLD_PROBE_MAX_VERTS];
 ps2_gs_world_clip_vertex_t *input = a, *output = b, *swap;
 ps2_gs_poly_t *poly = surface->ps2_gs_poly;
 int i, plane, count, clipped = 0;
 if (!poly || poly->numverts < 3 || poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS) {
  PS2_WATER_FAILURE(WATER_FAIL_MESH);
  return -1;
 }
 for (i = 0; i < poly->numverts; ++i)
 {
  vec3_t local, transformed;
  VectorSubtract(poly->verts[i].position, r_origin, local); TransformVector(local, transformed);
  memset(&a[i], 0, sizeof(a[i]));
  a[i].x = poly->verts[i].position[0]; a[i].y = poly->verts[i].position[1];
  a[i].z = poly->verts[i].position[2]; a[i].view_z = transformed[2];
  if (!isfinite(a[i].x) || !isfinite(a[i].y) || !isfinite(a[i].z) ||
      !isfinite(transformed[0]) || !isfinite(transformed[1]) || !isfinite(a[i].view_z)) {
   PS2_WATER_FAILURE(WATER_FAIL_PROJECT);
   return -1;
  }
 }
 /* Do not use the native near=5 plane here: Software can draw closer.
  * Only Quake's four common world-space frustum planes prove absence. */
 count = poly->numverts;
 for (plane = 0; plane < 4; ++plane)
 {
  for (i = 0; i < count; ++i)
   if (!isfinite(input[i].x) || !isfinite(input[i].y) || !isfinite(input[i].z) ||
       !isfinite(input[i].view_z) || !isfinite(PS2_GS_WorldClipDistance(&input[i], plane))) {
    PS2_WATER_FAILURE(WATER_FAIL_CLIP);
    return -1;
   }
  count = PS2_GS_WorldClipPlane(input, count, output, plane, &clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
  if (count < 0) { PS2_WATER_FAILURE(WATER_FAIL_CLIP); return -1; }
  for (i = 0; i < count; ++i)
   if (!isfinite(output[i].x) || !isfinite(output[i].y) || !isfinite(output[i].z) ||
       !isfinite(output[i].view_z)) { PS2_WATER_FAILURE(WATER_FAIL_CLIP); return -1; }
  if (count < 3) return 0;
  swap = input; input = output; output = swap;
 }
 /* Only visible geometry matters: vertices clipped out by the common
  * frustum must not force a whole-frame retry. Near truncation is not absence. */
#ifdef PS2_A306W
 /* 2 means the common frustum is safe to project without truncating water. */
 int close = 0;
 for (i = 0; i < count; ++i) {
  if (input[i].view_z < 0.01f) { PS2_WATER_FAILURE(WATER_FAIL_NEAR); return -1; }
  if (input[i].view_z < 5.0f) close = 1;
 }
 return close ? 2 : 1;
#else
 for (i = 0; i < count; ++i)
  if (input[i].view_z < 5.0f) { PS2_WATER_FAILURE(WATER_FAIL_NEAR); return -1; }
 return 1;
#endif
}

#endif

#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
#ifdef PS2_GS_WARP_NATIVE
int D_WarpWaterVisible(msurface_t *face)
{
#ifdef PS2_GS_WATER_NEAR_FALLBACK
	return PS2_GS_WaterNearSafe(face) != 0;
#else
	return 1;
#endif
}
#endif
static int PS2_GS_QueueWaterPolygon(msurface_t *surface,
 const unsigned char *pixels, const float *planes)
{
 ps2_gs_world_clip_vertex_t a[PS2_GS_WORLD_PROBE_MAX_VERTS], b[PS2_GS_WORLD_PROBE_MAX_VERTS];
 ps2_gs_world_clip_vertex_t *input = a, *output = b, *swap;
 ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
 ps2_gs_poly_t *poly = surface->ps2_gs_poly;
 int count, i, plane, clipped = 0;
 float min_s = 1e30f, max_s = -1e30f, min_t = 1e30f, max_t = -1e30f;
 float so, to;
#ifdef PS2_GS_WATER_NEAR_FALLBACK
 int safe;
#endif
 PS2_GS_WorldBatchCandidate();
 #ifdef PS2_GS_WATER_NEAR_FALLBACK
 {
  safe = PS2_GS_WaterNearSafe(surface);
  if (safe == 0) return 1;
  if (safe < 0) goto failed;
 }
 #endif
 if (!poly || poly->numverts < 3 || poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS) {
  PS2_WATER_FAILURE(WATER_FAIL_MESH);
  goto failed;
 }
 for (i = 0; i < poly->numverts; ++i)
 {
  vec3_t local, transformed;
  VectorSubtract(poly->verts[i].position, r_origin, local);
  TransformVector(local, transformed);
  memset(&a[i], 0, sizeof(a[i]));
  a[i].x = poly->verts[i].position[0]; a[i].y = poly->verts[i].position[1];
  a[i].z = poly->verts[i].position[2]; a[i].view_z = transformed[2];
 }
#ifdef PS2_A306W
 if (safe == 2) count = poly->numverts;
 else
#endif
 count = PS2_GS_WorldClipNear(a, poly->numverts, b, &clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
 if (count < 3) { PS2_WATER_FAILURE(WATER_FAIL_CLIP); goto failed; }
 if (clipped) { input = b; output = a; }
 for (plane = 0; plane < 4; ++plane)
 {
  count = PS2_GS_WorldClipPlane(input, count, output, plane, &clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
  if (count < 3) { PS2_WATER_FAILURE(WATER_FAIL_CLIP); goto failed; }
  swap = input; input = output; output = swap;
 }
 for (i = 0; i < count; ++i)
 {
  vec3_t position = {input[i].x, input[i].y, input[i].z}, local, transformed;
  float x, y, q, raw_s, raw_t;
  VectorSubtract(position, r_origin, local); TransformVector(local, transformed);
#ifdef PS2_A306W
  if (safe == 2) {
   if (!(transformed[2] >= 0.01f)) { PS2_WATER_FAILURE(WATER_FAIL_NEAR); goto failed; }
   q = 1.0f / transformed[2];
  } else
#endif
  {
   if (transformed[2] < 4.99f) { PS2_WATER_FAILURE(WATER_FAIL_NEAR); goto failed; }
   q = 1.0f / (transformed[2] < 5 ? 5 : transformed[2]);
  }
  x = xcenter + xscale * transformed[0] * q;
  y = ycenter - yscale * transformed[1] * q;
  if (!isfinite(x) || !isfinite(y) || x < -2047 || x > 2047 || y < -2047 || y > 2047) { PS2_WATER_FAILURE(WATER_FAIL_PROJECT); goto failed; }
  vertices[i].x = PS2_GS_WORLD_COORD(x); vertices[i].y = PS2_GS_WORLD_COORD(y);
  x = ((int)vertices[i].x - 32768) / 16.0f;
  y = ((int)vertices[i].y - 32768) / 16.0f;
  vertices[i].q = planes[0] + x * planes[1] + y * planes[2];
  vertices[i].s = planes[3] + x * planes[4] + y * planes[5];
  vertices[i].t = planes[6] + x * planes[7] + y * planes[8];
  vertices[i].lightmap_s = vertices[i].lightmap_t = 0;
  if (!(vertices[i].q > 0.00000001f) || !isfinite(vertices[i].q) || !isfinite(vertices[i].s) || !isfinite(vertices[i].t)) { PS2_WATER_FAILURE(WATER_FAIL_STQ); goto failed; }
  raw_s = vertices[i].s / vertices[i].q; raw_t = vertices[i].t / vertices[i].q;
  if (raw_s < min_s) min_s = raw_s; if (raw_s > max_s) max_s = raw_s;
  if (raw_t < min_t) min_t = raw_t; if (raw_t > max_t) max_t = raw_t;
 }
 if (max_s - min_s >= 16 || max_t - min_t >= 16) { PS2_WATER_FAILURE(WATER_FAIL_UV); goto failed; }
 so = floorf(min_s); to = floorf(min_t);
 for (i = 0; i < count; ++i) { vertices[i].s -= so * vertices[i].q; vertices[i].t -= to * vertices[i].q; }
 if (!PS2_GS_TurbulentDirectPolygonCapture(pixels, vertices, count)) {
  PS2_WATER_FAILURE(WATER_FAIL_INPUT);
  goto failed;
 }
 return 1;
failed:
 PS2_GS_WorldBatchReject(); PS2_WORLD_FORCE(WFR_WATER); return 0;
}
#endif

#ifdef PS2_GS_WORLD_CLIP_REUSE
/* Scoped to one synchronous native BSP capture; never consumed by brushes. */
typedef struct {
 ps2_gs_world_clip_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
 int count, near_clipped, frustum_clipped;
} ps2_gs_prepared_clip_t;
static ps2_gs_prepared_clip_t *ps2_gs_capture_clip;
#endif

#if defined(PS2_GS_WORLD_ZERO_SPAN_FACES) || defined(PS2_WORLD_SCAN_BYPASS)
static int PS2_GS_ZeroSpanPolygonVisible(msurface_t *surface)
{
 /* Clipping a convex face can add one vertex per plane. Intermediate
  * results may be larger than the final visible polygon. */
#ifdef PS2_A312C
 enum { capacity = PS2_GS_WORLD_PROBE_MAX_VERTS + 5 };
#else
 enum { capacity = PS2_GS_WORLD_PROBE_MAX_VERTS };
#endif
 ps2_gs_world_clip_vertex_t a[capacity], b[capacity];
 ps2_gs_world_clip_vertex_t *input = a, *output = b, *swap;
 ps2_gs_poly_t *poly = surface->ps2_gs_poly;
 int i, plane, count, clipped = 0;
 if (!poly || poly->numverts < 3 || poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS) return -1;
 for (i = 0; i < poly->numverts; ++i)
 {
  vec3_t local, transformed;
  VectorSubtract(poly->verts[i].position, r_origin, local);
#ifdef PS2_A318B
  /* Only the forward component is used before clipping. */
  transformed[2] = DotProduct(local, vpn);
  if (!(transformed[2] - 5.0f >= 0.0f)) clipped = 1;
  if (!ps2_gs_capture_clip) memset(&a[i], 0, sizeof(a[i]));
#else
  TransformVector(local, transformed);
  memset(&a[i], 0, sizeof(a[i]));
#endif
  a[i].x = poly->verts[i].position[0]; a[i].y = poly->verts[i].position[1];
  a[i].z = poly->verts[i].position[2]; a[i].view_z = transformed[2];
 }
 #ifdef PS2_GS_WORLD_CLIP_REUSE
 if (ps2_gs_capture_clip) {
  for (i = 0; i < poly->numverts; ++i) {
   a[i].s = poly->verts[i].texcoord[0]; a[i].t = poly->verts[i].texcoord[1];
   a[i].lightmap_s = poly->verts[i].lightmapcoord[0];
   a[i].lightmap_t = poly->verts[i].lightmapcoord[1];
  }
 }
#endif
#ifdef PS2_A318B
 count = poly->numverts;
 if (clipped)
#endif
  count = PS2_GS_WorldClipNear(a, poly->numverts, b, &clipped, capacity);
 if (count < 3) return count < 0 ? -1 : 0;
 #ifdef PS2_GS_WORLD_CLIP_REUSE
 if (ps2_gs_capture_clip) ps2_gs_capture_clip->near_clipped = clipped;
#endif
 if (clipped) { input = b; output = a; }
 clipped = 0;
 for (plane = 0; plane < 4; ++plane)
 {
#ifdef PS2_A318B
  /* Test the current polygon, including intersections from prior planes.
   * An all-inside pass would just copy it without changing the order. */
  for (i = 0; i < count; ++i)
   if (!(PS2_GS_WorldClipDistance(&input[i], plane) >= 0.0f)) break;
  if (i == count) continue;
#endif
  count = PS2_GS_WorldClipPlane(input, count, output, plane, &clipped, capacity);
  if (count < 3) return count < 0 ? -1 : 0;
  swap = input; input = output; output = swap;
 }
#ifdef PS2_GS_WORLD_CLIP_REUSE
 if (count > PS2_GS_WORLD_PROBE_MAX_VERTS) return -1;
 if (ps2_gs_capture_clip) {
  ps2_gs_capture_clip->count = count;
  ps2_gs_capture_clip->frustum_clipped = clipped;
  memcpy(ps2_gs_capture_clip->vertices, input, count * sizeof(*input));
 }
#endif
 return 1;
}
#endif

#ifdef PS2_GS_UNSUPPORTED_FACE_CULL
/* Absence only: unsupported visible or uncertain faces still force Software.
 * Use the shared frustum clipper (not the native near plane), with explicit
 * finite checks so NaN/overflow cannot be mistaken for an empty polygon. */
static int PS2_GS_UnsupportedPolygonVisible(msurface_t *surface)
{
 ps2_gs_world_clip_vertex_t a[PS2_GS_WORLD_PROBE_MAX_VERTS], b[PS2_GS_WORLD_PROBE_MAX_VERTS];
 ps2_gs_world_clip_vertex_t *input = a, *output = b, *swap;
 ps2_gs_poly_t *poly = surface->ps2_gs_poly;
 int i, plane, count, clipped = 0;
 if (!poly || poly->numverts < 3 || poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS) return -1;
 for (i = 0; i < poly->numverts; ++i)
 {
  vec3_t local, transformed;
  VectorSubtract(poly->verts[i].position, r_origin, local); TransformVector(local, transformed);
  memset(&a[i], 0, sizeof(a[i]));
  a[i].x = poly->verts[i].position[0]; a[i].y = poly->verts[i].position[1];
  a[i].z = poly->verts[i].position[2]; a[i].view_z = transformed[2];
  if (!isfinite(a[i].x) || !isfinite(a[i].y) || !isfinite(a[i].z) ||
      !isfinite(transformed[0]) || !isfinite(transformed[1]) || !isfinite(a[i].view_z)) return -1;
 }
 /* Do not use the native near=5 plane here: Software can draw closer.
  * Only Quake's four common world-space frustum planes prove absence. */
 count = poly->numverts;
 for (plane = 0; plane < 4; ++plane)
 {
  for (i = 0; i < count; ++i)
   if (!isfinite(input[i].x) || !isfinite(input[i].y) || !isfinite(input[i].z) ||
       !isfinite(input[i].view_z) || !isfinite(PS2_GS_WorldClipDistance(&input[i], plane))) return -1;
  count = PS2_GS_WorldClipPlane(input, count, output, plane, &clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
  if (count < 0) return -1;
  for (i = 0; i < count; ++i)
   if (!isfinite(output[i].x) || !isfinite(output[i].y) || !isfinite(output[i].z) ||
       !isfinite(output[i].view_z)) return -1;
  if (count < 3) return 0;
  swap = input; input = output; output = swap;
 }
 return 1;
}
#endif

#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_ConsiderWorldSurface PS2_GS_ConsiderWorldSurface_wa_raw
#endif
static int PS2_GS_ConsiderWorldSurface(surf_t *draw_surface,
	msurface_t *surface, texture_t *texture, int texture_slot,
	int brush_capture, const vec3_t projection_origin,
	const void *batch_texture_key, int batch_texture_width,
	int batch_texture_height, const unsigned char *batch_texture_pixels)
{
	ps2_gs_poly_t *poly = surface->ps2_gs_poly;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
	ps2_gs_world_clip_vertex_t clip_a[PS2_GS_WORLD_PROBE_MAX_VERTS];
	ps2_gs_world_clip_vertex_t clip_b[PS2_GS_WORLD_PROBE_MAX_VERTS];
	ps2_gs_world_clip_vertex_t *clip_input = clip_a;
	ps2_gs_world_clip_vertex_t *clip_output = clip_b;
	float min_s = 999999.0f;
	float min_t = 999999.0f;
	float max_s = -999999.0f;
	float max_t = -999999.0f;
	float projected_x[PS2_GS_WORLD_PROBE_MAX_VERTS];
	float projected_y[PS2_GS_WORLD_PROBE_MAX_VERTS];
	float s_offset;
	float t_offset;
	int lightmap_width = (surface->extents[0] >> 4) + 1;
	int lightmap_height = (surface->extents[1] >> 4) + 1;
	int lightmap_pow2_width = 1;
	int lightmap_pow2_height = 1;
	int lightmap_scales[MAXLIGHTMAPS];
	int vertex_count;
	int was_clipped = 0;
	int was_near_clipped = 0;
	int was_frustum_clipped = 0;
	int depth_safe;
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	int use_brush_spans;
	#endif
	int plane;
	int i;

#ifdef PS2_A307P
	unsigned prep_start = AP_Now();
#endif
	PS2_GS_SurfaceCandidate(brush_capture);
	if (!poly || poly->numverts < 3 ||
		poly->numverts >
        #ifdef PS2_NATIVE_WORLD_VERTEX_LIMIT
        /* Native BSP capture owns 24-entry GS arrays. MAXVERTS belongs to
         * the Software rasterizer and must not reject their 17..24 vertices. */
        (brush_capture ? MAXVERTS : PS2_GS_WORLD_PROBE_MAX_VERTS)
        #else
        MAXVERTS
        #endif
        )
	{
		PS2_WORLD_SURFACE_REJECT(WSR_MESH, brush_capture);
		PS2_GS_SurfaceReject(brush_capture, 0);
		return 0;
	}

	for (i = 0; i < poly->numverts; ++i)
	{
		vec3_t local;
		vec3_t transformed;

        #ifdef PS2_GS_WORLD_CLIP_REUSE
        if (!ps2_gs_capture_clip || brush_capture)
        #endif
        {
		VectorSubtract(poly->verts[i].position, projection_origin, local);
		TransformVector(local, transformed);
		/* Clip in world space against Quake's own transformed frustum planes,
		 * exactly like R_RenderPoly. */
		clip_a[i].x = poly->verts[i].position[0];
		clip_a[i].y = poly->verts[i].position[1];
		clip_a[i].z = poly->verts[i].position[2];
		clip_a[i].view_z = transformed[2];
		clip_a[i].s = poly->verts[i].texcoord[0];
		clip_a[i].t = poly->verts[i].texcoord[1];
		clip_a[i].lightmap_s = poly->verts[i].lightmapcoord[0];
		clip_a[i].lightmap_t = poly->verts[i].lightmapcoord[1];
        }
		if (poly->verts[i].texcoord[0] < min_s)
			min_s = poly->verts[i].texcoord[0];
		if (poly->verts[i].texcoord[1] < min_t)
			min_t = poly->verts[i].texcoord[1];
		if (poly->verts[i].texcoord[0] > max_s)
			max_s = poly->verts[i].texcoord[0];
		if (poly->verts[i].texcoord[1] > max_t)
			max_t = poly->verts[i].texcoord[1];
	}
	/* The direct GS base-texture path has only been validated for at most
	 * sixteen repeats per polygon axis.  A29Q accidentally removed this guard
	 * while expanding geometric coverage, exposing unstable large ST ranges.
	 * Keep those surfaces software-owned until texture-coordinate rebasing or
	 * subdivision is implemented. */
	if (max_s - min_s >= 16.0f || max_t - min_t >= 16.0f)
	{
		PS2_WORLD_SURFACE_REJECT(WSR_UV, brush_capture);
		PS2_GS_SurfaceReject(brush_capture, 1);
		return 0;
	}
	/* Build a complete diagnostic polygon before projection. Generated near or
	 * frustum vertices are retained for atomic-layer validation but are never
	 * submitted by the conservative A37Z depth bridge. */
    #ifdef PS2_GS_WORLD_CLIP_REUSE
    if (ps2_gs_capture_clip && !brush_capture) {
        vertex_count = ps2_gs_capture_clip->count;
        memcpy(clip_a, ps2_gs_capture_clip->vertices, vertex_count * sizeof(*clip_a));
        was_near_clipped = ps2_gs_capture_clip->near_clipped;
        was_frustum_clipped = ps2_gs_capture_clip->frustum_clipped;
        was_clipped = was_near_clipped || was_frustum_clipped;
    } else
    #endif
    {
	vertex_count = PS2_GS_WorldClipNear(clip_a, poly->numverts, clip_b,
		&was_near_clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
	if (vertex_count < 3)
	{
		PS2_WORLD_SURFACE_REJECT(WSR_NEAR_CLIP, brush_capture);
		PS2_GS_SurfaceReject(brush_capture, 2);
		return 0;
	}
	if (was_near_clipped)
	{
		clip_input = clip_b;
		clip_output = clip_a;
		was_clipped = 1;
	}
	for (plane = 0; plane < 4; ++plane)
	{
		ps2_gs_world_clip_vertex_t *swap;
		int output_count = PS2_GS_WorldClipPlane(clip_input,
			vertex_count, clip_output, plane, &was_frustum_clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
		if (output_count < 3)
		{
			PS2_WORLD_SURFACE_REJECT(WSR_FRUSTUM_CLIP, brush_capture);
		PS2_GS_SurfaceReject(brush_capture, 3);
			return 0;
		}
		vertex_count = output_count;
		swap = clip_input;
		clip_input = clip_output;
		clip_output = swap;
	}
	if (was_frustum_clipped)
		was_clipped = 1;
    }
	#ifdef PS2_GS_NEAR_COLOR_GUARD
	/* A77N: a camera-close face can expand to nearly the whole viewport after
	 * near clipping while Quake's final spans expose only part of it. Until the
	 * ordinary-world path has exact span clipping, retain the deferred Software
	 * colour layer for the complete frame instead of submitting that polygon. */
	if (was_near_clipped)
	{
		#if defined(PS2_GS_WORLD_NEAR_POLYGONS)
		/* A206N: keep the clipped convex polygon on the same GS grid as
		 * its neighbours; integer Software spans have a different boundary. */
		#elif defined(PS2_GS_WORLD_NEAR_SPAN_FALLBACK)
		/* A150N: A149W already walks the exact Software spans to produce
		 * authoritative alias Z. Keep the near-clipped surface eligible here;
		 * the queue selection below submits only those final visible spans. */
		#else
		PS2_WORLD_SURFACE_REJECT(WSR_NEAR_GUARD, brush_capture);
		PS2_GS_SurfaceReject(brush_capture, 2);
		return 0;
		#endif
	}
	#endif

	s_offset = floorf(min_s);
	t_offset = floorf(min_t);
	while (lightmap_pow2_width < lightmap_width)
		lightmap_pow2_width <<= 1;
	while (lightmap_pow2_height < lightmap_height)
		lightmap_pow2_height <<= 1;
#ifdef PS2_SCENE_BENCH
    unsigned scene_project_start = brush_capture ? 0 : PS2_ScenePrepStart();
#endif
#ifdef PS2_A305P
	unsigned ap_project = AP_Now();
#ifdef PS2_A307P
	if (ap_stage == AP_BSP && !brush_capture) {
		ap_row[AP_PREPROJECT] += ap_project - prep_start;
		ap_row[AP_VERTICES] += vertex_count;
	}
#endif
#endif
	for (i = 0; i < vertex_count; ++i)
	{
		vec3_t world_position;
		vec3_t local;
		vec3_t transformed;
		float inverse_z;
		float s = clip_input[i].s - s_offset;
		float t = clip_input[i].t - t_offset;
		float screen_x;
		float screen_y;
		world_position[0] = clip_input[i].x;
		world_position[1] = clip_input[i].y;
		world_position[2] = clip_input[i].z;
		VectorSubtract(world_position, projection_origin, local);
		TransformVector(local, transformed);
		if (transformed[2] < 4.99f)
		{
			PS2_WORLD_SURFACE_REJECT(WSR_PROJECT_DEPTH, brush_capture);
#ifdef PS2_A305P
			ap_row[AP_PROJECT] += AP_Now() - ap_project;
#endif
		PS2_GS_SurfaceReject(brush_capture, 2);
#ifdef PS2_SCENE_BENCH
            if (!brush_capture) PS2_ScenePrepEnd(SCENE_PROJECT, scene_project_start);
#endif
			return 0;
		}
		if (transformed[2] < 5.0f)
			transformed[2] = 5.0f;
		inverse_z = 1.0f / transformed[2];
		screen_x = xcenter + xscale * transformed[0] * inverse_z;
		screen_y = ycenter - yscale * transformed[1] * inverse_z;
		projected_x[i] = screen_x;
		projected_y[i] = screen_y;
		if (screen_x < -2047.0f || screen_x > 2047.0f ||
			screen_y < -2047.0f || screen_y > 2047.0f)
		{
			PS2_WORLD_SURFACE_REJECT(WSR_PROJECT_XY, brush_capture);
#ifdef PS2_A305P
			ap_row[AP_PROJECT] += AP_Now() - ap_project;
#endif
		PS2_GS_SurfaceReject(brush_capture, 3);
#ifdef PS2_SCENE_BENCH
            if (!brush_capture) PS2_ScenePrepEnd(SCENE_PROJECT, scene_project_start);
#endif
			return 0;
		}
		if (screen_x < r_refdef.fvrectx_adj ||
			screen_x > r_refdef.fvrectright_adj ||
			screen_y < r_refdef.fvrecty_adj ||
			screen_y > r_refdef.fvrectbottom_adj)
			was_clipped = 1;
		#ifdef PS2_GS_WORLD_BATCH
		vertices[i].x = PS2_GS_WORLD_COORD(screen_x);
		vertices[i].y = PS2_GS_WORLD_COORD(screen_y);
		#else
		vertices[i].x = (unsigned short)(screen_x * 16.0f);
		vertices[i].y = (unsigned short)(screen_y * 16.0f);
		#endif
		vertices[i].q = inverse_z;
		/* GS interpolates S, T and Q, then samples at S/Q and T/Q. */
		#if defined(PS2_GS_WORLD_SURFACE_CACHE) && !defined(PS2_GS_GLQUAKE_WORLD)
		if (!brush_capture)
		{
			float cache_s_bias = sadjust / 65536.0f;
			float cache_t_bias = tadjust / 65536.0f;
			vertices[i].s = (d_sdivzorigin + screen_x * d_sdivzstepu +
				screen_y * d_sdivzstepv + inverse_z * cache_s_bias) /
				batch_texture_width;
			vertices[i].t = (d_tdivzorigin + screen_x * d_tdivzstepu +
				screen_y * d_tdivzstepv + inverse_z * cache_t_bias) /
				batch_texture_height;
		}
		else
		#endif
		{
		vertices[i].s = s * vertices[i].q;
		vertices[i].t = t * vertices[i].q;
		}
		vertices[i].lightmap_s = clip_input[i].lightmap_s *
			lightmap_width / lightmap_pow2_width * vertices[i].q;
		vertices[i].lightmap_t = clip_input[i].lightmap_t *
			lightmap_height / lightmap_pow2_height * vertices[i].q;
		#ifdef PS2_GS_GLQUAKE_POLYGON_PLANES
		if (!brush_capture)
			PS2_GS_WorldPolygonPlanes(&vertices[i], batch_texture_width,
				batch_texture_height, lightmap_pow2_width, lightmap_pow2_height,
				surface->texturemins[0], surface->texturemins[1], miplevel,
				s_offset, t_offset);
		#endif
	}
#ifdef PS2_SCENE_BENCH
    if (!brush_capture) PS2_ScenePrepEnd(SCENE_PROJECT, scene_project_start);
#endif
#ifdef PS2_A305P
	unsigned projected_ticks = AP_Now() - ap_project;
	ap_row[AP_PROJECT] += projected_ticks;
#ifdef PS2_A307P
	if (ap_stage == AP_BSP && !brush_capture) ap_row[AP_BSP_PROJECT] += projected_ticks;
#endif
#endif
	/* Atomic-frame eligibility and mixed-renderer depth safety are different
	 * properties. Boundary or partially occluded polygons are valid members of
	 * a complete GS BSP layer, where every opaque polygon shares one Z buffer.
	 * The temporary A37Z bridge must remain conservative because its occluders
	 * are still software-only. Queue the complete builder entry, but mark only
	 * the safe subset for depth drawing in the current hybrid. */
	depth_safe = !was_near_clipped && !was_frustum_clipped &&
		!was_clipped &&
		PS2_GS_WorldScissorVisibilitySafe(draw_surface,
			projected_x, projected_y, vertex_count);
	#if defined(PS2_GS_BRUSH_SPAN_GUARD) && \
		!defined(PS2_GS_BRUSH_SPAN_CLIP)
	/* Moving brush faces can be only partly represented by the final Software
	 * edge spans. Submitting the complete convex face in that case exposes
	 * colour which the Software visibility pass deliberately removed. */
	if (brush_capture && !depth_safe)
	{
		PS2_WORLD_SURFACE_REJECT(WSR_OTHER_FIRST, brush_capture);
		PS2_GS_SurfaceReject(brush_capture, 3);
		return 0;
	}
	#endif
	for (i = 0; i < MAXLIGHTMAPS; ++i)
		lightmap_scales[i] = surface->styles[i] == 255 ? 0 :
			d_lightstylevalue[surface->styles[i]];

	if (brush_capture)
	{
		#ifdef PS2_GS_BRUSH_COLOR_COMPARE
		int brush_ready;
		#ifdef PS2_GS_BRUSH_SPAN_CLIP
		use_brush_spans = !depth_safe;
		#ifdef PS2_GS_BRUSH_ALL_SPANS
		use_brush_spans = 1;
		#endif
		if (use_brush_spans)
			brush_ready = PS2_GS_BrushSpanBatchAdd(texture_slot, batch_texture_key,
				batch_texture_width, batch_texture_height,
				batch_texture_pixels,
				lightmap_width, lightmap_height, surface->samples,
				surface->styles, lightmap_scales, r_refdef.ambientlight,
				surface->dlightframe == r_framecount, surface,
				vertices, vertex_count, was_clipped, draw_surface->spans,
				miplevel, s_offset, t_offset,
				d_sdivzstepu, d_sdivzstepv, d_sdivzorigin,
				d_tdivzstepu, d_tdivzstepv, d_tdivzorigin,
				d_zistepu, d_zistepv, d_ziorigin,
				sadjust, tadjust, surface->texturemins[0],
				surface->texturemins[1]);
		else
		#endif
		brush_ready = PS2_GS_BrushBatchAdd(texture_slot, batch_texture_key,
			batch_texture_width, batch_texture_height, batch_texture_pixels,
			lightmap_width, lightmap_height, surface->samples,
			surface->styles, lightmap_scales, r_refdef.ambientlight,
			surface->dlightframe == r_framecount,
			surface,
			vertices, vertex_count, was_clipped, depth_safe);
		#else
		PS2_GS_BrushCaptureReady(vertices, vertex_count,
			batch_texture_width, batch_texture_height);
		#endif
		/* Comparison profiles retain the Software underlay. A92O may instead
		 * return ownership after a validated warm-up frame; presentation still
		 * requires the complete current GS layer to pass final validation. */
		#if defined(PS2_GS_SOFTWARE_COLOR_DEFER) || \
			defined(PS2_GS_SPAN_COLOR_OWNERSHIP)
		return brush_ready;
		#else
		return 0;
		#endif
	}

	#ifdef PS2_GS_WORLD_BATCH
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	/* A91W promotes an occluded/scissored world face only through the exact
	 * horizontal spans which survived Quake's Software edge visibility pass.
	 * Safe faces keep the cheaper full polygon path. A141P retires this bridge
	 * for ordinary BSP once the complete atomic GS layer is available: shared
	 * depth resolves its full polygons without scanline-fragment seams. */
	#if !defined(PS2_GS_WORLD_FULL_POLYGONS) || \
		(defined(PS2_GS_WORLD_NEAR_SPAN_FALLBACK) && \
		 !defined(PS2_GS_WORLD_NEAR_POLYGONS))
	if (!depth_safe
		#ifdef PS2_GS_WORLD_NEAR_SPAN_FALLBACK
		&& was_near_clipped
		#endif
		)
		{ int ready = PS2_GS_WorldSpanBatchAdd(texture_slot, batch_texture_key,
			batch_texture_width, batch_texture_height,
			batch_texture_pixels,
			lightmap_width, lightmap_height, surface->samples,
			surface->styles, lightmap_scales, r_refdef.ambientlight,
			surface->dlightframe == r_framecount, surface,
			vertices, vertex_count, was_clipped, draw_surface->spans,
			miplevel, s_offset, t_offset,
			d_sdivzstepu, d_sdivzstepv, d_sdivzorigin,
			d_tdivzstepu, d_tdivzstepv, d_tdivzorigin,
			d_zistepu, d_zistepv, d_ziorigin,
			sadjust, tadjust, surface->texturemins[0],
			surface->texturemins[1]);
		  if (!ready) PS2_WORLD_SURFACE_REJECT(WSR_SPANS, brush_capture);
		  return ready; }
	#endif
	#endif
	{
#ifdef PS2_A307P
	unsigned batch_start = AP_Now();
#endif
	  int ready = PS2_GS_WorldBatchAdd(texture_slot, batch_texture_key,
		batch_texture_width, batch_texture_height, batch_texture_pixels,
		lightmap_width, lightmap_height, surface->samples,
		surface->styles, lightmap_scales, r_refdef.ambientlight,
		surface->dlightframe == r_framecount,
		surface,
		vertices, vertex_count, was_clipped,
		#ifdef PS2_GS_WORLD_FULL_DEPTH
		/* A142G: the retired world-span path passed !brush here, so every
		 * ordinary BSP fragment participated in the atomic GS Z layer. Full
		 * polygons must retain that classification; depth_safe only described
		 * whether the old Software visibility spans could be bypassed. */
		1
		#else
		depth_safe
		#endif
		);
#ifdef PS2_A307P
	  if (ap_stage == AP_BSP && !brush_capture) ap_row[AP_BATCH] += AP_Now() - batch_start;
#endif
	  if (!ready) PS2_WORLD_SURFACE_REJECT(WSR_BATCH, brush_capture);
	  return ready; }
	#else
	PS2_GS_WorldProbeConsider(texture_slot, batch_texture_key,
		batch_texture_width, batch_texture_height,
		vertices, vertex_count, 1.0f);
	PS2_WORLD_SURFACE_REJECT(WSR_PROBE, brush_capture);
	return 0;
	#endif
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_ConsiderWorldSurface
static int PS2_GS_ConsiderWorldSurface(surf_t *draw_surface,
	msurface_t *surface, texture_t *texture, int texture_slot,
	int brush_capture, const vec3_t projection_origin,
	const void *batch_texture_key, int batch_texture_width,
	int batch_texture_height, const unsigned char *batch_texture_pixels)
{
    PS2_WABegin(WA_PROJECT);
    int result = PS2_GS_ConsiderWorldSurface_wa_raw(draw_surface, surface, texture, texture_slot, brush_capture, projection_origin, batch_texture_key, batch_texture_width, batch_texture_height, batch_texture_pixels);
    PS2_WAEnd();
    return result;
}
#endif


#if defined(PS2_GS_TURBULENT_DIRECT) && !defined(PS2_GS_TURBULENT_DEPTH_FIX)
static void PS2_GS_ConsiderTurbulentSurface(surf_t *draw_surface,
	msurface_t *surface, const unsigned char *base_pixels)
{
	ps2_gs_poly_t *poly = surface->ps2_gs_poly;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
	espan_t *span;
	float area = 0.0f;
	float visible_area = 0.0f;
	int i;
	if (!poly || !base_pixels || poly->numverts < 3 ||
		poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS)
		return;
	for (i = 0; i < poly->numverts; ++i)
	{
		vec3_t local, transformed;
		float screen_x, screen_y, inverse_z;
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
		vertices[i].s = poly->verts[i].texcoord[0] * inverse_z;
		vertices[i].t = poly->verts[i].texcoord[1] * inverse_z;
		vertices[i].lightmap_s = vertices[i].lightmap_t = 0.0f;
	}
	area = 0.0f;
	for (i = 0; i < poly->numverts; ++i)
	{
		int next = (i + 1) % poly->numverts;
		area += (vertices[i].x / 16.0f) * (vertices[next].y / 16.0f) -
			(vertices[next].x / 16.0f) * (vertices[i].y / 16.0f);
	}
	area = fabsf(area) * 0.5f;
	if (area < 64.0f)
		return;
	for (span = draw_surface->spans; span; span = span->pnext)
		visible_area += span->count;
	/* Avoid replacing surfaces whose convex polygon is materially occluded. */
	if (visible_area < area * 0.95f)
		return;
	PS2_GS_TurbulentCapture(base_pixels, vertices, poly->numverts);
}
#endif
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

#include "ps2_frame_profile.h"
#include "ps2_world_lazy.h"
#ifdef PS2_SCAN_WORK_PROFILE
double ps2_scan_capture_time, ps2_scan_journal_time,
ps2_scan_edges_time, ps2_scan_audio_time;
#endif
#ifdef PS2_EDGE_WORK_PROFILE
double ps2_edge_parts[EP_BUCKETS];
#endif
#ifdef PS2_COLOR_PROFILE
double ps2_color_parts[CP_BUCKETS];
#define PS2_TIME_COLOR(kind, call) \
	do { \
		float start = Sys_FloatTime (); \
		float elapsed; \
		call; \
		elapsed = Sys_FloatTime () - start; \
		ps2_surface_color_time += elapsed; \
		ps2_color_parts[kind] += elapsed; \
	} while (0)
#else
#define PS2_TIME_COLOR(kind, call) PS2_TIME_SURFACE(ps2_surface_color_time, call)
#endif

#ifdef PS2_GS_WORLD_LAZY_COLOR
#ifdef PS2_LAZY_PROFILE
double ps2_lp_time[3], ps2_lp_sum[LP_BUCKETS];
unsigned ps2_lp_count[LP_BUCKETS];
#endif
#define LAZY_SURFACES 128
#ifndef PS2_LAZY_SPAN_CAPACITY
#define PS2_LAZY_SPAN_CAPACITY 1024
#endif
#define LAZY_SPANS PS2_LAZY_SPAN_CAPACITY
_Static_assert(LAZY_SPANS > 0 && LAZY_SPANS <= 32767,
	"lazy span capacity must fit row-index short links");
unsigned char ps2_lazy_mask[PS2_LAZY_PIXELS / 8];
int ps2_lazy_raster, ps2_lazy_active;
typedef struct {
	msurface_t *face;
	int mip, first, count;
	float su,sv,so,tu,tv,to,zu,zv,zo;
	fixed16_t sa,ta,se,te;
} lazy_surface_t;
static lazy_surface_t lazy_surfaces[LAZY_SURFACES];
static espan_t lazy_spans[LAZY_SPANS];
static int lazy_surface_count, lazy_span_count;
#ifdef PS2_WORLD_DEFER_PROFILE
unsigned ps2_wdp_faces[WDP_BUCKETS], ps2_wdp_pixels[WDP_BUCKETS];
double ps2_wdp_time[WDP_BUCKETS];
static int ps2_wdp_reason;
static void D_PS2_DeferProfileFace(surf_t *s, int reason)
{
	espan_t *span;
	ps2_wdp_faces[reason]++;
	for (span = s->spans; span; span = span->pnext)
		ps2_wdp_pixels[reason] += span->count;
}
#endif
#ifdef PS2_GS_LAZY_VALUE_FILTER
static unsigned char lazy_value_rows[LAZY_SPANS];
#endif
#ifdef PS2_GS_LAZY_MASK_FILL
/* Set only [offset, offset + count). Preserve both partial boundary bytes. */
static void lazy_mask_range(int offset, int count)
{
	int bytes;
	if ((offset & 7) && count > 0)
	{
		int n = 8 - (offset & 7);
		if (n > count) n = count;
		ps2_lazy_mask[offset >> 3] |= ((1u << n) - 1) << (offset & 7);
		offset += n;
		count -= n;
	}
	bytes = count >> 3;
	if (bytes)
	{
		memset(ps2_lazy_mask + (offset >> 3), 0xff, bytes);
		offset += bytes << 3;
		count &= 7;
	}
	if (count) ps2_lazy_mask[offset >> 3] |= (1u << count) - 1;
}
#endif
#ifdef PS2_GS_LAZY_ROW_INDEX
/* Scratch index for one surface. Keep distinct spans on a row distinct: a
 * min/max union would incorrectly admit gaps between visible fragments. */
static short lazy_row_head[256], lazy_row_next[LAZY_SPANS];
static espan_t *lazy_row_span[LAZY_SPANS];
#endif

void D_PS2_LazyBegin(void)
{
#ifdef PS2_SCAN_WORK_PROFILE
	ps2_scan_capture_time = ps2_scan_journal_time = 0;
	ps2_scan_edges_time = ps2_scan_audio_time = 0;
#endif
#ifdef PS2_EDGE_WORK_PROFILE
	memset(ps2_edge_parts, 0, sizeof(ps2_edge_parts));
#endif
#ifdef PS2_WORLD_DEFER_PROFILE
	memset(ps2_wdp_faces, 0, sizeof(ps2_wdp_faces));
	memset(ps2_wdp_pixels, 0, sizeof(ps2_wdp_pixels));
	memset(ps2_wdp_time, 0, sizeof(ps2_wdp_time));
#endif
#ifdef PS2_LAZY_PROFILE
	memset(ps2_lp_time, 0, sizeof(ps2_lp_time));
	memset(ps2_lp_count, 0, sizeof(ps2_lp_count));
#endif
	memset(ps2_lazy_mask, 0, sizeof(ps2_lazy_mask));
	lazy_surface_count = lazy_span_count = 0;
	ps2_lazy_active = ps2_lazy_raster = 0;
}

static int lazy_row_covers(espan_t *spans, int y, int left, int right)
{
#ifdef PS2_GS_LAZY_ROW_INDEX
	int index;
	if ((unsigned)y >= 256) return 0;
	for (index = lazy_row_head[y]; index >= 0; index = lazy_row_next[index])
	{
		espan_t *span = lazy_row_span[index];
		if (span->u <= left && span->u + span->count >= right) return 1;
	}
#else
	for (; spans; spans = spans->pnext)
		if (spans->v == y && spans->u <= left &&
			spans->u + spans->count >= right) return 1;
#endif
	return 0;
}

static int D_PS2_LazyQueue(surf_t *s, msurface_t *face, int mip)
{
	espan_t *span;
	lazy_surface_t *record;
	int count = 0, useful = 0;
#ifdef PS2_WORLD_DEFER_PROFILE
	ps2_wdp_reason = WDP_OTHER;
#endif
#ifdef PS2_GS_LAZY_VALUE_FILTER
	int value_pixels = 0, value_index = 0;
#endif
#ifdef PS2_LAZY_REJECT_PROFILE
	int wide = 0;
#endif
#ifdef PS2_LAZY_PROFILE
	ps2_lp_count[LP_TRIED]++;
#endif
	if (s->insubmodel || r_dowarp || key_dest != key_game ||
		d_drawspans != D_DrawSpans8 || vid.width > 640 || vid.height > 256 ||
		screenwidth != vid.width || vid.width <= 0 || vid.height <= 0 ||
		lazy_surface_count >= LAZY_SURFACES) {
#ifdef PS2_WORLD_DEFER_PROFILE
		/* Conditions are evaluated in production rejection order. */
		if (s->insubmodel) ps2_wdp_reason = WDP_BRUSH;
		else if (!r_dowarp && key_dest == key_game &&
			d_drawspans == D_DrawSpans8 && vid.width <= 640 && vid.height <= 256 &&
			screenwidth == vid.width && vid.width > 0 && vid.height > 0 &&
			lazy_surface_count >= LAZY_SURFACES)
			ps2_wdp_reason = WDP_FACE_CAP;
#endif
#ifdef PS2_LAZY_PROFILE
		if (lazy_surface_count >= LAZY_SURFACES) ps2_lp_count[LP_CAPACITY]++;
#ifdef PS2_LAZY_REJECT_PROFILE
		else ps2_lp_count[LP_UNSUPPORTED]++;
#endif
#endif
		return 0;
	}
	for (span = s->spans; span; span = span->pnext)
	{
		++count;
		if (span->u < 0 || span->v < 0 || span->v >= vid.height ||
			span->count <= 0 || span->u + span->count > vid.width) {
#ifdef PS2_LAZY_REJECT_PROFILE
			ps2_lp_count[LP_UNSUPPORTED]++;
#endif
			return 0;
		}
	}
#ifdef PS2_LAZY_REJECT_PROFILE
	ps2_lp_count[LP_SPANS] += count;
#endif
	if (count > LAZY_SPANS - lazy_span_count) {
#ifdef PS2_WORLD_DEFER_PROFILE
		ps2_wdp_reason = WDP_SPAN_CAP;
#endif
#ifdef PS2_LAZY_PROFILE
		ps2_lp_count[LP_CAPACITY]++;
#endif
		return 0;
	}
#ifdef PS2_GS_WORLD_FULL_COLOR_DEFER
	/* The journal owns every omitted pixel, including short/boundary spans.
	 * Validate capacity before changing the mask: rejection keeps Software. */
	if (!count) return 0;
	for (span = s->spans; span; span = span->pnext)
		lazy_mask_range(span->v * screenwidth + span->u, span->count);
#else
	/* Keep at least one full raster block at both horizontal ends, and
	 * complete rows along horizontal boundaries/holes. Only interior blocks
	 * with coverage on both adjacent rows may omit texel writes. */
#ifdef PS2_GS_LAZY_ROW_INDEX
	{
		int index = 0;
		memset(lazy_row_head, 0xff, sizeof(lazy_row_head));
		for (span = s->spans; span; span = span->pnext, ++index)
		{
			lazy_row_span[index] = span;
			lazy_row_next[index] = lazy_row_head[span->v];
			lazy_row_head[span->v] = index;
		}
	}
#endif
	for (span = s->spans; span; span = span->pnext)
	{
		#ifdef PS2_GS_LAZY_EDGE4
		int left = span->u + 4, right = span->u + span->count - 4;
		const int minimum = 8;
#else
		int left = span->u + 16, right = span->u + span->count - 16;
		const int minimum = 16;
#endif
#ifdef PS2_LAZY_REJECT_PROFILE
		if (right - left >= minimum) wide = 1;
#endif
#ifdef PS2_GS_LAZY_VALUE_FILTER
		lazy_value_rows[value_index++] = 0;
#endif
		if (right - left < minimum ||
			!lazy_row_covers(s->spans, span->v - 1, left - 2, right + 2) ||
			!lazy_row_covers(s->spans, span->v + 1, left - 2, right + 2)) continue;
		useful = 1;
		#ifdef PS2_GS_LAZY_VALUE_FILTER
		lazy_value_rows[value_index - 1] = 1;
		value_pixels += right - left;
		#elif defined(PS2_GS_LAZY_MASK_FILL)
		lazy_mask_range(span->v * screenwidth + left, right - left);
		#else
		while (left < right)
		{
			int offset = span->v * screenwidth + left;
			int n = 8 - (offset & 7);
			if (n > right - left) n = right - left;
			ps2_lazy_mask[offset >> 3] |= ((1u << n) - 1) << (offset & 7);
			left += n;
		}
		#endif
	}
	if (!useful) {
#ifdef PS2_LAZY_REJECT_PROFILE
		ps2_lp_count[wide ? LP_NEIGHBOURS : LP_NARROW]++;
#endif
		return 0;
	}
#ifdef PS2_GS_LAZY_VALUE_FILTER
	/* Admission is based on exact eligible coverage, including boundary rows
	 * in the journal cost. Never evict a surface whose colour was omitted. */
	#ifdef PS2_GS_LAZY_VALUE_TUNE
	if (value_pixels < 128 || value_pixels < count * 16)
	#else
	if (value_pixels < 256 || value_pixels < count * 32)
	#endif
	{
#ifdef PS2_LAZY_PROFILE
		ps2_lp_count[LP_VALUE]++;
#endif
		return 0;
	}
	for (value_index = 0; value_index < count; ++value_index)
	{
		if (!lazy_value_rows[value_index]) continue;
		span = lazy_row_span[value_index];
		lazy_mask_range(span->v * screenwidth + span->u + 4, span->count - 8);
	}
#endif
#endif /* PS2_GS_WORLD_FULL_COLOR_DEFER */
	record = &lazy_surfaces[lazy_surface_count++];
	record->face=face; record->mip=mip; record->first=lazy_span_count; record->count=count;
	record->su=d_sdivzstepu; record->sv=d_sdivzstepv; record->so=d_sdivzorigin;
	record->tu=d_tdivzstepu; record->tv=d_tdivzstepv; record->to=d_tdivzorigin;
	record->zu=d_zistepu; record->zv=d_zistepv; record->zo=d_ziorigin;
	record->sa=sadjust; record->ta=tadjust; record->se=bbextents; record->te=bbextentt;
	for (span=s->spans; span; span=span->pnext)
	{
		lazy_spans[lazy_span_count]=*span;
		lazy_spans[lazy_span_count++].pnext=NULL;
	}
#ifdef PS2_LAZY_PROFILE
	ps2_lp_count[LP_QUEUED]++;
#ifdef PS2_LAZY_REJECT_PROFILE
	ps2_lp_count[LP_SAVED_SPANS] += count;
#endif
#endif
	ps2_lazy_active=1;
#ifdef PS2_WORLD_DEFER_PROFILE
	ps2_wdp_reason = WDP_QUEUED;
#endif
	return 1;
}

void D_PS2_LazyResolve(void)
{
	int i,j,k;
	byte saved[640];
	entity_t *entity = currententity;
	pixel_t *old_cache = cacheblock;
	int old_width = cachewidth;
	lazy_surface_t state = {0};
	state.su=d_sdivzstepu; state.sv=d_sdivzstepv; state.so=d_sdivzorigin;
	state.tu=d_tdivzstepu; state.tv=d_tdivzstepv; state.to=d_tdivzorigin;
	state.zu=d_zistepu; state.zv=d_zistepv; state.zo=d_ziorigin;
	state.sa=sadjust; state.ta=tadjust; state.se=bbextents; state.te=bbextentt;
	ps2_lazy_raster=0;
	if (!ps2_lazy_active || PS2_GS_WorldFrameColourReady()) goto done;
#ifdef PS2_LAZY_PROFILE
	ps2_lp_count[LP_FALLBACK]++;
#endif
	currententity=&cl_entities[0];
	/* Replay original whole spans to preserve Quake's exact 16-pixel
	 * interpolation. Restore every protected pixel afterwards, including
	 * foreground writes that happened to have the same colour/depth. */
	for(i=0;i<lazy_surface_count;++i)
	{
		lazy_surface_t *r=&lazy_surfaces[i];
		surfcache_t *cache=D_CacheSurface(r->face,r->mip);
		cacheblock=cache->data; cachewidth=cache->width;
		d_sdivzstepu=r->su; d_sdivzstepv=r->sv; d_sdivzorigin=r->so;
		d_tdivzstepu=r->tu; d_tdivzstepv=r->tv; d_tdivzorigin=r->to;
		d_zistepu=r->zu; d_zistepv=r->zv; d_ziorigin=r->zo;
		sadjust=r->sa; tadjust=r->ta; bbextents=r->se; bbextentt=r->te;
		for(j=0;j<r->count;++j)
		{
			espan_t *span=&lazy_spans[r->first+j];
			int offset=span->v*screenwidth+span->u;
			memcpy(saved,d_viewbuffer+offset,span->count);
			D_DrawSpans8(span);
			for(k=0;k<span->count;++k)
				if (!(ps2_lazy_mask[(offset+k)>>3] & (1u<<((offset+k)&7))))
					d_viewbuffer[offset+k]=saved[k];
		}
	}
done:
	cacheblock=old_cache; cachewidth=old_width;
	d_sdivzstepu=state.su; d_sdivzstepv=state.sv; d_sdivzorigin=state.so;
	d_tdivzstepu=state.tu; d_tdivzstepv=state.tv; d_tdivzorigin=state.to;
	d_zistepu=state.zu; d_zistepv=state.zv; d_ziorigin=state.zo;
	sadjust=state.sa; tadjust=state.ta; bbextents=state.se; bbextentt=state.te;
	currententity=entity;
	ps2_lazy_active=0;
}
#endif

#ifdef PS2_GS_SOFTWARE_COLOR_DEFER
#define PS2_GS_DEFERRED_SURFACES PS2_GS_WORLD_BATCH_MAX_SURFACES
#define PS2_GS_DEFERRED_SPANS 12000
#define PS2_GS_DEFERRED_PIXEL_BYTES (512 * 1024)
typedef struct ps2_gs_deferred_surface_s
{
	espan_t *spans;
	const pixel_t *pixels;
	int width;
	float sdivz_step_u, tdivz_step_u;
	float sdivz_step_v, tdivz_step_v;
	float sdivz_origin, tdivz_origin;
	float zi_step_u, zi_step_v, zi_origin;
	fixed16_t s_adjust, t_adjust;
	fixed16_t extent_s, extent_t;
} ps2_gs_deferred_surface_t;
static ps2_gs_deferred_surface_t
	ps2_gs_deferred_surfaces[PS2_GS_DEFERRED_SURFACES];
static espan_t ps2_gs_deferred_spans[PS2_GS_DEFERRED_SPANS];
static pixel_t ps2_gs_deferred_pixels[PS2_GS_DEFERRED_PIXEL_BYTES]
	__attribute__((aligned(64)));
static int ps2_gs_deferred_surface_count;
static int ps2_gs_deferred_span_count;
static int ps2_gs_deferred_pixel_cursor;
static int ps2_gs_deferred_forced_software;

static void D_PS2_GS_ReplayDeferredColours (void)
{
	int i;
	for (i = 0; i < ps2_gs_deferred_surface_count; ++i)
	{
		ps2_gs_deferred_surface_t *deferred =
			&ps2_gs_deferred_surfaces[i];
		espan_t *span;
		for (span = deferred->spans; span; span = span->pnext)
		{
			pixel_t *source = &ps2_gs_deferred_pixels[
				span->v * screenwidth + span->u];
			pixel_t *destination = &d_viewbuffer[
				span->v * screenwidth + span->u];
			memcpy (destination, source, span->count);
		}
	}
	ps2_gs_deferred_surface_count = 0;
	ps2_gs_deferred_span_count = 0;
}

static void D_PS2_GS_DeferAbortFrame (void)
{
	float current_sdivz_step_u = d_sdivzstepu;
	float current_tdivz_step_u = d_tdivzstepu;
	float current_sdivz_step_v = d_sdivzstepv;
	float current_tdivz_step_v = d_tdivzstepv;
	float current_sdivz_origin = d_sdivzorigin;
	float current_tdivz_origin = d_tdivzorigin;
	float current_zi_step_u = d_zistepu;
	float current_zi_step_v = d_zistepv;
	float current_zi_origin = d_ziorigin;
	fixed16_t current_s_adjust = sadjust;
	fixed16_t current_t_adjust = tadjust;
	fixed16_t current_extent_s = bbextents;
	fixed16_t current_extent_t = bbextentt;
	pixel_t *current_cacheblock = cacheblock;
	int current_cachewidth = cachewidth;

	/* A79O: once an opaque candidate rejects, replay everything accumulated
	 * before it now. Waiting until the end would draw those older spans after
	 * the rejected surface and reverse Quake's ordering across span flushes. */
	D_PS2_GS_ReplayDeferredColours ();
	ps2_gs_deferred_forced_software = 1;
	PS2_WORLD_FORCE(WFR_REPLAY);

	d_sdivzstepu = current_sdivz_step_u;
	d_tdivzstepu = current_tdivz_step_u;
	d_sdivzstepv = current_sdivz_step_v;
	d_tdivzstepv = current_tdivz_step_v;
	d_sdivzorigin = current_sdivz_origin;
	d_tdivzorigin = current_tdivz_origin;
	d_zistepu = current_zi_step_u;
	d_zistepv = current_zi_step_v;
	d_ziorigin = current_zi_origin;
	sadjust = current_s_adjust;
	tadjust = current_t_adjust;
	bbextents = current_extent_s;
	bbextentt = current_extent_t;
	cacheblock = current_cacheblock;
	cachewidth = current_cachewidth;
}

static int D_PS2_GS_SegmentNeedsSoftwareNear (void)
{
	surf_t *surface;
	/* A80P uses the visibility scanner's own closest inverse depth. Detect the
	 * unsafe segment before any of its colour spans can be deferred. A small
	 * conservative margin absorbs the edge/projection epsilon around z=5. */
	for (surface = &surfaces[1]; surface < surface_p; ++surface)
	{
		if (!surface->spans ||
			(surface->flags & (SURF_DRAWSKY | SURF_DRAWBACKGROUND |
				SURF_DRAWTURB)))
			continue;
		if (surface->nearzi >= (1.0f / 5.25f))
			return 1;
	}
	return 0;
}

void D_PS2_GS_DeferBeginFrame (void)
{
	PS2_GS_TextureCacheBeginFrame ();
	ps2_gs_deferred_surface_count = 0;
	ps2_gs_deferred_span_count = 0;
	ps2_gs_deferred_pixel_cursor = 0;
	ps2_gs_deferred_forced_software = 0;
}

static int D_PS2_GS_DeferSurfaceColour (surf_t *surface, int cache_height)
{
	ps2_gs_deferred_surface_t *deferred;
	espan_t *source;
	pixel_t *current_viewbuffer;
	int framebuffer_bytes;
	int span_count = 0;
	if (ps2_gs_deferred_forced_software)
		return 0;
	for (source = surface->spans; source; source = source->pnext)
		span_count++;
	framebuffer_bytes = screenwidth * vid.height;
	if (!cacheblock || cachewidth <= 0 || cache_height <= 0 ||
		framebuffer_bytes <= 0 ||
		framebuffer_bytes > PS2_GS_DEFERRED_PIXEL_BYTES ||
		ps2_gs_deferred_surface_count >= PS2_GS_DEFERRED_SURFACES ||
		span_count <= 0 ||
		ps2_gs_deferred_span_count + span_count > PS2_GS_DEFERRED_SPANS)
	{
		D_PS2_GS_DeferAbortFrame ();
		return 0;
	}
	deferred = &ps2_gs_deferred_surfaces[ps2_gs_deferred_surface_count++];
	deferred->spans = &ps2_gs_deferred_spans[ps2_gs_deferred_span_count];
	/* A86R: rasterise while every Software global and cache source is still
	 * exact. On fallback replay only copies these final pixels; it no longer
	 * tries to reconstruct D_DrawSpans8 state after later surfaces changed it. */
	current_viewbuffer = d_viewbuffer;
	d_viewbuffer = ps2_gs_deferred_pixels;
	PS2_TIME_COLOR (CP_ORDINARY,
		(*d_drawspans) (surface->spans));
	d_viewbuffer = current_viewbuffer;
	deferred->pixels = ps2_gs_deferred_pixels;
	deferred->width = cachewidth;
	deferred->sdivz_step_u = d_sdivzstepu;
	deferred->tdivz_step_u = d_tdivzstepu;
	deferred->sdivz_step_v = d_sdivzstepv;
	deferred->tdivz_step_v = d_tdivzstepv;
	deferred->sdivz_origin = d_sdivzorigin;
	deferred->tdivz_origin = d_tdivzorigin;
	/* A78R: D_DrawSpans8 reconstructs perspective texture coordinates from
	 * s/z, t/z and 1/z. Reusing the final surface's 1/z plane during atomic
	 * fallback stretched one cache texel over large parts of the viewport. */
	deferred->zi_step_u = d_zistepu;
	deferred->zi_step_v = d_zistepv;
	deferred->zi_origin = d_ziorigin;
	deferred->s_adjust = sadjust;
	deferred->t_adjust = tadjust;
	deferred->extent_s = bbextents;
	deferred->extent_t = bbextentt;
	while (source)
	{
		espan_t *copy = &ps2_gs_deferred_spans[ps2_gs_deferred_span_count++];
		copy->u = source->u;
		copy->v = source->v;
		copy->count = source->count;
		copy->pnext = source->pnext ?
			&ps2_gs_deferred_spans[ps2_gs_deferred_span_count] : NULL;
		source = source->pnext;
	}
	return 1;
}

void D_PS2_GS_DeferEndFrame (void)
{
	PS2_GS_WorldFrameFinalize ();
	if (PS2_GS_WorldFrameColourReady () &&
		!ps2_gs_deferred_forced_software)
		return;
	D_PS2_GS_ReplayDeferredColours ();
}
#endif

/*
==============
D_DrawPoly

==============
*/
#ifdef PS2_WORLD_SCAN_BYPASS
void D_CalcGradients(msurface_t *pface);
#ifdef PS2_GS_NATIVE_SKY
static int D_PS2_CaptureSkyFace(msurface_t *face)
{
 ps2_gs_world_clip_vertex_t a[24],b[24],*input=a,*output=b,*swap;
 ps2_sky_point_t projected[24];ps2_sky_view_t view;
 ps2_gs_poly_t *poly=face->ps2_gs_poly;
 int i,plane,count,clipped=0;
 if(!poly||poly->numverts<3||poly->numverts>24||!face->texinfo||
    !face->texinfo->texture||face->texinfo->texture->width!=256||face->texinfo->texture->height!=128)return 0;
 for(i=0;i<poly->numverts;i++){
  vec3_t local,transformed;
  memset(&a[i],0,sizeof(a[i]));
  a[i].x=poly->verts[i].position[0];a[i].y=poly->verts[i].position[1];a[i].z=poly->verts[i].position[2];
  VectorSubtract(poly->verts[i].position,r_origin,local);TransformVector(local,transformed);
  a[i].view_z=transformed[2];
  if(!isfinite(a[i].x)||!isfinite(a[i].y)||!isfinite(a[i].z)||!isfinite(a[i].view_z))return 0;
 }
 count=poly->numverts;
 for(plane=0;plane<4;plane++){
  for(i=0;i<count;i++)if(!isfinite(PS2_GS_WorldClipDistance(&input[i],plane)))return 0;
  count=PS2_GS_WorldClipPlane(input,count,output,plane,&clipped, PS2_GS_WORLD_PROBE_MAX_VERTS);
  if(count<0)return 0;
  for(i=0;i<count;i++)if(!isfinite(output[i].x)||!isfinite(output[i].y)||!isfinite(output[i].z)||!isfinite(output[i].view_z))return 0;
  if(count<3)return 1;
  swap=input;input=output;output=swap;
 }
 for(i=0;i<count;i++){
  vec3_t position,local,transformed;
  position[0]=input[i].x;position[1]=input[i].y;position[2]=input[i].z;
  VectorSubtract(position,r_origin,local);TransformVector(local,transformed);
  /* A close sky face cannot be truncated at native near=5: retain Software. */
  if(!isfinite(transformed[0])||!isfinite(transformed[1])||!isfinite(transformed[2])||transformed[2]<5)return 0;
  projected[i].q=1.0f/transformed[2];
  projected[i].x=xcenter+xscale*transformed[0]*projected[i].q;
  projected[i].y=ycenter-yscale*transformed[1]*projected[i].q;
 }
 memset(&view,0,sizeof(view));
 for(i=0;i<3;i++){view.forward[i]=vpn[i];view.right[i]=vright[i];view.up[i]=vup[i];}
 view.cx=xcenter;view.cy=ycenter;view.ix=xscaleinv;view.iy=yscaleinv;
 view.phase=skytime*skyspeed;
 view.left=r_refdef.vrect.x;view.top=r_refdef.vrect.y;
 view.right_edge=view.left+r_refdef.vrect.width;view.bottom=view.top+r_refdef.vrect.height;
 return PS2_GS_SkyAdd(projected,count,&view);
}
#endif

#ifdef PS2_WORLD_STAGE_AUDIT
#define D_PS2_CaptureWorldFace D_PS2_CaptureWorldFace_wa_raw
#elif defined(PS2_SCENE_BENCH)
#define D_PS2_CaptureWorldFace D_PS2_CaptureWorldFace_scene_raw
#endif
void D_PS2_CaptureWorldFace(msurface_t *face)
{
    #ifdef PS2_GS_WORLD_CLIP_REUSE
    ps2_gs_prepared_clip_t prepared;
    #endif
	surf_t draw = {0};
	texture_t *texture;
	vec3_t normal;
	float distance, inverse;
    #ifdef PS2_GS_UNSUPPORTED_FACE_CULL
    if ((face->flags & (SURF_DRAWSKY | SURF_DRAWBACKGROUND)) &&
        PS2_GS_UnsupportedPolygonVisible(face) == 0)
    {
        #ifdef PS2_START_HALL_AUDIT
        ps2_hall_audit.skipped++;
        #endif
        return;
    }
    #endif

    #ifdef PS2_GS_NATIVE_SKY
    if (face->flags & SURF_DRAWSKY)
    {
        if (!D_PS2_CaptureSkyFace(face)) PS2_WORLD_FORCE(WFR_SKY);
        #ifdef PS2_START_HALL_AUDIT
        ps2_hall_audit.sky_triangles=PS2_GS_SkyTriangleCount();
        #endif
        return;
    }
    #endif

	if (!face->ps2_gs_poly || (face->flags & (SURF_DRAWSKY | SURF_DRAWBACKGROUND)))
	{
		PS2_WORLD_FORCE((face->flags & SURF_DRAWSKY) ? WFR_SKY :
			(face->flags & SURF_DRAWBACKGROUND) ? WFR_BACKGROUND : WFR_MESH);
		return;
	}
	/* PVS/backface visibility alone includes faces outside the view. A fully
	 * clipped face is absent, rather than a failed GS candidate. */
	if (!face->ps2_gs_poly || face->ps2_gs_poly->numverts < 3 ||
		face->ps2_gs_poly->numverts > PS2_GS_WORLD_PROBE_MAX_VERTS)
	{ PS2_WORLD_FORCE(WFR_MESH); return; }
	{
      #ifdef PS2_GS_WORLD_CLIP_REUSE
      ps2_gs_capture_clip = (face->flags & SURF_DRAWTURB) ? NULL : &prepared;
      #endif
      int visible;
#ifdef PS2_SCENE_BENCH
      unsigned scene_clip_start = PS2_ScenePrepStart();
#endif
      #ifdef PS2_GS_WATER_NEAR_FALLBACK
      if (face->flags & SURF_DRAWTURB)
      {
          visible = PS2_GS_WaterNearSafe(face);
          if (visible < 0) {
#ifdef PS2_GS_WARP_NATIVE
              if (r_native_warp_view) r_native_warp_water_visible = true;
#endif
#ifdef PS2_SCENE_BENCH
              PS2_ScenePrepEnd(SCENE_CLIP, scene_clip_start);
#endif
              PS2_WORLD_FORCE(WFR_WATER); return;
          }
      }
      else
      #endif
#ifdef PS2_A305P
      AP_TIME(AP_CLIP, visible = PS2_GS_ZeroSpanPolygonVisible(face));
#ifdef PS2_A307P
      if (!visible) ++ap_row[AP_CULLED];
#endif
#else
      visible = PS2_GS_ZeroSpanPolygonVisible(face);
#endif
#ifdef PS2_SCENE_BENCH
      PS2_ScenePrepEnd(SCENE_CLIP, scene_clip_start);
#endif
      #ifdef PS2_GS_WORLD_CLIP_REUSE
      ps2_gs_capture_clip = NULL;
      #endif
	  if (visible <= 0) { if (visible < 0) PS2_WORLD_FORCE(WFR_CLIP); return; }
#ifdef PS2_GS_WARP_NATIVE
	  if (r_native_warp_view && (face->flags & SURF_DRAWTURB)) {
		r_native_warp_water_visible = true;
		PS2_WORLD_FORCE(WFR_WATER);
		return;
	  }
#endif
	}
#ifdef PS2_A307P
	unsigned grad_start = AP_Now();
#endif
	distance = face->plane->dist - DotProduct(modelorg, face->plane->normal);
	if (!isfinite(distance) || fabsf(distance) < 0.000001f)
	{
		PS2_WORLD_FORCE(WFR_PLANE);
		return;
	}
	inverse = 1.0f / distance;
	TransformVector(face->plane->normal, normal);
	d_zistepu = normal[0] * xscaleinv * inverse;
	d_zistepv = -normal[1] * yscaleinv * inverse;
	d_ziorigin = normal[2] * inverse - xcenter * d_zistepu - ycenter * d_zistepv;
	miplevel = 0;
	TransformVector(modelorg, transformed_modelorg);
	D_CalcGradients(face);
	texture = R_TextureAnimation(face->texinfo->texture);
	if (face->flags & SURF_DRAWTURB)
	{
		float p[9], sa = sadjust / 65536.0f, ta = tadjust / 65536.0f;
		p[0] = d_ziorigin; p[1] = d_zistepu; p[2] = d_zistepv;
		p[3] = (d_sdivzorigin + sa * p[0]) / 128.0f;
		p[4] = (d_sdivzstepu + sa * p[1]) / 128.0f;
		p[5] = (d_sdivzstepv + sa * p[2]) / 128.0f;
		p[6] = (d_tdivzorigin + ta * p[0]) / 128.0f;
		p[7] = (d_tdivzstepu + ta * p[1]) / 128.0f;
		p[8] = (d_tdivzstepv + ta * p[2]) / 128.0f;
		PS2_GS_QueueWaterPolygon(face, (const unsigned char *)texture + texture->offsets[0], p);
	}
	else
	{
#ifdef PS2_A307P
		ap_row[AP_GRAD] += AP_Now() - grad_start;
#endif
		draw.data = face;
        #ifdef PS2_GS_WORLD_CLIP_REUSE
        ps2_gs_capture_clip = &prepared;
        #endif
		if (!PS2_GS_ConsiderWorldSurface(&draw, face, texture, 0, 0, r_origin,
			texture, texture->width, texture->height,
			(const unsigned char *)texture + texture->offsets[0]))
			PS2_WORLD_FORCE(WFR_SURFACE);
        #ifdef PS2_GS_WORLD_CLIP_REUSE
        ps2_gs_capture_clip = NULL;
        #endif
	}
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef D_PS2_CaptureWorldFace
void D_PS2_CaptureWorldFace(msurface_t *face)
{
    PS2_WABegin(WA_CAPTURE);
    D_PS2_CaptureWorldFace_wa_raw(face);
    PS2_WAEnd();
}
#elif defined(PS2_SCENE_BENCH)
#undef D_PS2_CaptureWorldFace
void D_PS2_CaptureWorldFace(msurface_t *face)
{
    unsigned start = PS2_ScenePrepStart();
    D_PS2_CaptureWorldFace_scene_raw(face);
    PS2_ScenePrepEnd(SCENE_CAPTURE, start);
}
#endif

#endif

void D_DrawPoly (void)
{
	#ifdef PS2_GS_DIRECT_POLY_WORLD
	msurface_t *surface = r_polydesc.pcurrentface;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
	surfcache_t *surface_cache;
	const void *cache_key;
	int lightmap_scales[MAXLIGHTMAPS];
	int lightmap_width;
	int lightmap_height;
	int lightmap_pow2_width;
	int lightmap_pow2_height;
	int miplevel;
	int i;
	int brush = currententity != &cl_entities[0];

	if (brush)
	{
		#ifdef PS2_GS_BRUSH_DIAGNOSTICS
		PS2_GS_BrushSurfaceDrawn ();
		#endif
		PS2_GS_BrushCaptureCandidate ();
	}
	else
		PS2_GS_WorldBatchCandidate ();
	#ifdef PS2_GS_GLQUAKE_WORLD
	/* A191G captures raw BSP through the span path. A diagnostic r_drawpolys
	 * request must not silently submit a lit cache followed by a lightmap. */
	if (!brush && !(surface && (surface->flags & SURF_DRAWTURB)))
	{
		PS2_GS_WorldBatchReject ();
		return;
	}
	#endif

	#ifdef PS2_GS_TURBULENT_DEPTH_FIX
	if (surface && (surface->flags & SURF_DRAWTURB))
	{
		const unsigned char *base_pixels;
		#ifdef PS2_GS_TURBULENT_ST_REBASE
		float raw_s_values[PS2_GS_WORLD_PROBE_MAX_VERTS];
		float raw_t_values[PS2_GS_WORLD_PROBE_MAX_VERTS];
		float min_s = 999999.0f, min_t = 999999.0f;
		float max_s = -999999.0f, max_t = -999999.0f;
		float s_offset, t_offset;
		#endif
		if (brush || r_polydesc.numverts < 3 ||
			r_polydesc.numverts > PS2_GS_WORLD_PROBE_MAX_VERTS)
		{
			if (brush)
				PS2_GS_BrushCaptureReject ();
			else
				PS2_GS_WorldBatchReject ();
			return;
		}
		base_pixels = (const unsigned char *)surface->texinfo->texture +
			surface->texinfo->texture->offsets[0];
		#ifdef PS2_GS_TURBULENT_ST_REBASE
		for (i = 0; i < r_polydesc.numverts; ++i)
		{
			polyvert_t *source = &r_polydesc.pverts[i];
			raw_s_values[i] = (DotProduct(source->position,
				surface->texinfo->vecs[0]) +
				surface->texinfo->vecs[0][3]) / 128.0f;
			raw_t_values[i] = (DotProduct(source->position,
				surface->texinfo->vecs[1]) +
				surface->texinfo->vecs[1][3]) / 128.0f;
			if (raw_s_values[i] < min_s) min_s = raw_s_values[i];
			if (raw_s_values[i] > max_s) max_s = raw_s_values[i];
			if (raw_t_values[i] < min_t) min_t = raw_t_values[i];
			if (raw_t_values[i] > max_t) max_t = raw_t_values[i];
		}
		/* GS repeat sampling becomes unstable when perspective STQ carries
		 * large absolute map coordinates. Ordinary BSP colour has used this
		 * same local-origin rule since A29Q: subtracting whole repeats keeps
		 * the animated 128x128 phase exactly unchanged. Keep the established
		 * sixteen-repeat bound until turbulent geometry is subdivided. */
		if (max_s - min_s >= 16.0f || max_t - min_t >= 16.0f)
		{
			PS2_GS_WorldBatchUVReject ();
			return;
		}
		s_offset = floorf(min_s);
		t_offset = floorf(min_t);
		#endif
		for (i = 0; i < r_polydesc.numverts; ++i)
		{
			polyvert_t *source = &r_polydesc.pverts[i];
			#ifndef PS2_GS_TURBULENT_ST_REBASE
			float raw_s = DotProduct(source->position,
				surface->texinfo->vecs[0]) + surface->texinfo->vecs[0][3];
			float raw_t = DotProduct(source->position,
				surface->texinfo->vecs[1]) + surface->texinfo->vecs[1][3];
			#endif
			#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
			vertices[i].x = PS2_GS_WORLD_COORD(source->u);
			vertices[i].y = PS2_GS_WORLD_COORD(source->v);
			#else
			vertices[i].x = (unsigned short)(source->u * 16.0f);
			vertices[i].y = (unsigned short)(source->v * 16.0f);
			#endif
			vertices[i].q = source->zi;
			/* R_GenTurbTile builds one warped 128x128 repeat. Perspective STQ
			 * then reproduces Turbulent8's world-space phase. */
			#ifdef PS2_GS_TURBULENT_ST_REBASE
			vertices[i].s = (raw_s_values[i] - s_offset) * source->zi;
			vertices[i].t = (raw_t_values[i] - t_offset) * source->zi;
			#else
			vertices[i].s = (raw_s / 128.0f) * source->zi;
			vertices[i].t = (raw_t / 128.0f) * source->zi;
			#endif
			vertices[i].lightmap_s = vertices[i].lightmap_t = 0.0f;
		}
		if (!PS2_GS_TurbulentDirectPolygonCapture(base_pixels, vertices,
			r_polydesc.numverts))
			PS2_GS_WorldBatchReject ();
		return;
	}
	#endif

	/* Animated sky and turbulent warps need dedicated GS shaders. Do not expose
	 * an incomplete direct frame: presentation retains the prior front buffer
	 * and the following frame returns to the exact-span A92O path. */
	if (!surface || (surface->flags & (SURF_DRAWSKY | SURF_DRAWTURB)) ||
		r_polydesc.numverts < 3 ||
		r_polydesc.numverts > PS2_GS_WORLD_PROBE_MAX_VERTS)
	{
		if (brush)
			PS2_GS_BrushCaptureReject ();
		else
			PS2_GS_WorldBatchReject ();
		return;
	}

	miplevel = D_MipLevelForScale (r_polydesc.nearzi * scale_for_mip *
		surface->texinfo->mipadjust);
	#ifdef PS2_GS_WORLD_CACHE_FULLBRIGHT
	ps2_gs_cache_fullbright = 1;
	#endif
	#ifdef PS2_GS_WORLD_CACHE_FLATLIGHT
	ps2_gs_cache_flatlight = 1;
	#endif
	#if defined(PS2_GS_DIRECT_DYNAMIC_LIGHTS) || \
		defined(PS2_GS_DIRECT_DISABLE_DLIGHTS)
	{
		int dlightframe = surface->dlightframe;
		if (dlightframe == r_framecount
			#ifdef PS2_NATIVE_BRUSH_POLYGONS
			/* Native brush colour is the lit cache itself, with no second
			 * lightmap pass. Retain the span renderer's dynamic lighting. */
			&& !(brush && r_world_native_attempt)
			#endif
			)
			surface->dlightframe = -1;
	#endif
	#ifdef PS2_DIAGNOSTIC_METRICS
	{
		float ps2_time_start = Sys_FloatTime ();
		surface_cache = D_CacheSurface (surface, miplevel);
		ps2_surface_cache_time += Sys_FloatTime () - ps2_time_start;
	}
	#else
	surface_cache = D_CacheSurface (surface, miplevel);
	#endif
	#ifdef PS2_GS_WORLD_CACHE_FULLBRIGHT
	ps2_gs_cache_fullbright = 0;
	#endif
	#ifdef PS2_GS_WORLD_CACHE_FLATLIGHT
	ps2_gs_cache_flatlight = 0;
	#endif
	#if defined(PS2_GS_DIRECT_DYNAMIC_LIGHTS) || \
		defined(PS2_GS_DIRECT_DISABLE_DLIGHTS)
		surface->dlightframe = dlightframe;
	}
	#endif
	if (!surface_cache || surface_cache->width <= 0 ||
		surface_cache->height <= 0)
	{
		if (brush)
			PS2_GS_BrushCaptureReject ();
		else
			PS2_GS_WorldBatchReject ();
		return;
	}
	cache_key = &surface->cachespots[miplevel];
	lightmap_width = (surface->extents[0] >> 4) + 1;
	lightmap_height = (surface->extents[1] >> 4) + 1;
	lightmap_pow2_width = 1;
	lightmap_pow2_height = 1;
	while (lightmap_pow2_width < lightmap_width)
		lightmap_pow2_width <<= 1;
	while (lightmap_pow2_height < lightmap_height)
		lightmap_pow2_height <<= 1;
#ifdef PS2_GS_LIFT_DEPTH
	/* A lowered lift can be exactly flush with the static floor. Evaluate
	 * reciprocal depth on the same GS grid as PS2_GS_WorldPolygonPlanes.
	 * Keep the gradients local so the next world face is unaffected. */
	float lift_u = 0, lift_v = 0, lift_origin = 0;
	int lift_top = brush && r_world_native_attempt &&
		surface->plane->normal[2] == 1.0f && !(surface->flags & SURF_PLANEBACK) &&
		currententity->angles[PITCH] == 0 && currententity->angles[ROLL] == 0 &&
		modelorg[2] - surface->plane->dist > 0.000001f;
	if (lift_top)
	{
		vec3_t normal;
		float inverse = 1.0f / (surface->plane->dist - modelorg[2]);
		TransformVector(surface->plane->normal, normal);
		lift_u = normal[0] * xscaleinv * inverse;
		lift_v = -normal[1] * yscaleinv * inverse;
		lift_origin = normal[2] * inverse - xcenter * lift_u - ycenter * lift_v;
	}
#endif
	for (i = 0; i < r_polydesc.numverts; ++i)
	{
		polyvert_t *source = &r_polydesc.pverts[i];
		vec3_t local, transformed;
		float raw_s, raw_t, texture_s, texture_t;
		VectorSubtract (source->position, modelorg, local);
#ifdef PS2_A319B
		/* Only depth is required for the post-projection near guard. */
		transformed[2] = DotProduct(local, vpn);
#else
		TransformVector (local, transformed);
#endif
		if (transformed[2] < NEAR_CLIP * 0.99f)
		{
			if (brush)
				PS2_GS_BrushCaptureReject ();
			else
				PS2_GS_WorldBatchNearReject ();
			return;
		}
		raw_s = DotProduct(source->position, surface->texinfo->vecs[0]) +
			surface->texinfo->vecs[0][3];
		raw_t = DotProduct(source->position, surface->texinfo->vecs[1]) +
			surface->texinfo->vecs[1][3];
		texture_s = (raw_s - surface->texturemins[0]) / (1 << miplevel);
		texture_t = (raw_t - surface->texturemins[1]) / (1 << miplevel);
		vertices[i].x = PS2_GS_WORLD_COORD(source->u);
		vertices[i].y = PS2_GS_WORLD_COORD(source->v);
		vertices[i].q = source->zi;
		vertices[i].s = texture_s / surface_cache->width * source->zi;
		vertices[i].t = texture_t / surface_cache->height * source->zi;
		vertices[i].lightmap_s =
			((raw_s - surface->texturemins[0] + 8.0f) / 16.0f) /
			lightmap_pow2_width * source->zi;
		vertices[i].lightmap_t =
			((raw_t - surface->texturemins[1] + 8.0f) / 16.0f) /
			lightmap_pow2_height * source->zi;
	}
	for (i = 0; i < MAXLIGHTMAPS; ++i)
		lightmap_scales[i] = surface->styles[i] == 255 ? 0 :
			d_lightstylevalue[surface->styles[i]];
	if (brush)
	{
		int queued = PS2_GS_BrushBatchAdd(0, cache_key, surface_cache->width,
			surface_cache->height,
			surface_cache->data,
			lightmap_width,
			lightmap_height, surface->samples,
			surface->styles, lightmap_scales, r_refdef.ambientlight,
			surface->dlightframe == r_framecount, surface, vertices,
			r_polydesc.numverts, 1, 1);
#ifdef PS2_GS_LIFT_DEPTH
		if (queued && lift_top)
			PS2_GS_SetLastBrushDepthPlane(lift_origin, lift_u, lift_v);
#endif
		#ifdef PS2_SCENE_BENCH
		if (queued) PS2_SceneBrushTextureRevision(surface_cache->texture_revision);
		#else
		(void)queued;
		#endif
	}
	else
		PS2_GS_WorldBatchAdd(0, cache_key, surface_cache->width,
			surface_cache->height,
			surface_cache->data,
			lightmap_width,
			lightmap_height, surface->samples,
			surface->styles, lightmap_scales, r_refdef.ambientlight,
			surface->dlightframe == r_framecount, surface, vertices,
			r_polydesc.numverts, 1, 1);
	#else
	// this driver takes spans, not polygons
	#endif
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
#ifdef PS2_SCAN_WORK_PROFILE
#define PS2_GS_ConsiderWorldSurface(...) \
	PS2_SCAN_VALUE(ps2_scan_capture_time, PS2_GS_ConsiderWorldSurface(__VA_ARGS__))
#define PS2_GS_QueueWaterPolygon(...) \
	PS2_SCAN_VALUE(ps2_scan_capture_time, PS2_GS_QueueWaterPolygon(__VA_ARGS__))
#define D_PS2_LazyQueue(...) \
	PS2_SCAN_VALUE(ps2_scan_journal_time, D_PS2_LazyQueue(__VA_ARGS__))
#endif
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
	#if !defined(PS2_GS_SOFTWARE_COLOR_DEFER) && \
		!defined(PS2_GS_NEAR_COLOR_GUARD)
	PS2_GS_TextureCacheBeginFrame();
	#endif
#endif
	#if defined(PS2_GS_NEAR_COLOR_GUARD) && \
		defined(PS2_GS_SOFTWARE_COLOR_DEFER)
	if (!ps2_gs_deferred_forced_software &&
		D_PS2_GS_SegmentNeedsSoftwareNear ())
		D_PS2_GS_DeferAbortFrame ();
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

			PS2_TIME_COLOR (CP_ORDINARY,
				D_DrawSolidSurface (s, (int)s->data & 0xFF));
			PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));
		}
	}
	else
	{
		for (s = &surfaces[1] ; s<surface_p ; s++)
		{
			if (!s->spans)
			{
				#ifdef PS2_GS_WORLD_ZERO_SPAN_FACES
				/* Software pixel visibility is not authoritative for a full GS
				 * polygon, especially a subpixel distant step/ramp boundary. */
				if (!r_dowarp && !s->insubmodel &&
					!(s->flags & (SURF_DRAWSKY | SURF_DRAWBACKGROUND)) &&
					PS2_GS_ZeroSpanPolygonVisible((msurface_t *)s->data) > 0)
				{
					texture_t *texture;
					pface = s->data; miplevel = 0;
					d_zistepu = s->d_zistepu; d_zistepv = s->d_zistepv; d_ziorigin = s->d_ziorigin;
					D_CalcGradients(pface);
					texture = R_TextureAnimation(pface->texinfo->texture);
					if (s->flags & SURF_DRAWTURB)
					{
						float p[9], sa = sadjust / 65536.0f, ta = tadjust / 65536.0f;
						p[0] = d_ziorigin; p[1] = d_zistepu; p[2] = d_zistepv;
						p[3] = (d_sdivzorigin + sa * p[0]) / 128.0f;
						p[4] = (d_sdivzstepu + sa * p[1]) / 128.0f;
						p[5] = (d_sdivzstepv + sa * p[2]) / 128.0f;
						p[6] = (d_tdivzorigin + ta * p[0]) / 128.0f;
						p[7] = (d_tdivzstepu + ta * p[1]) / 128.0f;
						p[8] = (d_tdivzstepv + ta * p[2]) / 128.0f;
						PS2_GS_QueueWaterPolygon(pface, (const unsigned char *)texture + texture->offsets[0], p);
					}
					else PS2_GS_ConsiderWorldSurface(s, pface, texture, 0, 0, r_origin,
						texture, texture->width, texture->height,
						(const unsigned char *)texture + texture->offsets[0]);
				}
				#endif
				continue;
			}

			r_drawnpolycount++;

			d_zistepu = s->d_zistepu;
			d_zistepv = s->d_zistepv;
			d_ziorigin = s->d_ziorigin;
			#ifdef PS2_GS_SOFTWARE_COLOR_DEFER
			/* A87O: these classes still draw colour immediately. Flush older
			 * deferred spans before them or end-of-frame replay reverses Quake's
			 * surface order and exposes a foreground face as a large canvas. */
			if (!ps2_gs_deferred_forced_software &&
				ps2_gs_deferred_surface_count > 0 &&
				(s->flags & (SURF_DRAWSKY | SURF_DRAWBACKGROUND |
					SURF_DRAWTURB)))
				D_PS2_GS_DeferAbortFrame ();
			#endif

			if (s->flags & SURF_DRAWSKY)
			{
				if (!r_skymade)
				{
					R_MakeSky ();
				}

				PS2_TIME_COLOR (CP_SKY,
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

				PS2_TIME_COLOR (CP_BACKGROUND,
					D_DrawSolidSurface (s, (int)r_clearcolor.value & 0xFF));
				PS2_TIME_SURFACE (ps2_surface_z_time, D_DrawZSpans (s->spans));
			}
			else if (s->flags & SURF_DRAWTURB)
			{
#ifdef PS2_GS_WARP_NATIVE
				if (r_native_warp_view)
					PS2_WORLD_FORCE(WFR_WATER);
#endif
				#ifdef PS2_GS_TURBULENT_SOFTWARE_FALLBACK
				/* A123S: do not let a successful ordinary-world preflight
				 * promote the following frame back to direct ownership while a
				 * turbulent surface is visible. Its established Software raster
				 * remains the authoritative colour/depth result. */
				PS2_GS_WorldFrameForceSoftware ();
				#endif
				#ifdef PS2_GS_BRUSH_DIAGNOSTICS
				if (s->insubmodel)
					PS2_GS_BrushSurfaceDrawn();
				#endif
				pface = s->data;
				miplevel = 0;
				cacheblock = (pixel_t *)
						((byte *)pface->texinfo->texture +
						pface->texinfo->texture->offsets[0]);
				cachewidth = 64;
				#if defined(PS2_GS_TURBULENT_DIRECT) && !defined(PS2_GS_TURBULENT_DEPTH_FIX)
				if (!s->insubmodel)
					PS2_GS_ConsiderTurbulentSurface(s, pface,
						(const unsigned char *)cacheblock);
				#endif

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
				#ifdef PS2_GS_TURBULENT_SPANS
				if (!r_dowarp)
				{
					float p[9];
					float sa = (float)sadjust / 65536.0f;
					float ta = (float)tadjust / 65536.0f;
					espan_t *span;
					p[0] = d_ziorigin; p[1] = d_zistepu; p[2] = d_zistepv;
					p[3] = (d_sdivzorigin + sa * p[0]) / 128.0f;
					p[4] = (d_sdivzstepu + sa * p[1]) / 128.0f;
					p[5] = (d_sdivzstepv + sa * p[2]) / 128.0f;
					p[6] = (d_tdivzorigin + ta * p[0]) / 128.0f;
					p[7] = (d_tdivzstepu + ta * p[1]) / 128.0f;
					p[8] = (d_tdivzstepv + ta * p[2]) / 128.0f;
					#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
					if (s->insubmodel) PS2_GS_WorldFrameForceSoftware();
					else PS2_GS_QueueWaterPolygon(pface, (const unsigned char *)cacheblock, p);
					#else
					if (PS2_GS_TurbulentSpanBegin((const unsigned char *)cacheblock, p))
						for (span = s->spans; span; span = span->pnext)
							PS2_GS_TurbulentSpanAdd(span->u, span->v, span->count);
					#endif
				}
				#endif
				PS2_TIME_COLOR (CP_WATER,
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
				int gs_world_owned = 0;
#ifdef PS2_WORLD_DEFER_PROFILE
				int ps2_defer_reason;
				float ps2_defer_cache_start, ps2_defer_colour_start;
#endif
				#ifdef PS2_GS_BRUSH_DIAGNOSTICS
				if (s->insubmodel)
					PS2_GS_BrushSurfaceDrawn();
				#endif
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
					#ifdef PS2_GS_BRUSH_SPAN_GUARD
					/* R_RotateBmodel also rebuilds view_clipplanes. Use the same
					 * entity-local camera as Software gradients and GS projection. */
					VectorCopy (local_modelorg, modelorg);
					#endif

					R_RotateBmodel ();	// FIXME: don't mess with the frustum,
										// make entity passed in
				}

				pface = s->data;
				miplevel = D_MipLevelForScale (s->nearzi * scale_for_mip
					* pface->texinfo->mipadjust);
				D_CalcGradients (pface);
				#ifdef PS2_EXPERIMENTAL_GS
				if (!r_dowarp)
					gs_texture = R_TextureAnimation(pface->texinfo->texture);
				#if !defined(PS2_GS_WORLD_SURFACE_CACHE) || defined(PS2_GS_GLQUAKE_WORLD)
				if (!r_dowarp)
				{
				#ifdef PS2_GS_BRUSH_SURFACE_CACHE
				if (!s->insubmodel)
				#endif
				{
				#ifdef PS2_GS_GLQUAKE_WORLD
				/* BatchAdd snapshots raw pixels; final draw performs the upload. */
				int gs_texture_slot = 0;
				#else
				int gs_texture_slot = PS2_GS_TextureCacheTouch(gs_texture,
					gs_texture->width,
					gs_texture->height,
					(byte *)gs_texture + gs_texture->offsets[0]);
				#endif
				#if defined(PS2_GS_WORLD_PROBE) || defined(PS2_GS_WORLD_BATCH)
				if (!s->insubmodel)
					gs_world_owned = PS2_GS_ConsiderWorldSurface(s, pface, gs_texture,
						gs_texture_slot, 0, r_origin, gs_texture,
						gs_texture->width, gs_texture->height,
						(byte *)gs_texture + gs_texture->offsets[0]);
				#ifdef PS2_GS_BRUSH_CAPTURE
				else
					PS2_GS_ConsiderWorldSurface(s, pface, gs_texture,
						gs_texture_slot, 1, local_modelorg, gs_texture,
						gs_texture->width, gs_texture->height,
						(byte *)gs_texture + gs_texture->offsets[0]);
				#endif
				#endif
				}
				}
				#endif
				#endif
#ifdef PS2_GS_WORLD_FULL_COLOR_DEFER
				/* Raw GS textures were captured above. Avoid building a lit CPU
				 * texture or rasterizing colour unless journal admission fails.
				 * CPU depth is still required by entity visibility masks. */
				if (gs_world_owned && D_PS2_LazyQueue(s, pface, miplevel))
				{
#ifdef PS2_WORLD_DEFER_PROFILE
					D_PS2_DeferProfileFace(s, WDP_QUEUED);
#endif
					goto ps2_world_depth_only;
				}
#ifdef PS2_WORLD_DEFER_PROFILE
				ps2_defer_reason = s->insubmodel ? WDP_BRUSH :
					(gs_world_owned ? ps2_wdp_reason : WDP_NO_GS);
				D_PS2_DeferProfileFace(s, ps2_defer_reason);
				ps2_defer_cache_start = ps2_surface_cache_time;
				ps2_defer_colour_start = ps2_surface_color_time;
#endif
#endif
				/* BSP colour remains software-owned while the GS queue supplies a
				 * depth-only bridge for direct entities. A single convex GS polygon
				 * can otherwise cover software-only fallback geometry. */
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
			#if defined(PS2_GS_BRUSH_SURFACE_CACHE) || \
				defined(PS2_GS_WORLD_SURFACE_CACHE)
			#ifdef PS2_GS_BRUSH_CAPTURE
			if (!r_dowarp && (s->insubmodel
				#if defined(PS2_GS_WORLD_SURFACE_CACHE) && !defined(PS2_GS_GLQUAKE_WORLD)
				|| !s->insubmodel
				#endif
				))
			{
				#ifdef PS2_GS_BRUSH_STABLE_CACHE_KEY
				const void *gs_cache_key = &pface->cachespots[miplevel];
				#else
				const void *gs_cache_key = pcurrentcache;
				#endif
				#ifdef PS2_GS_WORLD_SURFACE_DEFER
				/* A73D stages the payload in PS2_GS_BatchAdd. Avoid the first
				 * synchronous GS upload; final draw performs the only transfer. */
				int gs_texture_slot = 0;
				#else
				int gs_texture_slot = PS2_GS_TextureCacheRefresh(gs_cache_key,
					pcurrentcache->width, pcurrentcache->height,
					pcurrentcache->data);
				#endif
				gs_world_owned = PS2_GS_ConsiderWorldSurface(s, pface, gs_texture,
					gs_texture_slot, s->insubmodel != 0,
					s->insubmodel ? local_modelorg : r_origin, gs_cache_key,
					pcurrentcache->width, pcurrentcache->height,
					pcurrentcache->data);
				#ifdef PS2_SCENE_BENCH
				if (s->insubmodel && gs_world_owned)
					PS2_SceneBrushTextureRevision(pcurrentcache->texture_revision);
				#endif
			}
			#endif
			#endif

				cacheblock = (pixel_t *)pcurrentcache->data;
				cachewidth = pcurrentcache->width;

				#if defined(PS2_GS_WORLD_LAZY_COLOR) && !defined(PS2_GS_WORLD_FULL_COLOR_DEFER)
				#ifdef PS2_LAZY_PROFILE
				{ double started = Sys_FloatTime();
				ps2_lazy_raster = gs_world_owned && D_PS2_LazyQueue(s, pface, miplevel);
				ps2_lp_time[LP_QUEUE] += Sys_FloatTime() - started; }
				#else
				ps2_lazy_raster = gs_world_owned && D_PS2_LazyQueue(s, pface, miplevel);
				#endif
				#elif defined(PS2_GS_SPAN_COLOR_OWNERSHIP) && !defined(PS2_GS_WORLD_FULL_COLOR_DEFER)
				if (key_dest == key_game && !r_dowarp && gs_world_owned &&
					PS2_GS_WorldColourOwnershipAllowed ())
					PS2_GS_WorldColourOwnershipUsed ();
				else
				#elif defined(PS2_GS_SOFTWARE_COLOR_DEFER) && !defined(PS2_GS_WORLD_FULL_COLOR_DEFER)
				if (!gs_world_owned && !ps2_gs_deferred_forced_software)
					D_PS2_GS_DeferAbortFrame ();
				if (!gs_world_owned ||
					!D_PS2_GS_DeferSurfaceColour (s, pcurrentcache->height))
				#endif
				#ifdef PS2_LAZY_PROFILE
				{ double started = Sys_FloatTime();
				PS2_TIME_COLOR (CP_ORDINARY,
					(*d_drawspans) (s->spans));
				ps2_lp_time[LP_RASTER] += Sys_FloatTime() - started; }
				#else
				PS2_TIME_COLOR (CP_ORDINARY,
					(*d_drawspans) (s->spans));
				#endif
				#ifdef PS2_GS_WORLD_LAZY_COLOR
				ps2_lazy_raster = 0;
				#endif

#ifdef PS2_GS_WORLD_FULL_COLOR_DEFER
#ifdef PS2_WORLD_DEFER_PROFILE
				ps2_wdp_time[ps2_defer_reason] +=
					(ps2_surface_cache_time - ps2_defer_cache_start) +
					(ps2_surface_color_time - ps2_defer_colour_start);
#endif
ps2_world_depth_only:
#endif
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

