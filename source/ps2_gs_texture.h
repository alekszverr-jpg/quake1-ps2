/*
 * Copyright (C) 2026 Quake for PlayStation 2 contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Experimental PSMT8 texture streaming cache for the PS2 GS backend.
 */

#ifndef PS2_GS_TEXTURE_H
#define PS2_GS_TEXTURE_H

typedef struct msurface_s msurface_t;

typedef struct ps2_gs_texture_stats_s
{
	int touches;
	int hits;
	int uploads;
	int evictions;
	int rejected;
	int world_queued;
	int world_drawn;
	int world_triangles;
	int lightmap_surfaces;
	int lightmap_dynamic;
	int lightmap_texels;
	int lightmap_cache_hits;
	int lightmap_cache_uploads;
	int lightmap_cache_slots;
} ps2_gs_texture_stats_t;

#define PS2_GS_WORLD_PROBE_MAX_VERTS 16
#define PS2_GS_WORLD_BATCH_MAX_SURFACES 48

typedef struct ps2_gs_screen_vertex_s
{
	unsigned short x;
	unsigned short y;
	float s;
	float t;
	float lightmap_s;
	float lightmap_t;
	float q;
} ps2_gs_screen_vertex_t;

void PS2_GS_TextureCacheReset(void);
void PS2_GS_TextureCacheBeginFrame(void);
int PS2_GS_TextureCacheTouch(const void *key, int width, int height,
	const unsigned char *pixels);
const ps2_gs_texture_stats_t *PS2_GS_GetTextureStats(void);
void PS2_GS_WorldProbeConsider(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count,
	float screen_area);
void PS2_GS_WorldBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count);

#endif
