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
/*
	vid_ps2.c -- PlayStation 2 video driver
	
	by Nicolas Plourde a.k.a nic067 <nicolasplourde@hotmail.com>
	
	See http://www.ps2dev.org for all your ps2 coding need.
*/

#include "quakedef.h"
#include "ps2_pacing_audit.h"
#include "ps2_page_audit.h"
#include "ps2_lightmap_audit.h"
#include "d_local.h"
#include "ps2_hall_audit.h"

#include "ps2_gs.h"
#ifdef PS2_GS_WARP
#include "ps2_warp.h"
#endif
#ifdef PS2_EXPERIMENTAL_GS
#include "ps2_gs_texture.h"
#endif

viddef_t	vid;				// global video state
extern int ps2_l3_test_presses;
extern int ps2_l3_test_successes;

static int verbose=0;
int ignorenext;

#ifndef PS2_INTERNAL_WIDTH
#define PS2_INTERNAL_WIDTH 640
#endif

#if PS2_INTERNAL_WIDTH != 320 && PS2_INTERNAL_WIDTH != 640
#error PS2_INTERNAL_WIDTH must be 320 or 640
#endif

#ifdef _NTSC
#define	BASEWIDTH	PS2_INTERNAL_WIDTH
#define	BASEHEIGHT  224
#define HORIZONTAL_MAGNIFICATION (2560 / BASEWIDTH)
#endif
#ifdef _VESA
#define	BASEWIDTH	PS2_INTERNAL_WIDTH
#define	BASEHEIGHT  480
#define HORIZONTAL_MAGNIFICATION (1280 / BASEWIDTH)
#endif
#ifdef _PAL //PAL
#define	BASEWIDTH	PS2_INTERNAL_WIDTH
#define	BASEHEIGHT  265 
#define HORIZONTAL_MAGNIFICATION (2560 / BASEWIDTH)
#endif

byte	*vid_buffer;
long	zbuffer;
void	*surfcache;
int		surfcachesize;

static long highhunkmark;
static long buffersize;
#if defined(PS2_GS_SOFTWARE_DEPTH_UPLOAD) && \
	!defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16)
static uint32 *software_depth_upload_buffer;
#elif defined(PS2_GS_SOFTWARE_DEPTH_UPLOAD)
#define software_depth_upload_buffer NULL
#endif

unsigned short	d_8to16table[256];

#ifndef PS2_EXPERIMENTAL_GS
static uint32 tmp[BASEWIDTH*BASEHEIGHT] __attribute__((aligned(64)));
#endif

/*
 * The software renderer produces 8-bit palette indices.  Keep the palette in
 * the exact 32-bit format expected by the GS upload buffer so VID_Update only
 * needs one indexed load per pixel instead of rebuilding RGBA every frame.
 */
static uint32 palette32[256];

#ifdef PS2_GS_WORLD_BATCH
#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE
#define PS2_VIEWMODEL_OVERLAY_WIDTH BASEWIDTH
#define PS2_VIEWMODEL_OVERLAY_HEIGHT BASEHEIGHT
#else
#define PS2_VIEWMODEL_OVERLAY_WIDTH (BASEWIDTH * 2 / 5)
#define PS2_VIEWMODEL_OVERLAY_HEIGHT 128
#endif
static byte viewmodel_before[PS2_VIEWMODEL_OVERLAY_WIDTH *
	PS2_VIEWMODEL_OVERLAY_HEIGHT] __attribute__((aligned(64)));
static byte viewmodel_pixels[PS2_VIEWMODEL_OVERLAY_WIDTH *
	PS2_VIEWMODEL_OVERLAY_HEIGHT] __attribute__((aligned(64)));
static byte viewmodel_mask[PS2_VIEWMODEL_OVERLAY_WIDTH *
	PS2_VIEWMODEL_OVERLAY_HEIGHT] __attribute__((aligned(64)));
static uint32 viewmodel_rgba[PS2_VIEWMODEL_OVERLAY_WIDTH *
	PS2_VIEWMODEL_OVERLAY_HEIGHT] __attribute__((aligned(64)));
static int viewmodel_capture_x;
static int viewmodel_capture_y;
static int viewmodel_overlay_active;
#ifdef PS2_GS_VIEWMODEL_OVERLAY_SPARSE
static int viewmodel_write_previous_min;
static int viewmodel_write_previous_max = -1;
static int viewmodel_mask_previous_min;
static int viewmodel_mask_previous_max = -1;
#endif

#ifdef PS2_GS_EXCLUSIVE_OWNERSHIP
static byte entity_before[BASEWIDTH * BASEHEIGHT]
	__attribute__((aligned(64)));
static byte entity_overlay[BASEWIDTH * BASEHEIGHT]
	__attribute__((aligned(64)));
static int entity_overlay_active;
#ifdef PS2_GS_ALIAS_WRITE_MASK
byte *ps2_alias_write_mask;
#ifdef PS2_GS_ENTITY_OVERLAY_SPARSE
int ps2_alias_write_bounds_active;
int ps2_alias_write_min;
int ps2_alias_write_max;
static int entity_overlay_previous_min;
static int entity_overlay_previous_max = -1;
static int entity_overlay_initialized;
#endif
#endif

void VID_PS2_EntityCaptureBegin(void)
{
	int y;
	entity_overlay_active = 0;
	#ifdef PS2_GS_ENTITY_OVERLAY_SPARSE
	{
		int pixels = vid.width * vid.height;
		if (!entity_overlay_initialized)
		{
			memset(entity_overlay, 255, pixels);
			entity_overlay_initialized = 1;
		}
		if (entity_overlay_previous_max >= entity_overlay_previous_min)
			memset(entity_overlay + entity_overlay_previous_min, 0,
				entity_overlay_previous_max - entity_overlay_previous_min + 1);
		ps2_alias_write_min = pixels;
		ps2_alias_write_max = -1;
		ps2_alias_write_bounds_active = 1;
		ps2_alias_write_mask = entity_overlay;
	}
	#else
	for (y = 0; y < vid.height; ++y)
		memcpy(entity_before + y * vid.width,
			vid.buffer + y * vid.rowbytes, vid.width);
	#ifdef PS2_GS_ALIAS_WRITE_MASK
	memset(entity_overlay, 0, vid.width * vid.height);
	ps2_alias_write_mask = entity_overlay;
	#endif
	#endif
}

#ifdef PS2_GS_ALIAS_DEFER_RASTER
void VID_PS2_EntityCaptureDeferred(void)
{
	/* Retain the previous dirty range for the next normal Begin to clear. */
	entity_overlay_active = 0;
	ps2_alias_write_mask = NULL;
	ps2_alias_write_bounds_active = 0;
}
#endif

void VID_PS2_EntityCaptureEnd(void)
{
	int changed = 0;
	int x;
	int y;
	#ifdef PS2_GS_ALIAS_WRITE_MASK
	ps2_alias_write_mask = NULL;
	#endif
	#ifdef PS2_GS_ENTITY_OVERLAY_SPARSE
	ps2_alias_write_bounds_active = 0;
	if (ps2_alias_write_max >= ps2_alias_write_min)
	{
		int scan_min = ps2_alias_write_min;
		int scan_max = ps2_alias_write_max;
		int start_y;
		int end_y;
		if (entity_overlay_previous_max >= entity_overlay_previous_min)
		{
			if (entity_overlay_previous_min < scan_min)
				scan_min = entity_overlay_previous_min;
			if (entity_overlay_previous_max > scan_max)
				scan_max = entity_overlay_previous_max;
		}
		start_y = scan_min / vid.width;
		end_y = scan_max / vid.width;
		for (y = start_y; y <= end_y; ++y)
		{
			int first_x = y == start_y ? scan_min - y * vid.width : 0;
			int last_x = y == end_y ? scan_max - y * vid.width : vid.width - 1;
			byte *source = vid.buffer + y * vid.rowbytes;
			for (x = first_x; x <= last_x; ++x)
			{
				int offset = y * vid.width + x;
#ifdef PS2_ENTITY_MASK_WORD_SCAN
				/* Empty groups need no framebuffer reads. memcpy avoids alignment
				 * and strict-aliasing assumptions for the four marker bytes. */
				if (!(offset & 3) && last_x - x >= 3)
				{
					uint32 markers;
					memcpy(&markers, entity_overlay + offset, sizeof(markers));
					if (markers == 0 || markers == 0xffffffffu)
					{
						if (markers == 0)
							memset(entity_overlay + offset, 255, sizeof(markers));
						x += 3;
						continue;
					}
				}
#endif
				if (entity_overlay[offset] == 1)
				{
					entity_overlay[offset] = source[x] == 255 ? 254 : source[x];
					changed++;
				}
				else
					entity_overlay[offset] = 255;
			}
		}
		/* The union was cleaned for upload; only the current write range can
		 * contain colours that need clearing before the next entity pass. */
		entity_overlay_previous_min = ps2_alias_write_min;
		entity_overlay_previous_max = ps2_alias_write_max;
	}
	#else
	for (y = 0; y < vid.height; ++y)
	{
		byte *source = vid.buffer + y * vid.rowbytes;
		for (x = 0; x < vid.width; ++x)
		{
			int offset = y * vid.width + x;
			if (source[x] != entity_before[offset]
				#ifdef PS2_GS_ALIAS_WRITE_MASK
				|| entity_overlay[offset]
				#endif
				)
			{
				/* Index 255 is transparent in the direct sprite CLUT. Alias
				 * skins are opaque, so preserve the rare value with its nearest
				 * palette neighbour in this temporary ownership bridge. */
				entity_overlay[offset] = source[x] == 255 ? 254 : source[x];
				changed++;
			}
			else
				entity_overlay[offset] = 255;
		}
	}
	#endif
	entity_overlay_active = changed != 0;
	#ifdef PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX
	PS2_GS_SpriteFrameFinalize(entity_overlay_active);
	#endif
}
#endif

void VID_PS2_ViewModelCaptureBegin(void)
{
	int y;
	int bottom = vid.height - sb_lines;
	viewmodel_capture_x = (vid.width - PS2_VIEWMODEL_OVERLAY_WIDTH) / 2;
	viewmodel_capture_y = bottom - PS2_VIEWMODEL_OVERLAY_HEIGHT;
	if (viewmodel_capture_y < 0)
		viewmodel_capture_y = 0;
	#if defined(PS2_GS_VIEWMODEL_SINGLE_COLOR) && !defined(PS2_GS_VIEWMODEL_PREFLIGHT)
	/* Snapshot before weapon writes; final world acceptance is known only
	 * after particles and WorldFrameFinalize, before screen UI is composed. */
	for (y = 0; y < vid.height; ++y)
		memcpy(viewmodel_before + y * PS2_VIEWMODEL_OVERLAY_WIDTH,
			vid.buffer + y * vid.rowbytes, vid.width);
	#endif
	#ifdef PS2_GS_VIEWMODEL_OVERLAY_SPARSE
	if (viewmodel_write_previous_max >= viewmodel_write_previous_min)
		memset(entity_before + viewmodel_write_previous_min, 0,
			viewmodel_write_previous_max - viewmodel_write_previous_min + 1);
	if (viewmodel_mask_previous_max >= viewmodel_mask_previous_min)
		memset(viewmodel_mask + viewmodel_mask_previous_min, 0,
			viewmodel_mask_previous_max - viewmodel_mask_previous_min + 1);
	ps2_alias_write_min = vid.width * vid.height;
	ps2_alias_write_max = -1;
	ps2_alias_write_bounds_active = 1;
	ps2_alias_write_mask = entity_before;
	#else
	for (y = 0; y < PS2_VIEWMODEL_OVERLAY_HEIGHT; ++y)
		memcpy(viewmodel_before + y * PS2_VIEWMODEL_OVERLAY_WIDTH,
			vid.buffer + (viewmodel_capture_y + y) * vid.rowbytes +
			viewmodel_capture_x, PS2_VIEWMODEL_OVERLAY_WIDTH);
	#if defined(PS2_GS_ALIAS_WRITE_MASK) && defined(PS2_GS_EXCLUSIVE_OWNERSHIP)
	/* Entity capture has already materialised its final overlay, so its former
	 * before-image can be reused as a full-screen alias-write mask here. */
	memset(entity_before, 0, vid.width * vid.height);
	ps2_alias_write_mask = entity_before;
	#endif
	#endif
}

void VID_PS2_ViewModelCaptureEnd(void)
{
	int changed = 0;
	int x;
	int y;
	#ifdef PS2_GS_ALIAS_WRITE_MASK
	ps2_alias_write_mask = NULL;
	#endif
	#ifdef PS2_GS_VIEWMODEL_OVERLAY_SPARSE
	ps2_alias_write_bounds_active = 0;
	viewmodel_mask_previous_min = PS2_VIEWMODEL_OVERLAY_WIDTH *
		PS2_VIEWMODEL_OVERLAY_HEIGHT;
	viewmodel_mask_previous_max = -1;
	if (ps2_alias_write_max >= ps2_alias_write_min)
	{
		int start_y = ps2_alias_write_min / vid.width;
		int end_y = ps2_alias_write_max / vid.width;
		for (y = start_y; y <= end_y; ++y)
		{
			int first_x = y == start_y ?
				ps2_alias_write_min - y * vid.width : 0;
			int last_x = y == end_y ?
				ps2_alias_write_max - y * vid.width : vid.width - 1;
			byte *source = vid.buffer + y * vid.rowbytes;
			for (x = first_x; x <= last_x; ++x)
			{
				int screen_offset = y * vid.width + x;
				int local_x;
				int local_y;
				int local_offset;
				if (entity_before[screen_offset] != 1 ||
					x < viewmodel_capture_x ||
					x >= viewmodel_capture_x + PS2_VIEWMODEL_OVERLAY_WIDTH ||
					y < viewmodel_capture_y ||
					y >= viewmodel_capture_y + PS2_VIEWMODEL_OVERLAY_HEIGHT)
					continue;
				local_x = x - viewmodel_capture_x;
				local_y = y - viewmodel_capture_y;
				local_offset = local_y * PS2_VIEWMODEL_OVERLAY_WIDTH + local_x;
				viewmodel_pixels[local_offset] = source[x];
				viewmodel_mask[local_offset] = 1;
				if (local_offset < viewmodel_mask_previous_min)
					viewmodel_mask_previous_min = local_offset;
				if (local_offset > viewmodel_mask_previous_max)
					viewmodel_mask_previous_max = local_offset;
				changed++;
			}
		}
	}
	viewmodel_write_previous_min = ps2_alias_write_min;
	viewmodel_write_previous_max = ps2_alias_write_max;
	#else
	for (y = 0; y < PS2_VIEWMODEL_OVERLAY_HEIGHT; ++y)
	{
		byte *source = vid.buffer + (viewmodel_capture_y + y) *
			vid.rowbytes + viewmodel_capture_x;
		for (x = 0; x < PS2_VIEWMODEL_OVERLAY_WIDTH; ++x)
		{
			int offset = y * PS2_VIEWMODEL_OVERLAY_WIDTH + x;
			viewmodel_pixels[offset] = source[x];
			viewmodel_mask[offset] = source[x] != viewmodel_before[offset]
				#ifdef PS2_GS_ALIAS_WRITE_MASK
				|| entity_before[(viewmodel_capture_y + y) * vid.width +
					viewmodel_capture_x + x]
				#endif
				;
			changed += viewmodel_mask[offset];
		}
	}
	#endif
	viewmodel_overlay_active = changed != 0;
}
#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
void VID_PS2_ViewModelCaptureDeferred(void)
{
	viewmodel_overlay_active = 0;
	ps2_alias_write_mask = NULL;
	ps2_alias_write_bounds_active = 0;
}
#endif
void VID_PS2_ViewModelResolveColour(void)
{
	#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
	/* No Software weapon was written on capture-only frames. The caller
	 * renders the whole fallback if final GS acceptance fails. */
	PS2_GS_ViewModelResolveOwner(key_dest == key_game && !r_dowarp &&
		!viewmodel_overlay_active);
	#else
	int x, y;
	if (!PS2_GS_ViewModelResolveOwner(key_dest == key_game && !r_dowarp &&
		viewmodel_overlay_active))
		return;
	/* Remove the Software weapon from the indexed base as well as skipping
	 * its final overlay. Leave subsequent non-weapon pixel changes intact. */
	for (y = 0; y < vid.height; ++y)
	for (x = 0; x < vid.width; ++x)
	{
		int offset = y * PS2_VIEWMODEL_OVERLAY_WIDTH + x;
		byte *pixel = vid.buffer + y * vid.rowbytes + x;
		if (viewmodel_mask[offset] && *pixel == viewmodel_pixels[offset])
			*pixel = viewmodel_before[offset];
	}
	#endif
}
#endif
#endif

#ifdef PS2_DIAGNOSTIC_METRICS
#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
extern int r_viewmodel_software_draws;
#endif
static float metrics_frame_ms;
static float metrics_ee_ms;
static float metrics_convert_ms;
static float metrics_gs_ms;
static float metrics_previous_frame_end;
static float metrics_world_ms;
static float metrics_bmodel_ms;
static float metrics_scan_ms;
static float metrics_edge_ms;
static float metrics_surface_ms;
static float metrics_surface_cache_ms;
static float metrics_surface_color_ms;
static float metrics_surface_z_ms;
static float metrics_entities_ms;
static float metrics_viewmodel_ms;
static float metrics_particles_ms;
static float metrics_other_ms;

extern float dp_time1, dp_time2;
extern float db_time1, db_time2;
extern float rw_time1, rw_time2;
extern float se_time1, se_time2;
extern float de_time1, de_time2;
extern float dv_time1, dv_time2;
extern float ps2_surface_draw_time;
extern float ps2_surface_cache_time;
extern float ps2_surface_color_time;
extern float ps2_surface_z_time;

static void VID_SmoothMetric(float *average, float sample)
{
	if (*average == 0.0f)
		*average = sample;
	else
		*average += (sample - *average) * 0.1f;
}

#ifdef PS2_SCENE_BENCH
#include "ps2_scene_bench.h"
#endif

#ifdef PS2_HUD_OPTIONS
extern cvar_t crosshair, cl_crossx, cl_crossy, ps2_diagnostics;
static byte fps_strip[10][80];
#endif

static void VID_DrawMetrics(void)
{
	char line[96];
	float fps;
	float render_ms;
	#ifdef PS2_EXPERIMENTAL_GS
	const ps2_gs_texture_stats_t *texture_stats;
	#endif

	fps = metrics_frame_ms > 0.0f ? 1000.0f / metrics_frame_ms : 0.0f;
#ifdef PS2_HUD_OPTIONS
	if (ps2_diagnostics.value < 1) return;
	if (ps2_diagnostics.value < 2)
	{
		Draw_Fill(0, 0, 80, 10, 0);
		snprintf(line, sizeof(line), "%4.1f FPS", fps);
		Draw_String(0, 1, line);
		for (int row = 0; row < 10; ++row)
			memcpy(fps_strip[row], vid.buffer + row * vid.rowbytes, 80);
		return;
	}
#endif
	render_ms = metrics_world_ms + metrics_bmodel_ms + metrics_scan_ms +
		metrics_entities_ms + metrics_viewmodel_ms + metrics_particles_ms;

	#ifdef PS2_HALL_RESOURCE_AUDIT
    Draw_Fill(0, 0, vid.width, 106, 0);
    #elif defined(PS2_START_HALL_AUDIT)
    Draw_Fill(0, 0, vid.width, 98, 0);
	#elif defined(PS2_GS_BRUSH_DIAGNOSTICS)
	Draw_Fill(0, 0, vid.width, 82, 0);
	#else
	Draw_Fill(0, 0, vid.width, 74, 0);
	#endif
	snprintf(line, sizeof(line),
		#if defined(PS2_BSP_FLOAT) || defined(PS2_A307P)
#ifdef PS2_A321R
        "A321R "
#elif defined(PS2_A320G)
        "A320G "
#elif defined(PS2_A319B)
        "A319B "
#elif defined(PS2_A318B)
        "A318B "
#elif defined(PS2_A317W)
        "A317W "
#elif defined(PS2_A316L)
        "A316L "
#elif defined(PS2_A315B)
        "A315B "
#elif defined(PS2_A314P)
        "A314P "
#elif defined(PS2_A313B)
        "A313B "
#elif defined(PS2_A312C)
        "A312C "
#elif defined(PS2_HUD_OPTIONS)
        "A310H "
#elif defined(PS2_GS_LIFT_DEPTH)
        "A309B "
#else
        "A308C "
#endif
        "L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_A306W)
        "A306W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WARP_NATIVE)
        "A304W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WARP) && !defined(PS2_DEMO_WARP_GS_AB)
        "A303W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_DEMO_WARP_GS_AB)
        "A299U L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_TURBULENT_SURFACE_LIMIT)
        "A297W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WORLD_CACHE_PROTECT)
        "A273P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_REFRESH_UPLOAD_ONCE)
        "A272F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_NPOT_ROW_RESAMPLE)
        "A271R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_NPOT_SHIFT_RESAMPLE)
        "A270S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_CACHE_PREP_AUDIT)
        "A269D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WORLD_MATERIAL_AUDIT)
        "A268D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WORLD_REST_AUDIT)
        "A267D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_LIGHTMAP_PAGE_RESIDENCY) && defined(PS2_GS_PAGE_AUDIT)
        "A266D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_LIGHTMAP_PAGE_RESIDENCY)
        "A265R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_LIGHTMAP_PAGES_FAST)
        "A264F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_PAGE_AUDIT)
        "A263D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_LIGHTMAP_PAGES)
        "A262P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_LIGHTMAP_CONTENT_AUDIT)
        "A261D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_LIGHTMAP_STREAM_REUSE)
        "A260L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WATER_NEAR_FALLBACK)
        "A259N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WORLD_UPLOAD_CHAIN)
        "A258C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_PACING_AUDIT)
        "A257P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WORLD_BATCH_PACKETS)
        "A256B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_GS_WORLD_CLIP_REUSE)
        "A255C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
#elif defined(PS2_WORLD_STAGE_AUDIT)
        "A254D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LIGHTMAP_UPLOAD_ONCE) && defined(PS2_GS_UPLOAD_AUDIT)
        "A253A L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LIGHTMAP_UPLOAD_ONCE)
        "A253L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_UPLOAD_AUDIT)
        "A252T L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_WIDE_TEXTURE_SLOT)
        "A251W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_HALL_RESOURCE_AUDIT)
        "A250R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_NATIVE_SKY)
        "A249S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_UNSUPPORTED_FACE_CULL)
        "A248C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_START_HALL_AUDIT)
        "A247H L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_PACKET_DIRECT)
        "A246P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_PAIR_GEOMETRY_REUSE)
        "A245R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_GROUP_INDEX)
        "A244G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_NATIVE_GS_PROFILE)
        #ifdef PS2_GS_SYNC_PROFILE
        "A243G SYNC L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #else
        "A243G PASS L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #endif
		#elif defined(PS2_NATIVE_STAGE_PROFILE)
		"A242P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_SINGLE_PASS)
		"A241S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_NATIVE_WORLD_VERTEX_LIMIT)
		"A240V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_SURFACE_PROFILE)
		"A239S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_FORCE_PROFILE)
		"A238F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_COST_PROFILE)
		"A237D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_NATIVE_BRUSH_POLYGONS)
		"A236B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_SCAN_BYPASS)
		"A235B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_DEPTH_DEFER)
		"A234Z L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_DEPTH_PROFILE)
		"A233Z L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SPRITE_DEFER_RASTER)
		"A232S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_PARTICLE_DEFER_RASTER)
		"A231P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_DEFER_DETAIL)
		"A230B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_DEFER_RASTER)
		"A229H L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT)
		"A228N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_ALIAS_Z_PREFIX_SKIP)
		"A227Z L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_ALIAS_SPAN_UNROLL4)
		"A226U L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_MODEL_REUSE)
		"A225R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SYNC_PROFILE)
		"A224D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_ENTITY_MASK_WORD_SCAN)
		"A223S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_ALIAS_MASK_BATCH)
		"A222M L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_ENTITY_WORK_PROFILE)
		"A221E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_ALIAS_INTEGER_EDGES)
		"A220D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_SPAN_FAST_WALK)
		"A219S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_EDGE_WORK_PROFILE)
		"A218E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_SCAN_WORK_PROFILE)
		"A217S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_LARGE_JOURNAL)
		"A216J L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_WORLD_DEFER_PROFILE)
		"A215D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_FULL_COLOR_DEFER)
		"A214F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_PACKET_BATCH)
		"A213B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_OVERLAY_ORIGIN_FIX)
		"A212O L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_TEXEL_CENTER)
		"A211U L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_ZERO_SPAN_FACES)
		"A210V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_LIGHTMAP_COVERAGE_PROBE)
		"A209C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TURBULENT_FULL_POLYGONS)
		"A208W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SUBPIXEL_GUARD)
		"A207G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_NEAR_POLYGONS)
		"A206N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_TJUNCTION_MESH)
		"A205J L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TEXTURE_TRANSFER_TAIL)
		"A204T L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_POLYGON_PLANES)
		"A203Q L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_SPAN_PLANES)
		"A202P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_LIGHTING)
		"A199L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_DEBUG)
		"A198D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_COVERAGE_PLANES)
		"A197R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_PAIRED_PASSES) && defined(PS2_GS_LIGHTMAP_DRAW_STREAM)
		"A195S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_EXACT_COVERAGE)
		"A194E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_PAIRED_PASSES)
		"A193P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_GEOMETRY_FIX)
		"A192D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_GLQUAKE_WORLD)
		"A191G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SOFTWARE_DEPTH_UPLOAD)
        #if defined(PS2_GS_WORLD_LAZY_COLOR)
        #ifdef PS2_CACHE_PROFILE
        "A182C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_SCAN_SUMMARY)
        "A181S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_FRAME_SUMMARY)
        "A180F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_VALUE_TUNE)
        "A179T L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_FULL_ONLY) && !defined(PS2_GS_LAZY_VALUE_FILTER)
        "A178N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_FULL_ONLY)
        "A177F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_VALUE_FILTER)
        "A176V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_EDGE4)
        "A175E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_BLOCK16)
        "A174B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_SKIP_PROJECT)
        "A173P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_MASK_FILL)
        "A172M L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_LAZY_ROW_INDEX)
        "A171I L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #else
        "A170L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #endif
        #elif defined(PS2_GS_TURBULENT_REUSE)
        "A169C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_TURBULENT_BATCH)
        "A168B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_TURBULENT_SPANS)
        "A167S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
        #elif defined(PS2_GS_TURBULENT_RGBA_TEXTURE) && defined(PS2_GS_ALIAS_FUSED_WALK)
		"A166W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_FUSED_WALK)
		"A165F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_REUSE_CULL)
		"A164R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_LOCAL_STEPS)
		"A163L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_SPAN_MASK_BOUNDS)
		"A162S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_PACKET_BATCH)
		"A161B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_PACKET_BATCH)
		"A160B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_PREFLIGHT)
		"A159P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_SINGLE_COLOR)
		"A158G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_HEAP_RESERVE)
		"A157M L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_FULL_CAPTURE)
		"A156F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_CLIPPED_CAPTURE)
		"A155C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_VISIBILITY_MASK)
		"A154V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_GS_COLOR)
		"A153V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_VISIBILITY_MASK)
		"A152M L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SOFTWARE_UNDERLAY) && \
			defined(PS2_GS_WORLD_NEAR_SPAN_FALLBACK)
		"A151U L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_NEAR_SPAN_FALLBACK)
		"A150N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_SOFTWARE_OVERLAY)
		"A149W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_SOFTWARE_OVERLAY)
		"A148O L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_SUBPIXEL_XY)
		"A147S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_DILATED_DEPTH_PLANE)
		"A146P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_NATIVE_WORLD_Z32)
		"A145Z L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_NATIVE_WORLD_NO_SOFTWARE_Z)
		"A144S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_NATIVE_WORLD_DEPTH)
		"A143Z L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_FULL_DEPTH)
		"A142G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_FULL_POLYGONS)
		"A141P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_COVERAGE_DILATE_FULL)
		"A140D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_COVERAGE_DILATE)
		"A139D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SOFTWARE_UNDERLAY)
		"A138U L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SUBPIXEL_ROUND)
		"A137R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SOFTWARE_DEPTH_VIEW_HEIGHT)
		"A136H L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SOFTWARE_DEPTH_GS_PRESENT)
		"A135G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16)
		"A134N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SOFTWARE_DEPTH_ZERO_PROBE)
		"A1330 L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#else
		"A132M L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#endif
		#elif defined(PS2_GS_ALIAS_SOFTWARE_OCCLUSION_FALLBACK)
		"A131S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_WORLD_XYOFFSET)
		"A130X L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_OCCLUSION_PREFILL)
		"A129D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_DEPTH_BIAS) && \
			defined(PS2_GS_VIEWMODEL_OVERLAY_SPARSE)
		"A128O L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_OVERLAY_SPARSE)
		"A127V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ENTITY_OVERLAY_SPARSE)
		"A126E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX)
		"A125S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_PARTICLE_DIRECT_FRAME_FIX)
		"A124P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TURBULENT_SOFTWARE_FALLBACK)
		"A123S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TURBULENT_RGBA_TEXTURE)
		"A122H L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TURBULENT_PACKET_FIX)
		"A121G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TURBULENT_ST_REBASE)
		"A120R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_TURBULENT_DEPTH_FIX)
		"A119T L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_CLIPPED_HYBRID_FIX)
		"A118C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_VIEWMODEL_HYBRID_FIX)
		"A117V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_WRITE_MASK)
		"A116M L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_ATOMIC_OWNERSHIP)
		"A115A L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_ALIAS_LIGHTING_FIX)
		"A114L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_ATLAS_REGION_CLAMP)
		"A113F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_CACHE_HIGHCOLOR)
		"A111R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_CACHE_FLATLIGHT)
		"A107L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_CACHE_FULLBRIGHT)
		"A106U L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_FLAT_SHADE)
		"A105F L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_PACKET_EXPANDED)
		"A104P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_AFFINE_ST)
		"A103A L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_DEPTH_BIAS)
		"A102B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_GEQUAL)
		"A101E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_Z32)
		"A100Z L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS)
		"A99C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SURFACE_LIGHT_DITHER)
		"A98D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_DIRECT_DISABLE_DLIGHTS)
		"A97N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_DIRECT_DYNAMIC_LIGHTS)
		"A96D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_DIRECT_EFFECTS_FIX)
		"A95S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_DIRECT_POLY_WORLD) && \
			defined(PS2_GS_VIEWMODEL_DIRECT)
		"A94E L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_DIRECT_POLY_WORLD)
		"A93P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SPAN_COLOR_OWNERSHIP)
		"A92O L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_NEAR_COLOR_GUARD) && \
			!defined(PS2_GS_SOFTWARE_COLOR_DEFER)
		"A91W L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_NEAR_COLOR_GUARD)
		"A89D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_SOFTWARE_COLOR_DEFER)
		"A76C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SURFACE_ATLAS)
		"A75P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SURFACE_DEFER)
		"A73D L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_SURFACE_CACHE)
		"A72C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_LIGHTMAP_LINEAR)
		"A71L L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_LIGHTMAP_DRAW_STREAM)
		"A70S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_LIGHTMAP_ALIGNED_STAGE)
		"A69Q L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_BASE_ONLY)
		"A68B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_STABLE_CACHE_KEY)
		"A67K L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_SURFACE_CACHE) && \
			defined(PS2_GS_NPOT_RESAMPLE)
		"A66R L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_SURFACE_CACHE)
		"A65C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_AFFINE_ST)
		"A64A L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_BASE_ONLY)
		"A62B L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_ALL_SPANS)
		"A61A L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_SOFTWARE_STQ)
		"A60Q L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_SPAN_CLIP)
		"A59S L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_SPAN_GUARD)
		"A58G L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_NPOT_RESAMPLE)
		"A57N L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_COLOR_COMPARE)
		"A56C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_BRUSH_DIAGNOSTICS)
		"A55C L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_COLOR_VALIDATED)
		"A52P L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#elif defined(PS2_GS_WORLD_COLOR_COMPARE)
		"A51V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#else
		"A48V L3:%i OK:%i FPS %4.1f FRAME %4.1f %ix%i",
		#endif
		ps2_l3_test_presses, ps2_l3_test_successes,
		fps, metrics_frame_ms, vid.width, vid.height);
#ifdef PS2_GS_WARP
	if (r_frame_warped)
		snprintf(line + strlen(line), sizeof(line) - strlen(line), " WARP %s",
#ifdef PS2_GS_WARP_NATIVE
			PS2_GS_WarpNativeScene() ? "NATIVE" :
#endif
			PS2_GS_WarpQueued() ? "GS" : "SW");
#endif
	Draw_String(4, 1, line);
	snprintf(line, sizeof(line), "EE %4.1f REN %4.1f OTH %4.1f",
		metrics_ee_ms, render_ms, metrics_other_ms);
	#ifdef PS2_GS_GLQUAKE_DEBUG
	{
		int mode = PS2_GS_WorldDebugMode();
		size_t used = strlen(line);
		snprintf(line + used, sizeof(line) - used, "  F6:%s", mode == 0 ? "NORMAL" : mode == 1 ? "SOFTWARE" : mode == 2 ? "LIGHTMAP" : mode == 3 ? "NO-GUN" : "EXACT");
	}
	#endif
	Draw_String(4, 9, line);
	snprintf(line, sizeof(line), "WLD %4.1f BMD %4.1f SCN %4.1f",
		metrics_world_ms, metrics_bmodel_ms, metrics_scan_ms);
	Draw_String(4, 17, line);
	snprintf(line, sizeof(line), "ENT %4.1f GUN %4.1f PRT %4.1f",
		metrics_entities_ms, metrics_viewmodel_ms, metrics_particles_ms);
	Draw_String(4, 25, line);
	snprintf(line, sizeof(line), "EDG %4.1f SUR %4.1f",
		metrics_edge_ms, metrics_surface_ms);
	Draw_String(4, 33, line);
	snprintf(line, sizeof(line), "CAC %4.1f COL %4.1f ZBF %4.1f",
		metrics_surface_cache_ms, metrics_surface_color_ms,
		metrics_surface_z_ms);
	Draw_String(4, 41, line);
	#ifdef PS2_EXPERIMENTAL_GS
	texture_stats = PS2_GS_GetTextureStats();
	snprintf(line, sizeof(line),
		"CONV %4.1f GS %4.1f TX %i/%i WB %i/%i Z%i C%i G%i N%i O%i U%i D%i F%iR%i P%i/%i",
		metrics_convert_ms, metrics_gs_ms, texture_stats->uploads,
		texture_stats->touches, texture_stats->world_queued,
		texture_stats->world_candidates, texture_stats->world_depth_queued,
		texture_stats->world_clipped,
		texture_stats->world_invalid_rejected,
		texture_stats->world_near_rejected,
		texture_stats->world_range_rejected,
		texture_stats->world_uv_rejected,
		texture_stats->world_dropped, texture_stats->world_frame_ready,
		texture_stats->world_frame_reason,
		texture_stats->world_preflight_textures,
		texture_stats->world_preflight_lightmaps);
	#else
	snprintf(line, sizeof(line), "CONV %4.1f GS %4.1f",
		metrics_convert_ms, metrics_gs_ms);
	#endif
	Draw_String(4, 49, line);
	#ifdef PS2_GS_ALIAS_PROBE
	snprintf(line, sizeof(line),
		"Q%i %ix%i RP%i/%i/%iK S%iK SR%i/%iK UR%i/%i/%iK H%X",
		texture_stats->world_preflight_reason,
		texture_stats->world_preflight_width,
		texture_stats->world_preflight_height,
		texture_stats->world_plan_texture_uploads,
		texture_stats->world_plan_lightmap_uploads,
		(texture_stats->world_plan_lightmap_texels * 4 + 1023) / 1024,
		(texture_stats->world_stage_lightmap_texels * 4 + 1023) / 1024,
		texture_stats->world_replay_lightmap_uploads,
		(texture_stats->world_replay_lightmap_texels * 4 + 1023) / 1024,
		texture_stats->world_resident_textures,
		texture_stats->world_upload_lightmap_uploads,
		(texture_stats->world_upload_lightmap_texels * 4 + 1023) / 1024,
		texture_stats->world_replay_lightmap_checksum);
	Draw_String(4, 57, line);
	snprintf(line, sizeof(line),
		"GC%i:%i/%i GL%i/%i AL%i/%i AO%i VM%i"
		#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
		" WG%i"
		#endif
		#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
		" WS%i"
		#endif
		#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
		" WP%i"
		#endif
		#ifdef PS2_GS_ALIAS_PACKET_BATCH
		" AP%i"
		#endif
		" D%i SP%i/%i/%i P%i/%i T%i/%i/%i",
		texture_stats->world_colour_active,
		texture_stats->world_colour_surfaces,
		texture_stats->world_colour_surfaces_expected,
		texture_stats->world_colour_lightmaps,
		texture_stats->world_colour_lightmaps_expected,
		texture_stats->alias_models, texture_stats->alias_triangles,
		texture_stats->alias_owned_models,
		texture_stats->alias_viewmodel_triangles,
		#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
		PS2_GS_ViewModelGSColourOwner(),
		#endif
		#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
		r_viewmodel_software_draws,
		#endif
		#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
		PS2_GS_ViewModelPacketCount(),
		#endif
		#ifdef PS2_GS_ALIAS_PACKET_BATCH
		PS2_GS_AliasPacketCount(),
		#endif
		texture_stats->alias_dropped, texture_stats->sprite_models,
		texture_stats->sprite_triangles, texture_stats->sprite_dropped,
		texture_stats->particles, texture_stats->particles_dropped,
		texture_stats->turbulent_surfaces,
		texture_stats->turbulent_triangles,
		texture_stats->turbulent_dropped);
	Draw_String(4, 65, line);
	#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	snprintf(line, sizeof(line),
		#ifdef PS2_GS_BRUSH_SPAN_CLIP
		"BM E%i/%i S%i C%i/%i R%i X%i/%i CMP",
		#elif defined(PS2_GS_BRUSH_COLOR_COMPARE)
		"BM E%i/%i S%i C%i/%i R%i V%i H%08X CMP",
		#else
		"BM E%i/%i S%i C%i/%i R%i V%i H%08X SW",
		#endif
		texture_stats->brush_entities_visible,
		texture_stats->brush_entities,
		texture_stats->brush_surfaces,
		texture_stats->brush_capture_ready,
		texture_stats->brush_capture_candidates,
		texture_stats->brush_capture_rejected,
		#ifdef PS2_GS_BRUSH_SPAN_CLIP
		texture_stats->brush_span_surfaces,
		texture_stats->brush_span_fragments);
		#else
		texture_stats->brush_capture_vertices,
		texture_stats->brush_capture_checksum);
		#endif
	Draw_String(4, 73, line);
	#endif
	#endif
    #ifdef PS2_START_HALL_AUDIT
    snprintf(line, sizeof(line), "PATH %i GATE %X F%iR%i FIRST %s SUB %s",
        r_world_scan_status, ps2_hall_audit.gate, ps2_hall_audit.ready,
        ps2_hall_audit.reason, PS2_HallFirstName(ps2_hall_audit.first),
        PS2_HallSurfaceName(ps2_hall_audit.surface));
    Draw_String(4, 81, line);
    snprintf(line, sizeof(line), "MASK %i DROP %i REJECT %i UNSAFE %i SKIP %i SKY %i",
        ps2_hall_audit.mask, ps2_hall_audit.dropped,
        ps2_hall_audit.rejected, ps2_hall_audit.depth_skipped, ps2_hall_audit.skipped, ps2_hall_audit.sky_triangles);
    Draw_String(4, 89, line);
    #ifdef PS2_HALL_RESOURCE_AUDIT
    snprintf(line, sizeof(line), "RES %s %ix%i LM %i STAGE %i",
        PS2_HallResourceName(ps2_hall_audit.resource), ps2_hall_audit.width,
        ps2_hall_audit.height, ps2_hall_audit.lightmaps, ps2_hall_audit.stage_texels);
    Draw_String(4, 97, line);
    #endif
    #endif
    #ifdef PS2_GS_UPLOAD_AUDIT
    {
        const ps2_upload_audit_t *audit = PS2_GS_GetUploadAudit();
        const char *names[9]={"BASE","LM-CHECK","SKY","OTHER","LM-DRAW","MODEL","OVERLAY","WATER","PRESENT"};
        /* Pair classes to keep the complete panel within 106 rows. */
        const int pairs[4][2]={{0,1},{4,2},{5,6},{8,7}};
        int row;
        Draw_Fill(0,49,vid.width,57,0);
        for(row=0;row<4;row++) {
            int a=pairs[row][0], b=pairs[row][1];
            snprintf(line,sizeof(line),"PREV %s %u/%uK/%.2f %s %u/%uK/%.2f",
                names[a],audit->calls[a],(audit->bytes[a]+1023)/1024,audit->ms[a],
                names[b],audit->calls[b],(audit->bytes[b]+1023)/1024,audit->ms[b]);
            Draw_String(4,49+8*row,line);
        }
        snprintf(line,sizeof(line),"OTHER %u/%uK/%.2f PREP LM %.2f SKY %.2f NPOT %.2f",
            audit->calls[3],(audit->bytes[3]+1023)/1024,audit->ms[3],
            audit->light_ms,audit->sky_ms,audit->npot_ms);
        Draw_String(4,81,line);
        snprintf(line,sizeof(line),"PATH %i F%iR%i RES %s LIGHT BUILD %u DRAW %u",
            r_world_scan_status,ps2_hall_audit.ready,ps2_hall_audit.reason,
            PS2_HallResourceName(ps2_hall_audit.resource),audit->light_builds,audit->calls[4]);
        Draw_String(4,89,line);
        snprintf(line,sizeof(line),"FIRST %s SKIP %i SKY TRI %i",
            PS2_HallFirstName(ps2_hall_audit.first),ps2_hall_audit.skipped,
            ps2_hall_audit.sky_triangles);
        Draw_String(4,97,line);
    }
    #endif

    #ifdef PS2_WORLD_STAGE_AUDIT
    {
        const ps2_world_audit_t *a=PS2_WAGet();
        Draw_Fill(0,49,vid.width,57,0);
        snprintf(line,sizeof(line),"PREV WALK %.2f CAP %.2f CLIP %.2f",a->ms[WA_WALK],a->ms[WA_CAPTURE],a->ms[WA_CLIP]);Draw_String(4,49,line);
        snprintf(line,sizeof(line),"PROJECT %.2f QUEUE %.2f PREF %.2f",a->ms[WA_PROJECT],a->ms[WA_QUEUE],a->ms[WA_PREFLIGHT]);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"LIGHT %.2f SKY %.2f RESID %.2f",a->ms[WA_LIGHT],a->ms[WA_SKY],a->ms[WA_RESIDENCY]);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"WORLD %.2f COVER %.2f GEOM %.2f",a->ms[WA_WORLD],a->ms[WA_COVER],a->ms[WA_GEOMETRY]);Draw_String(4,73,line);
        snprintf(line,sizeof(line),"MATERIAL %.2f PACK %.2f UPLOAD %.2f",a->ms[WA_MATERIAL],a->ms[WA_PACKET],a->ms[WA_UPLOAD]);Draw_String(4,81,line);
        snprintf(line,sizeof(line),"SEND %.2f WAIT %.2f VSYNC %.2f",a->ms[WA_SEND],a->ms[WA_WAIT],a->ms[WA_PRESENT]);Draw_String(4,89,line);
        snprintf(line,sizeof(line),"PATH %i F%iR%i RES %s PK %u TX %u ERR %u",r_world_scan_status,ps2_hall_audit.ready,ps2_hall_audit.reason,PS2_HallResourceName(ps2_hall_audit.resource),a->calls[WA_PACKET],a->calls[WA_UPLOAD],a->errors);Draw_String(4,97,line);
    }
    #endif

    #ifdef PS2_PACING_AUDIT
    {
        const ps2_pacing_audit_t *a=PS2_PacingGet();
        Draw_Fill(0,49,vid.width,33,0);
        snprintf(line,sizeof(line),"PREV FRAME %.2f WORK %.2f WAIT %.2f",a->frame_ms,a->work_ms,a->wait_ms);Draw_String(4,49,line);
        snprintf(line,sizeof(line),"EE %.2f GS-NOWAIT %.2f GAP %.2f",a->ee_ms,a->gs_ms,a->gap_ms);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"FILTER %u /%.2f INPUT %.2f SIM %.2f",a->rejected,a->filter_input_ms,a->input_ms,a->sim_ms);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"ACCEPT %u VSYNC %u FINISH %u VALID %u",a->accepted,a->vsync,a->finish_waits,a->valid);Draw_String(4,73,line);
    }
    #endif

    #ifdef PS2_GS_WORLD_UPLOAD_CHAIN
    {
        unsigned joins,qwords;
        PS2_GS_WorldChainStats(&joins,&qwords);
        Draw_Fill(0,73,vid.width,9,0);
        #ifdef PS2_GS_LIGHTMAP_PAGES
        unsigned uploads,draws,fallbacks;
        PS2_GS_LightmapPageStats(&uploads,&draws,&fallbacks);
        #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
        unsigned keeps,drops;
        PS2_GS_PageResidencyStats(&keeps,&drops);
        #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
        #ifdef PS2_GS_WORLD_CACHE_PROTECT
        unsigned hits,misses,avoids;
        PS2_GS_WorldCacheStats(&hits,&misses,&avoids);
        snprintf(line,sizeof(line),"PREV BASE H%u M%u A%u LM P%u D%u F%u RF%u",hits,misses,avoids,uploads,draws,fallbacks,PS2_GS_RefreshUploadSkips());
        #else
        snprintf(line,sizeof(line),"PREV LM P%u D%u F%u RF SKIP %u",uploads,draws,fallbacks,PS2_GS_RefreshUploadSkips());
        #endif
        #else
        snprintf(line,sizeof(line),"PREV LM PAGE %u DRAW %u FALL %u KEEP %u",uploads,draws,fallbacks,keeps);
        #endif
        #else
        snprintf(line,sizeof(line),"PREV LM PAGE %u DRAW %u FALL %u",uploads,draws,fallbacks);
        #endif
        #elif defined(PS2_GS_LIGHTMAP_STREAM_REUSE)
        unsigned reuses,attempts;
        PS2_GS_LightmapStreamStats(&reuses,&attempts);
        snprintf(line,sizeof(line),"PREV LM REUSE %u/%u CHAIN %u",reuses,attempts,joins);
        #else
        snprintf(line,sizeof(line),"PREV CHAIN JOIN %u GEOM QW %u",joins,qwords);
        #endif
        Draw_String(4,73,line);
    }
    #endif
    #ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
    {
        const ps2_lightmap_audit_t *a = PS2_LMAuditGet();
        Draw_Fill(0,49,vid.width,33,0);
        snprintf(line,sizeof(line),"PREV LM N %u UNIQUE %u DUP %u",a->total,a->unique,a->duplicates);Draw_String(4,49,line);
        snprintf(line,sizeof(line),"BYTES ALL %u UNIQUE %u PAD %u",a->bytes,a->unique_bytes,a->padded_bytes);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"IDEAL8 HIT %u SEQ %u PAGE128 %u",a->ideal8_hits,a->consecutive,a->pages);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"BATCH %u BAD %u DIAGNOSTIC ONLY",a->batches,a->invalid);Draw_String(4,73,line);
    }
    #endif
    #ifdef PS2_GS_PAGE_AUDIT
    {
        const ps2_page_audit_t *a = PS2_PAGet();
        double rest = a->ms[PA_WORLD] - a->ms[PA_PLAN] - a->ms[PA_FILL] -
            a->ms[PA_PAGE_BUILD] - a->ms[PA_PAGE_CACHE] - a->ms[PA_PAGE_DMA] -
            a->ms[PA_OTHER_UPLOAD] - a->ms[PA_PACKET_CACHE] - a->ms[PA_PACKET_DMA];
        Draw_Fill(0,49,vid.width,33,0);
        #ifdef PS2_GS_CACHE_PREP_AUDIT
        (void)rest;
        snprintf(line,sizeof(line),"WORLD %.2f CACHE %.2f RESMP %.2f E%u",a->ms[PA_WORLD],a->ms[PA_TEXTURE_PREP],a->ms[PA_RESAMPLE],a->errors);Draw_String(4,49,line);
        snprintf(line,sizeof(line),"H %u MISS %u REFRESH %u BAD %u EV %u",a->cache[PC_HIT],a->cache[PC_MISS],a->cache[PC_REFRESH],a->cache[PC_INVALID],a->cache[PC_EVICT]);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"POT %u NPOT %u IN %u OUT %u",a->cache[PC_POT],a->calls[PA_RESAMPLE],a->cache[PC_INPUT_BYTES],a->cache[PC_OUTPUT_BYTES]);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"UP %u MS %.2f PROBE64 %.2f N%u",a->cache[PC_BASE_UPLOAD],a->ms[PA_OTHER_UPLOAD],a->ms[PA_PROBE],a->calls[PA_TEXTURE_PREP]);Draw_String(4,73,line);
        #else
        snprintf(line,sizeof(line),"PREV WORLD %.2f PLAN %.2f FILL %.2f",a->ms[PA_WORLD],a->ms[PA_PLAN],a->ms[PA_FILL]);Draw_String(4,49,line);
        #ifdef PS2_GS_WORLD_REST_AUDIT
        double page = a->ms[PA_PAGE_BUILD] + a->ms[PA_PAGE_CACHE] + a->ms[PA_PAGE_DMA];
        double packet = a->ms[PA_PACKET_CACHE] + a->ms[PA_PACKET_DMA];
        rest -= a->ms[PA_STATE_CACHE] + a->ms[PA_STATE_SEND] + a->ms[PA_STATE_WAIT] + a->ms[PA_GEOMETRY];
        #ifdef PS2_GS_WORLD_MATERIAL_AUDIT
        double io = page + packet + a->ms[PA_OTHER_UPLOAD] + a->ms[PA_STATE_CACHE] + a->ms[PA_STATE_SEND] + a->ms[PA_STATE_WAIT];
        unsigned scopes = a->calls[PA_BASE_MATERIAL] + a->calls[PA_LIGHT_MATERIAL] + a->calls[PA_TEXTURE_PREP] + a->calls[PA_GROUP];
        rest -= a->ms[PA_BASE_MATERIAL] + a->ms[PA_LIGHT_MATERIAL] + a->ms[PA_TEXTURE_PREP] + a->ms[PA_GROUP];
        snprintf(line,sizeof(line),"MAT B %.2f LM %.2f CACHE %.2f GROUP %.2f",a->ms[PA_BASE_MATERIAL],a->ms[PA_LIGHT_MATERIAL],a->ms[PA_TEXTURE_PREP],a->ms[PA_GROUP]);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"GEOM %.2f REST %.2f IO %.2f",a->ms[PA_GEOMETRY],rest,io);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"PROBE64 %.2f EMPTY %.2f N%u E%u",a->ms[PA_PROBE],a->ms[PA_EMPTY],scopes,a->errors);Draw_String(4,73,line);
        #else
        snprintf(line,sizeof(line),"STATE C %.2f SEND %.2f WAIT %.2f",a->ms[PA_STATE_CACHE],a->ms[PA_STATE_SEND],a->ms[PA_STATE_WAIT]);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"GEOM %.2f REST %.2f PK %.2f PG %.2f",a->ms[PA_GEOMETRY],rest,packet,page);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"PG %u ST %u UP %.2f VS %.2f E%u",a->calls[PA_PAGE_DMA],a->calls[PA_STATE_WAIT],a->ms[PA_OTHER_UPLOAD],a->ms[PA_VSYNC],a->errors);Draw_String(4,73,line);
        #endif
        #else
        snprintf(line,sizeof(line),"PAGE BUILD %.2f CACHE %.2f DMA %.2f",a->ms[PA_PAGE_BUILD],a->ms[PA_PAGE_CACHE],a->ms[PA_PAGE_DMA]);Draw_String(4,57,line);
        snprintf(line,sizeof(line),"PK CACHE %.2f DMA %.2f REST %.2f",a->ms[PA_PACKET_CACHE],a->ms[PA_PACKET_DMA],rest);Draw_String(4,65,line);
        snprintf(line,sizeof(line),"PG %u PK %u OTHERUP %.2f VSYNC %.2f E%u",a->calls[PA_PAGE_DMA],a->calls[PA_PACKET_DMA],a->ms[PA_OTHER_UPLOAD],a->ms[PA_VSYNC],a->errors);Draw_String(4,73,line);
        #endif
        #endif
    }
    #endif

}
#endif

void ResetFrameBuffer(void)
{
	//int mem;
	//int pwidth;

	if (d_pzbuffer)
	{
		D_FlushCaches ();
		Hunk_FreeToHighMark (highhunkmark);
		d_pzbuffer = NULL;
	}
	highhunkmark = Hunk_HighMark ();

// alloc an extra line in case we want to wrap, and allocate the z-buffer
	buffersize = vid.width * vid.height * sizeof (*d_pzbuffer);
	#if defined(PS2_GS_SOFTWARE_DEPTH_UPLOAD) && \
		!defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16)
	/* Keep the Z32 transfer stage inside Quake's existing 24 MB hunk. A static
	 * 640x224 array pushed the EE image plus hunk reservation against the
	 * console's 32 MB ceiling and returned directly to PS2 Browser. */
	buffersize += vid.width * vid.height *
		sizeof (*software_depth_upload_buffer);
	#endif

	surfcachesize = D_SurfaceCacheForRes (vid.width, vid.height);

	buffersize += surfcachesize;

	d_pzbuffer = Hunk_HighAllocName (buffersize, "video");
	if (d_pzbuffer == NULL)
		Sys_Error ("Not enough memory for video mode\n");

	#if defined(PS2_GS_SOFTWARE_DEPTH_UPLOAD) && \
		!defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16)
	software_depth_upload_buffer = (uint32 *)((byte *)d_pzbuffer +
		vid.width * vid.height * sizeof (*d_pzbuffer));
	surfcache = (byte *)software_depth_upload_buffer +
		vid.width * vid.height * sizeof (*software_depth_upload_buffer);
	#else
	surfcache = (byte *) d_pzbuffer +
		vid.width * vid.height * sizeof (*d_pzbuffer);
	#endif

	D_InitCaches(surfcache, surfcachesize);

	vid.buffer = vid_buffer;
	vid.conbuffer = vid.buffer;
}

void VID_SetPalette (unsigned char *palette)
{
	int i;
	for (i=0 ; i<256 ; i++)
	{
		palette32[i] =
			((uint32)palette[i*3]       << 0)  |
			((uint32)palette[i*3+1]     << 8)  |
			((uint32)palette[i*3+2]     << 16) |
			((uint32)255                << 24);
	}
#ifdef PS2_EXPERIMENTAL_GS
	gs_set_texture_palette(palette);
#endif
}

void	VID_ShiftPalette (unsigned char *palette)
{
	VID_SetPalette(palette);
}

void	VID_Init (unsigned char *palette)
{
	ignorenext=0;
	vid.width = BASEWIDTH;
	vid.height = BASEHEIGHT;
	vid.maxwarpwidth = WARP_WIDTH;
	vid.maxwarpheight = WARP_HEIGHT;
	vid.numpages = 2;
	vid.colormap = host_colormap;
	vid.fullbright = 256 - LittleLong (*((int *)vid.colormap + 2048));

	verbose=COM_CheckParm("-verbose");
	
	vid_buffer = memalign(64, vid.width*vid.height);
	if (vid_buffer == NULL)
		Sys_Error ("Unable to allocate video buffer");
	
	ResetFrameBuffer();

	vid.rowbytes = vid.width;
	vid.buffer = vid_buffer;
	vid.direct = 0;
	vid.conbuffer = vid_buffer;
	vid.conrowbytes = vid.rowbytes;
	vid.conwidth = vid.width;
	vid.conheight = vid.height;
	vid.aspect = ((float)vid.height / (float)vid.width) * (320.0 / 240.0);

	#ifdef _NTSC
	/*
	 * Current PS2SDK NTSC timing uses an origin of (652, 26) for a
	 * 2560x224 display area.  The old port used y=36, which pushed the
	 * picture down by ten scanlines and clipped the status bar on CRTs.
	 */
	GS_MODE mode = {2,BASEWIDTH,224,0,32,HORIZONTAL_MAGNIFICATION,652,26};//NTSC-NI
	#endif
	#ifdef _VESA
	GS_MODE mode = {0x1C,BASEWIDTH,480,0,32,HORIZONTAL_MAGNIFICATION,356,18}; //VESA 75 Hz
    #endif
    #ifdef _PAL
	GS_MODE mode = {3,BASEWIDTH,480,0,32,HORIZONTAL_MAGNIFICATION,656,35}; //PAL
	#endif
	gs_init(mode);
	fill_rect(0, 0, BASEWIDTH, BASEHEIGHT);
	VID_SetPalette(palette);
}

void	VID_Shutdown (void)
{
	Con_Printf("VID_Shutdown\n");
}

#ifdef PS2_FRAME_PROFILE
double ps2_frame_seconds[FP_BUCKETS];
unsigned ps2_frame_samples, ps2_frame_negative;
#ifdef PS2_WORLD_COST_PROFILE
double ps2_world_cost_seconds[4][WC_BUCKETS];
unsigned ps2_world_cost_counts[4], ps2_world_failure_counts[9];
#ifdef PS2_WORLD_FORCE_PROFILE
int ps2_world_force_detail, ps2_world_force_mask;
unsigned ps2_world_force_counts[12], ps2_world_force_masks[4];
#ifdef PS2_WORLD_SURFACE_PROFILE
int ps2_world_surface_detail;
unsigned ps2_world_surface_counts[12];
#endif
#endif
#endif
#ifdef PS2_WORLD_SCAN_BYPASS
unsigned ps2_world_scan_counts[3];
#endif
#ifdef PS2_WORLD_DEPTH_DEFER
unsigned ps2_depth_defer_counts[3];
#endif
#ifdef PS2_WORLD_DEPTH_PROFILE
unsigned ps2_depth_current[3], ps2_depth_max_hw;
double ps2_depth_counts[3][3], ps2_depth_seconds[3];
#endif
#ifdef PS2_GS_ALIAS_DEFER_RASTER
unsigned ps2_alias_defer_counts[3];
#ifdef PS2_GS_ALIAS_DEFER_DETAIL
unsigned ps2_alias_blocker_counts[8];
#endif
#endif
static double frame_profile_previous;
#ifdef PS2_OTHER_PROFILE
double ps2_other_seconds[OP_BUCKETS];
double ps2_screen_start, ps2_view_start, ps2_view_end, ps2_video_start;
#ifdef PS2_RENDER_REST_PROFILE
double ps2_render_rest_current[RP_BUCKETS], ps2_render_rest_seconds[RP_BUCKETS];
#endif
#endif
#ifdef PS2_CACHE_PROFILE
double ps2_cp_sum[SCP_BUCKETS], ps2_cp_generate_sum;
void PS2_CacheProfileBegin(void)
{
	memset(ps2_cp_current, 0, sizeof(unsigned) * SCP_BUCKETS);
	ps2_cp_generate_current = 0;
}
#endif
#ifdef PS2_SCAN_PROFILE
double ps2_scan_current[SP_BUCKETS], ps2_scan_seconds[SP_BUCKETS];
void PS2_ScanProfileSet(double scan, double surfaces, double cache, double color, double z)
{
	ps2_scan_current[SP_CACHE] = cache;
	ps2_scan_current[SP_COLOR] = color;
	ps2_scan_current[SP_Z] = z;
	ps2_scan_current[SP_SURFACE_REST] = surfaces - cache - color - z;
	ps2_scan_current[SP_SCAN_REST] = scan - surfaces;
	ps2_scan_current[SP_TOTAL] = scan;
#ifdef PS2_SCAN_WORK_PROFILE
	ps2_scan_current[SP_CAPTURE] = ps2_scan_capture_time;
	ps2_scan_current[SP_JOURNAL] = ps2_scan_journal_time;
	ps2_scan_current[SP_EDGES] = ps2_scan_edges_time;
	ps2_scan_current[SP_AUDIO] = ps2_scan_audio_time;
	ps2_scan_current[SP_SURFACE_REST] -= ps2_scan_capture_time + ps2_scan_journal_time;
	ps2_scan_current[SP_SCAN_REST] -= ps2_scan_edges_time + ps2_scan_audio_time;
#endif
#ifdef PS2_EDGE_WORK_PROFILE
	ps2_scan_current[SP_INSERT] = ps2_edge_parts[EP_INSERT];
	ps2_scan_current[SP_SPANS] = ps2_edge_parts[EP_SPANS];
	ps2_scan_current[SP_REMOVE] = ps2_edge_parts[EP_REMOVE];
	ps2_scan_current[SP_STEP] = ps2_edge_parts[EP_STEP];
	ps2_scan_current[SP_EDGE_REST] = ps2_scan_edges_time -
		ps2_edge_parts[EP_INSERT] - ps2_edge_parts[EP_SPANS] -
		ps2_edge_parts[EP_REMOVE] - ps2_edge_parts[EP_STEP];
#endif
	#ifdef PS2_COLOR_PROFILE
	ps2_scan_current[SP_ORDINARY] = ps2_color_parts[CP_ORDINARY];
	ps2_scan_current[SP_WATER] = ps2_color_parts[CP_WATER];
	ps2_scan_current[SP_SKY] = ps2_color_parts[CP_SKY];
	ps2_scan_current[SP_BACKGROUND] = ps2_color_parts[CP_BACKGROUND];
	#endif
}
#endif

#include "ps2_gs_profile.h"
#ifdef PS2_WORLD_DEFER_PROFILE
double ps2_wdp_face_sum[WDP_BUCKETS], ps2_wdp_pixel_sum[WDP_BUCKETS],
ps2_wdp_time_sum[WDP_BUCKETS];
#endif
void PS2_FrameProfileReset(void)
{
#ifdef PS2_WORLD_DEFER_PROFILE
	memset(ps2_wdp_face_sum, 0, sizeof(ps2_wdp_face_sum));
	memset(ps2_wdp_pixel_sum, 0, sizeof(ps2_wdp_pixel_sum));
	memset(ps2_wdp_time_sum, 0, sizeof(ps2_wdp_time_sum));
#endif
#ifdef PS2_CACHE_PROFILE
	memset(ps2_cp_sum, 0, sizeof(ps2_cp_sum));
	ps2_cp_generate_sum = 0;
	PS2_CacheProfileBegin();
#endif
#ifdef PS2_LAZY_PROFILE
	memset(ps2_lp_sum, 0, sizeof(ps2_lp_sum));
#endif
	memset(ps2_frame_seconds, 0, sizeof(ps2_frame_seconds));
	ps2_frame_samples = ps2_frame_negative = 0;
	#ifdef PS2_WORLD_COST_PROFILE
	memset(ps2_world_cost_seconds, 0, sizeof(ps2_world_cost_seconds));
	memset(ps2_world_cost_counts, 0, sizeof(ps2_world_cost_counts));
	memset(ps2_world_failure_counts, 0, sizeof(ps2_world_failure_counts));
#ifdef PS2_WORLD_FORCE_PROFILE
 memset(ps2_world_force_counts, 0, sizeof(ps2_world_force_counts));
 memset(ps2_world_force_masks, 0, sizeof(ps2_world_force_masks));
#ifdef PS2_WORLD_SURFACE_PROFILE
 memset(ps2_world_surface_counts, 0, sizeof(ps2_world_surface_counts));
#endif
#endif
	#endif
	#ifdef PS2_WORLD_SCAN_BYPASS
	memset(ps2_world_scan_counts, 0, sizeof(ps2_world_scan_counts));
	#endif
	#ifdef PS2_WORLD_DEPTH_DEFER
	memset(ps2_depth_defer_counts, 0, sizeof(ps2_depth_defer_counts));
	#endif
	#ifdef PS2_WORLD_DEPTH_PROFILE
	memset(ps2_depth_counts, 0, sizeof(ps2_depth_counts));
	memset(ps2_depth_seconds, 0, sizeof(ps2_depth_seconds));
	ps2_depth_max_hw = 0;
	#endif
	#ifdef PS2_GS_ALIAS_DEFER_RASTER
	memset(ps2_alias_defer_counts, 0, sizeof(ps2_alias_defer_counts));
	#ifdef PS2_GS_ALIAS_DEFER_DETAIL
	memset(ps2_alias_blocker_counts, 0, sizeof(ps2_alias_blocker_counts));
	#endif
	#endif
	frame_profile_previous = 0;
	#ifdef PS2_OTHER_PROFILE
	memset(ps2_other_seconds, 0, sizeof(ps2_other_seconds));
	#ifdef PS2_RENDER_REST_PROFILE
	memset(ps2_render_rest_seconds, 0, sizeof(ps2_render_rest_seconds));
	memset(ps2_render_rest_current, 0, sizeof(ps2_render_rest_current));
	#endif
	#endif
	#ifdef PS2_SCAN_PROFILE
	memset(ps2_scan_seconds, 0, sizeof(ps2_scan_seconds));
	memset(ps2_scan_current, 0, sizeof(ps2_scan_current));
	#endif
	#ifdef PS2_GS_PROFILE
	memset(ps2_gp_seconds, 0, sizeof(ps2_gp_seconds));
	memset(ps2_gp_counts, 0, sizeof(ps2_gp_counts));
	#endif
}

void PS2_FrameProfileRecord(double now, const double *stages, int eligible)
{
	double total, accounted = 0;
	int i;
	if (!eligible) { frame_profile_previous = 0; return; }
	if (frame_profile_previous > 0)
	{
		total = now - frame_profile_previous;
		for (i = 0; i < FP_OTHER; ++i)
		{
			ps2_frame_seconds[i] += stages[i];
			accounted += stages[i];
		}
		/* Preserve signed residuals so bad boundaries are visible, not hidden. */
		ps2_frame_seconds[FP_OTHER] += total - accounted;
		#ifdef PS2_OTHER_PROFILE
		{
			double render = 0;
			for (i = FP_WORLD; i <= FP_PARTICLE; ++i) render += stages[i];
			ps2_other_seconds[OP_HOST] += ps2_screen_start - frame_profile_previous;
			ps2_other_seconds[OP_SCREEN] += ps2_view_start - ps2_screen_start;
			ps2_other_seconds[OP_RENDER] += ps2_view_end - ps2_view_start - render;
			ps2_other_seconds[OP_HUD] += ps2_video_start - ps2_view_end;
			#ifdef PS2_RENDER_REST_PROFILE
			for (i = 0; i < RP_BUCKETS; ++i)
				ps2_render_rest_seconds[i] += ps2_render_rest_current[i];
			#endif
		}
		#endif
		ps2_frame_seconds[FP_TOTAL] += total;
		if (accounted > total) ps2_frame_negative++;
		ps2_frame_samples++;
		#ifdef PS2_WORLD_COST_PROFILE
		if (r_world_scan_status >= 0 && r_world_scan_status < 4)
		{
			int bucket = r_world_scan_status;
			ps2_world_cost_counts[bucket]++;
			ps2_world_cost_seconds[bucket][WC_TOTAL] += total;
			ps2_world_cost_seconds[bucket][WC_INVENTORY] += ps2_world_cost_current[0];
			ps2_world_cost_seconds[bucket][WC_REBUILD] += ps2_world_cost_current[1];
			ps2_world_cost_seconds[bucket][WC_CAPTURE] += stages[FP_WORLD] + stages[FP_BRUSH];
			ps2_world_cost_seconds[bucket][WC_PRESENT] += stages[FP_PRESENT];
			ps2_world_cost_seconds[bucket][WC_ENTITIES] += stages[FP_ENTITY] + stages[FP_WEAPON];
			if (bucket == 3 && ps2_world_failure_class >= 0 && ps2_world_failure_class < 9)
				ps2_world_failure_counts[ps2_world_failure_class]++;
#ifdef PS2_WORLD_FORCE_PROFILE
 if (bucket == 3) {
#ifdef PS2_WORLD_SURFACE_PROFILE
  int detail = ps2_world_force_detail == 8 ? ps2_world_surface_detail : 11;
  if (detail >= 0 && detail < 12) ps2_world_surface_counts[detail]++;
#endif
  if (ps2_world_force_detail >= 0 && ps2_world_force_detail < 12)
   ps2_world_force_counts[ps2_world_force_detail]++;
  if (ps2_world_force_mask >= 0 && ps2_world_force_mask < 4)
   ps2_world_force_masks[ps2_world_force_mask]++;
 }
#endif
		}
		#endif
		#ifdef PS2_WORLD_SCAN_BYPASS
		if (r_world_scan_status >= 1 && r_world_scan_status <= 3)
			ps2_world_scan_counts[r_world_scan_status - 1]++;
		#endif
		#ifdef PS2_WORLD_DEPTH_DEFER
		if (ps2_depth_defer_status >= 2 && ps2_depth_defer_status <= 4)
			ps2_depth_defer_counts[ps2_depth_defer_status - 2]++;
		#endif
		#ifdef PS2_GS_ALIAS_DEFER_RASTER
		if (r_alias_defer_status >= 1 && r_alias_defer_status <= 3)
			ps2_alias_defer_counts[r_alias_defer_status - 1]++;
		#ifdef PS2_WORLD_DEPTH_PROFILE
		if (r_alias_defer_status >= 1 && r_alias_defer_status <= 3)
		{
			int bucket = r_alias_defer_status - 1;
			for (i = 0; i < 3; ++i) ps2_depth_counts[bucket][i] += ps2_depth_current[i];
			ps2_depth_seconds[bucket] += ps2_surface_z_time;
			if (bucket == 0 && ps2_depth_current[1] > ps2_depth_max_hw)
				ps2_depth_max_hw = ps2_depth_current[1];
		}
		#endif
		#ifdef PS2_GS_ALIAS_DEFER_DETAIL
		if (r_alias_defer_status == 3 && r_alias_defer_blockers >= 0 && r_alias_defer_blockers < 8)
			ps2_alias_blocker_counts[r_alias_defer_blockers]++;
		#endif
		#endif
#ifdef PS2_WORLD_DEFER_PROFILE
		for (i = 0; i < WDP_BUCKETS; ++i)
		{
			ps2_wdp_face_sum[i] += ps2_wdp_faces[i];
			ps2_wdp_pixel_sum[i] += ps2_wdp_pixels[i];
			ps2_wdp_time_sum[i] += ps2_wdp_time[i];
		}
#endif
#ifdef PS2_CACHE_PROFILE
		for (i = 0; i < SCP_BUCKETS; ++i)
			ps2_cp_sum[i] += ps2_cp_current[i];
		ps2_cp_generate_sum += ps2_cp_generate_current;
#endif
#ifdef PS2_LAZY_PROFILE
		for (i=0;i<LP_BUCKETS;++i)
			ps2_lp_sum[i] += i<3 ? ps2_lp_time[i] : ps2_lp_count[i];
#endif
		#ifdef PS2_SCAN_PROFILE
		for (i = 0; i < SP_BUCKETS; ++i) ps2_scan_seconds[i] += ps2_scan_current[i];
		#endif
		#ifdef PS2_GS_PROFILE
		for (i = 0; i < GP_BUCKETS; ++i) ps2_gp_seconds[i] += ps2_gp_current[i];
		for (i = 0; i < GP_COUNTS; ++i) ps2_gp_counts[i] += ps2_gp_flags[i];
		#endif
	}
	frame_profile_previous = now;
}
#endif
	
void	VID_Update (vrect_t *rects)
{
#ifdef PS2_DEMO_WARP_PROFILE
    float demo_present_start = r_frame_warped ? CL_PS2_DemoWarpStart() : -1;
#endif
	#ifdef PS2_DEMO1_BENCHMARK
	qboolean benchmark_results;
	#endif
	extern int scr_fullupdate;
	#ifdef PS2_DIAGNOSTIC_METRICS
	float convert_end;
	float frame_end;
	float update_start;
	float upload_start;
	#endif
	int hud_source_x;
	int hud_top;
	int source_offset;
	int x;
	int y;
	byte pixel;

	scr_fullupdate = 0;
	#ifdef PS2_DEMO1_BENCHMARK
	benchmark_results = CL_PS2_DrawBenchmarkResults();
	#ifdef PS2_GS_WORLD_BATCH
	if (benchmark_results)
	{
		/* Playback has disconnected, so R_RenderView no longer resets queues.
		 * The results are a complete 2D frame, not the last captured GS scene.
		 * Clear stale geometry and its presentation ownership before upload. */
		PS2_GS_TextureCacheBeginFrame();
	}
	#endif
	#endif

	#ifdef PS2_DIAGNOSTIC_METRICS
	update_start = Sys_FloatTime();
#if !defined(PS2_VISUAL_TEST) || (defined(PS2_LIFT_TEST) && defined(PS2_HUD_OPTIONS))
	if (key_dest != key_menu
	#ifdef PS2_DEMO1_BENCHMARK
		&& !benchmark_results
	#endif
	)
	{
#ifdef PS2_SCENE_BENCH
		if (!PS2_SceneBenchDraw())
#endif
		VID_DrawMetrics();
	}
#endif
	#endif

	/*
	 * Quake's status bar artwork is a fixed 320 pixels wide.  Keep the
	 * world renderer at 640 pixels, but expand only the HUD while converting
	 * the indexed frame to the 32-bit GS upload buffer.
	 */
	/* Menu graphics are already drawn at presentation width. */
	hud_top = key_dest == key_menu ? vid.height : vid.height - sb_lines;
	#ifdef PS2_DEMO1_BENCHMARK
	/* Results use full-width coordinates, not the centered 320px HUD. */
	if (benchmark_results)
		hud_top = vid.height;
	#endif
	hud_source_x = (cl.gametype == GAME_DEATHMATCH)
		? 0
		: (vid.width - 320) / 2;

	#ifdef PS2_EXPERIMENTAL_GS
	#ifdef PS2_DIAGNOSTIC_METRICS
	convert_end = Sys_FloatTime();
	upload_start = convert_end;
	#endif
	#ifdef PS2_GS_WORLD_BATCH
	#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
	PS2_GS_SetSoftwareDepth (d_pzbuffer, software_depth_upload_buffer,
		d_zwidth,
		#ifdef PS2_GS_SOFTWARE_DEPTH_VIEW_HEIGHT
		r_refdef.vrectbottom
		#else
		vid.height
		#endif
		);
	#endif
	#if defined(PS2_DIAGNOSTIC_METRICS) && (!defined(PS2_VISUAL_TEST) || (defined(PS2_LIFT_TEST) && defined(PS2_HUD_OPTIONS)))
    #if defined(PS2_GS_UPLOAD_AUDIT) || (defined(PS2_GS_WARP) && defined(PS2_HALL_RESOURCE_AUDIT))
    gs_set_metrics_overlay(vid.width, 106, vid.buffer);
    #elif defined(PS2_SCENE_BENCH)
    gs_set_metrics_overlay(vid.width, 106, vid.buffer);
    #elif defined(PS2_GS_BRUSH_DIAGNOSTICS)
	gs_set_metrics_overlay(vid.width, 82, vid.buffer);
	#else
	gs_set_metrics_overlay(vid.width, 74, vid.buffer);
	#endif
	#else
	gs_set_metrics_overlay(0, 0, NULL);
	#endif
#ifdef PS2_HUD_OPTIONS
	gs_set_crosshair(key_dest == key_game && cls.signon == SIGNONS &&
		!cl.intermission && !scr_con_current && crosshair.value >= 1 ?
		(crosshair.value >= 2 ? 2 : 1) : 0,
		scr_vrect.x + scr_vrect.width / 2 + cl_crossx.value,
		scr_vrect.y + scr_vrect.height / 2 + cl_crossy.value);
#if !defined(PS2_VISUAL_TEST) || (defined(PS2_LIFT_TEST) && defined(PS2_HUD_OPTIONS))
	if (ps2_diagnostics.value < 1)
		gs_set_metrics_overlay(0, 0, NULL);
	else if (ps2_diagnostics.value < 2)
		gs_set_metrics_overlay(80, 10, &fps_strip[0][0]);
#endif
#endif
	if (key_dest == key_menu
	#ifdef PS2_DEMO1_BENCHMARK
		|| benchmark_results
	#endif
	)
		gs_set_metrics_overlay(0, 0, NULL);
	#ifdef PS2_GS_EXCLUSIVE_OWNERSHIP
	if (entity_overlay_active && (!r_frame_warped
#ifdef PS2_GS_WARP_NATIVE
		|| PS2_GS_WarpNativeScene()
#endif
		)
		#ifdef PS2_DEMO1_BENCHMARK
		&& !benchmark_results
		#endif
		)
		gs_set_entity_overlay(vid.width, vid.height, entity_overlay);
	else
		gs_set_entity_overlay(0, 0, NULL);
	#endif
	if (viewmodel_overlay_active && (!r_frame_warped
#ifdef PS2_GS_WARP_NATIVE
		|| PS2_GS_WarpNativeScene()
#endif
		)
		#ifdef PS2_DEMO1_BENCHMARK
		&& !benchmark_results
		#endif
		#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
		&& !PS2_GS_ViewModelGSColourOwner()
		#endif
		)
	{
		int overlay_pixels = PS2_VIEWMODEL_OVERLAY_WIDTH *
			PS2_VIEWMODEL_OVERLAY_HEIGHT;
		for (x = 0; x < overlay_pixels; ++x)
			viewmodel_rgba[x] = viewmodel_mask[x]
				? ((palette32[viewmodel_pixels[x]] & 0x00FFFFFF) |
					0x80000000)
				: 0;
		gs_set_viewmodel_overlay(viewmodel_capture_x, viewmodel_capture_y,
			PS2_VIEWMODEL_OVERLAY_WIDTH, PS2_VIEWMODEL_OVERLAY_HEIGHT,
			viewmodel_rgba);
	}
	else
	{
		gs_set_viewmodel_overlay(0, 0, 0, 0, NULL);
	}
	#endif
	put_image8(vid.width, vid.height, vid.buffer, hud_top, hud_source_x,
		key_dest == key_game && (!r_frame_warped
#ifdef PS2_GS_WARP_NATIVE
			|| PS2_GS_WarpNativeScene()
#endif
			)
		#ifdef PS2_DEMO1_BENCHMARK
		&& !benchmark_results
		#endif
		);
	#else
	for (y = 0; y < vid.height; y++)
	{
		for (x = 0; x < vid.width; x++)
		{
			if (vid.width == 640 && sb_lines > 0 && y >= hud_top)
				source_offset = y * vid.rowbytes + hud_source_x + (x >> 1);
			else
				source_offset = y * vid.rowbytes + x;

			pixel = vid.buffer[source_offset];
			tmp[y * vid.width + x] = palette32[pixel];
		}
	}

	#ifdef PS2_DIAGNOSTIC_METRICS
	convert_end = Sys_FloatTime();
	upload_start = convert_end;
	#endif
	put_image(0, 0, vid.width, vid.height, (uint32*)tmp);
	#endif
	#ifdef PS2_DIAGNOSTIC_METRICS
    #ifdef PS2_GS_UPLOAD_AUDIT
    /* Submission runs after overlay drawing: retain the completed segment
     * for the next overlay instead of showing reset/current preflight totals. */
    PS2_GS_UploadAuditFinishFrame();
    #ifdef PS2_WORLD_STAGE_AUDIT
    PS2_WAFinishFrame();
    #endif
    #endif
    #ifdef PS2_GS_WORLD_UPLOAD_CHAIN
    PS2_GS_WorldChainFinishFrame();
    #endif
	frame_end = Sys_FloatTime();
    #ifdef PS2_PACING_AUDIT
    PS2_PacingFinish(frame_end, update_start, upload_start);
    #endif
	if (metrics_previous_frame_end > 0.0f)
	{
		float bmodel_ms;
		float cache_ms;
		float color_ms;
		float ee_ms;
		float entities_ms;
		float particles_ms;
		float render_ms;
		float scan_ms;
		float edge_ms;
		float surface_ms;
		float viewmodel_ms;
		float world_ms;
		float z_ms;

		ee_ms = (update_start - metrics_previous_frame_end) * 1000.0f;
		world_ms = (rw_time2 - rw_time1) * 1000.0f;
		bmodel_ms = (db_time2 - db_time1) * 1000.0f;
		scan_ms = (se_time2 - se_time1) * 1000.0f;
		surface_ms = ps2_surface_draw_time * 1000.0f;
		cache_ms = ps2_surface_cache_time * 1000.0f;
		color_ms = ps2_surface_color_time * 1000.0f;
		z_ms = ps2_surface_z_time * 1000.0f;
		edge_ms = scan_ms - surface_ms;
		if (edge_ms < 0.0f)
			edge_ms = 0.0f;
		entities_ms = (de_time2 - de_time1) * 1000.0f;
		viewmodel_ms = (dv_time2 - dv_time1) * 1000.0f;
		particles_ms = (dp_time2 - dp_time1) * 1000.0f;
		render_ms = world_ms + bmodel_ms + scan_ms + entities_ms +
			viewmodel_ms + particles_ms;
		#ifdef PS2_FRAME_PROFILE
		{
			double stages[FP_OTHER] = {
				world_ms * 0.001, bmodel_ms * 0.001, scan_ms * 0.001,
				entities_ms * 0.001, viewmodel_ms * 0.001, particles_ms * 0.001,
				convert_end - update_start, frame_end - upload_start
			};
			#ifdef PS2_GS_PROFILE
			ps2_gp_flags[GP_WARP] = r_frame_warped != 0;
			#endif
			#ifdef PS2_SCAN_PROFILE
			PS2_ScanProfileSet(scan_ms * 0.001, ps2_surface_draw_time,
				ps2_surface_cache_time, ps2_surface_color_time, ps2_surface_z_time);
			#endif
			#ifdef PS2_OTHER_PROFILE
			ps2_video_start = update_start;
			#endif
			PS2_FrameProfileRecord(frame_end, stages,
				cls.timedemo && cls.signon == SIGNONS && key_dest == key_game &&
				host_framecount > cls.td_startframe + 1);
		}
		#endif

		VID_SmoothMetric(&metrics_frame_ms,
			(frame_end - metrics_previous_frame_end) * 1000.0f);
		VID_SmoothMetric(&metrics_ee_ms, ee_ms);
		VID_SmoothMetric(&metrics_convert_ms,
			(convert_end - update_start) * 1000.0f);
		VID_SmoothMetric(&metrics_gs_ms,
			(frame_end - upload_start) * 1000.0f);
		VID_SmoothMetric(&metrics_world_ms, world_ms);
		VID_SmoothMetric(&metrics_bmodel_ms, bmodel_ms);
		VID_SmoothMetric(&metrics_scan_ms, scan_ms);
		VID_SmoothMetric(&metrics_edge_ms, edge_ms);
		VID_SmoothMetric(&metrics_surface_ms, surface_ms);
		VID_SmoothMetric(&metrics_surface_cache_ms, cache_ms);
		VID_SmoothMetric(&metrics_surface_color_ms, color_ms);
		VID_SmoothMetric(&metrics_surface_z_ms, z_ms);
		VID_SmoothMetric(&metrics_entities_ms, entities_ms);
		VID_SmoothMetric(&metrics_viewmodel_ms, viewmodel_ms);
		VID_SmoothMetric(&metrics_particles_ms, particles_ms);
		VID_SmoothMetric(&metrics_other_ms,
			ee_ms > render_ms ? ee_ms - render_ms : 0.0f);
	}
	metrics_previous_frame_end = frame_end;
	#endif
#ifdef PS2_DEMO_WARP_PROFILE
    CL_PS2_DemoWarpEnd(DEMO_WARP_PRESENT, demo_present_start);
#endif
}

/*
================
D_BeginDirectRect
================
*/
void D_BeginDirectRect (int x, int y, byte *pbitmap, int width, int height)
{
}


/*
================
D_EndDirectRect
================
*/
void D_EndDirectRect (int x, int y, int width, int height)
{
}


