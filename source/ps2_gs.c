/*
	vid_ps2_lib.c
	
	by Nicolas Plourde <nicolasplourde@hotmail.com>
	
	Copyright (c) Nicolas Plourde - july 2004
*/

#include <string.h>
#include <kernel.h>
#include <dma.h>
#include <graph.h>
#ifdef PS2_EXPERIMENTAL_GS
#include <graph_vram.h>
#include <gs_gp.h>
#include <gs_psm.h>

/* The project has its own draw.h, so declare these PS2SDK libdraw entry
 * points explicitly instead of relying on an ambiguous include name. */
extern qword_t *draw_texture_transfer(qword_t *q, void *src, int width,
	int height, int psm, int dest, int dest_width);
extern qword_t *draw_texture_flush(qword_t *q);
#endif
#include "ps2_gs.h"
#ifdef PS2_EXPERIMENTAL_GS
#include "ps2_gs_texture.h"
#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
extern void R_AddDynamicSurfaceLights(msurface_t *surf,
	unsigned *light_values);
#endif
#endif

/* Legacy ps2_gs.h aliases EE registers as v0/v1/t0/t1 macros. They collide
 * with the identically named fields in PS2SDK's texrect_t. */
#ifdef PS2_EXPERIMENTAL_GS
#undef v0
#undef v1
#undef t0
#undef t1
#endif

#define MAX_TRANSFER 16384
 
/*
	void ps2_flush_cache(int) - Flushes data cache
*/
void ps2_flush_cache(int command)
{
	FlushCache(command);
}

/*
	void gs_set_imr() -
*/
void gs_set_imr()
{
	GsPutIMR(0x00007700);
}

/*
	void gs_set_crtc(uint8 int_mode, uint8 ntsc_pal, uint8 field_mode) -
*/
void gs_set_crtc(unsigned char int_mode, unsigned char ntsc_pal_vesa, unsigned char field_mode)
{
	SetGsCrt(int_mode, ntsc_pal_vesa, field_mode);
}

/*
	void gs_init(GS_MODE mode) -
	
	GS_MODE VESA_640_480_32_75 = {0x1C,1280,480,1,32,1,356,18}; //VESA 640x480x32 75hertz
*/
// int_mode
#define NON_INTERLACED	0
#define INTERLACED		1

// field_mode
#define FRAME			1
#define FIELD			2

DECLARE_GS_PACKET(gs_dma_buf,160);

static uint16	max_x;
static uint16	max_y;
static uint32	frame_buffer[2];
static uint32	frame_width;
static uint32	frame_psm;
static unsigned int draw_buffer;

#ifdef PS2_EXPERIMENTAL_GS
static uint32 indexed_texture[2];
static uint32 indexed_texture_stride;
static uint32 indexed_texture_height;
static uint32 texture_clut;
static uint32 depth_buffer;
static uint32 texture_clut_data[256] __attribute__((aligned(64)));
static qword_t texture_upload_packet[64] __attribute__((aligned(64)));
static int indexed_presenter_ready;
#ifdef PS2_GS_WORLD_BATCH
static int depth_buffer_ready;
static uint32 viewmodel_texture;
static uint32 viewmodel_texture_stride;
static int viewmodel_texture_ready;
static int viewmodel_overlay_active;
static uint16 viewmodel_overlay_x;
static uint16 viewmodel_overlay_y;
static uint16 viewmodel_overlay_width;
static uint16 viewmodel_overlay_height;
#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH) || \
	defined(PS2_GS_LIGHTMAP_CACHE)
static uint32 lightmap_rgba[32 * 32] __attribute__((aligned(64)));
#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
static unsigned dynamic_lightmap[32 * 32] __attribute__((aligned(64)));
#endif
#endif
#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH)
static uint32 lightmap_probe_texture;
static int lightmap_probe_texture_ready;
#endif
#ifdef PS2_GS_LIGHTMAP_CACHE
/* Keep the first persistent-cache experiment deliberately below the VRAM
 * ceiling.  The 32-slot variant left too little headroom and produced reads
 * from unrelated GS resources on both world geometry and tiny fragments. */
#define GS_LIGHTMAP_CACHE_SLOTS 8
typedef struct gs_lightmap_slot_s
{
	const void *key;
	uint32 address;
	uint32 last_used;
	uint16 width;
	uint16 height;
	int scales[4];
	int ambient_light;
} gs_lightmap_slot_t;
static gs_lightmap_slot_t lightmap_cache[GS_LIGHTMAP_CACHE_SLOTS];
static uint32 lightmap_use_serial;
static int lightmap_cache_ready;
static int lightmap_cache_slot_count;
static int lightmap_cache_frame_hits;
static int lightmap_cache_frame_uploads;
static int lightmap_cache_last_hits;
static int lightmap_cache_last_uploads;
#endif
#endif

#define GS_TEXTURE_CACHE_SLOTS 24
#define GS_TEXTURE_SLOT_WIDTH 256
#define GS_TEXTURE_SLOT_HEIGHT 256

typedef struct gs_texture_slot_s
{
	const void *key;
	uint32 address;
	uint32 last_used;
	uint16 width;
	uint16 height;
} gs_texture_slot_t;

static gs_texture_slot_t texture_cache[GS_TEXTURE_CACHE_SLOTS];
static ps2_gs_texture_stats_t texture_stats;
static uint32 texture_use_serial;
static int texture_cache_ready;
#ifdef PS2_GS_TEXTURE_PROBE
static int texture_probe_slot;
#endif
#if defined(PS2_GS_WORLD_PROBE) || defined(PS2_GS_WORLD_BATCH)
static uint32 float_bits(float value)
{
	union
	{
		float f;
		uint32 u;
	} converted;
	converted.f = value;
	return converted.u;
}

static uint64 pack_st(float s, float t)
{
	return (uint64)float_bits(s) | ((uint64)float_bits(t) << 32);
}

static uint64 pack_rgbaq(float q)
{
	return GS_RGBAQ(128, 128, 128, 128, float_bits(q));
}
#endif

#ifdef PS2_GS_WORLD_PROBE
typedef struct gs_world_probe_s
{
	int slot;
	const void *key;
	int texture_width;
	int texture_height;
	int vertex_count;
	float screen_area;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
} gs_world_probe_t;

static gs_world_probe_t world_probe;
#endif

#ifdef PS2_GS_WORLD_BATCH
typedef struct gs_world_batch_surface_s
{
	int slot;
	const void *key;
	int texture_width;
	int texture_height;
	const unsigned char *texture_pixels;
	int lightmap_width;
	int lightmap_height;
	const unsigned char *lightmap_samples;
	unsigned char lightmap_styles[4];
	int lightmap_scales[4];
	int ambient_light;
	int lightmap_dynamic;
	msurface_t *lightmap_surface;
	int vertex_count;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
} gs_world_batch_surface_t;

static gs_world_batch_surface_t
	world_batch[PS2_GS_WORLD_BATCH_MAX_SURFACES];
static int world_batch_count;

static uint32 world_depth(float inverse_z)
{
	float scaled = inverse_z * 524280.0f;
	if (scaled < 1.0f)
		return 1;
	if (scaled > 65535.0f)
		return 65535;
	return (uint32)scaled;
}
#endif

static int texture_log2(uint32 value)
{
	int result = 0;
	uint32 size = 1;
	while (size < value)
	{
		size <<= 1;
		result++;
	}
	return result;
}

static void upload_image(uint32 destination, uint32 destination_width,
	uint32 psm, uint16 width, uint16 height, void *data, uint32 bytes)
{
	qword_t *q = texture_upload_packet;
	(void)bytes;

	/*
	 * Let PS2SDK emit the source-chain REF/IMAGE sequence. Besides handling
	 * PSMT8 correctly, this avoids leaving the GIF waiting for image qwords
	 * when a transfer has a different packing ratio from the old RGBA path.
	 */
	q = draw_texture_transfer(q, data, width, height, psm,
		destination, destination_width);
	q = draw_texture_flush(q);
	ps2_flush_cache(0);
	dma_channel_send_chain(DMA_CHANNEL_GIF, texture_upload_packet,
		q - texture_upload_packet, 0, 0);
	dma_channel_wait(DMA_CHANNEL_GIF, 0);
}

static void draw_indexed_sprite(uint16 source_x0, uint16 source_y0,
	uint16 source_x1, uint16 source_y1, uint16 dest_x0, uint16 dest_y0,
	uint16 dest_x1, uint16 dest_y1)
{
	GIF_DATA_AD(gs_dma_buf, uv,
		GS_SET_UV(source_x0 << 4, source_y0 << 4));
	GIF_DATA_AD(gs_dma_buf, xyz2,
		GS_XYZ2(dest_x0 << 4, dest_y0 << 4, 0));
	GIF_DATA_AD(gs_dma_buf, uv,
		GS_SET_UV(source_x1 << 4, source_y1 << 4));
	GIF_DATA_AD(gs_dma_buf, xyz2,
		GS_XYZ2(dest_x1 << 4, dest_y1 << 4, 0));
}

#ifdef PS2_GS_TEXTURE_PROBE
static void draw_texture_probe(void)
{
	gs_texture_slot_t *slot;
	uint16 size = 48;
	uint16 x0;

	if (texture_probe_slot < 0 || texture_probe_slot >= GS_TEXTURE_CACHE_SLOTS)
		return;

	slot = &texture_cache[texture_probe_slot];
	x0 = max_x + 1 - size;
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 11, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex0_1,
		GS_SET_TEX0(slot->address >> 6, GS_TEXTURE_SLOT_WIDTH / 64,
			GS_PSM_8, texture_log2(slot->width),
			texture_log2(slot->height), 1, 1, texture_clut >> 6,
			GS_PSM_32, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0, slot->width - 1, 0, slot->height - 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	draw_indexed_sprite(0, 0, slot->width, slot->height,
		x0, 0, max_x + 1, size);
	SEND_GS_PACKET(gs_dma_buf);
}
#endif

#ifdef PS2_GS_WORLD_BATCH
static void clear_world_depth(void)
{
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 9, 1, 0, 0, 0);
	/* Mask every framebuffer bit: this sprite clears only shared Z memory. */
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0xFFFFFFFF));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_PSMZ_16, 0));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, xyz2,
		GS_XYZ2((max_x + 1) << 4, (max_y + 1) << 4, 0));
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 3));
	SEND_GS_PACKET(gs_dma_buf);
}

static void draw_world_batch_surface(const gs_world_batch_surface_t *surface)
{
	int i;
	int triangle_vertex_count = (surface->vertex_count - 2) * 3;

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, triangle_vertex_count * 3, 1, 0, 0, 0);
	for (i = 1; i < surface->vertex_count - 1; ++i)
	{
		int indices[3] = {0, i, i + 1};
		int corner;
		for (corner = 0; corner < 3; ++corner)
		{
			const ps2_gs_screen_vertex_t *vertex =
				&surface->vertices[indices[corner]];
			GIF_DATA_AD(gs_dma_buf, st, pack_st(vertex->s, vertex->t));
			GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(vertex->q));
			GIF_DATA_AD(gs_dma_buf, xyz2,
				GS_XYZ2(vertex->x, vertex->y,
					world_depth(vertex->q)));
		}
	}
	SEND_GS_PACKET(gs_dma_buf);
	texture_stats.world_drawn++;
	texture_stats.world_triangles += surface->vertex_count - 2;
}

#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH) || \
	defined(PS2_GS_LIGHTMAP_CACHE)
static float world_batch_surface_area(const gs_world_batch_surface_t *surface)
{
	float area = 0.0f;
	int i;
	for (i = 0; i < surface->vertex_count; ++i)
	{
		const ps2_gs_screen_vertex_t *a = &surface->vertices[i];
		const ps2_gs_screen_vertex_t *b =
			&surface->vertices[(i + 1) % surface->vertex_count];
		area += (a->x / 16.0f) * (b->y / 16.0f) -
			(b->x / 16.0f) * (a->y / 16.0f);
	}
	return area < 0.0f ? -area : area;
}

static void build_lightmap_probe(const gs_world_batch_surface_t *surface)
{
	int size = surface->lightmap_width * surface->lightmap_height;
	int i;
	#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
	if (surface->lightmap_dynamic && surface->lightmap_surface)
	{
		memset(dynamic_lightmap, 0, size * sizeof(dynamic_lightmap[0]));
		R_AddDynamicSurfaceLights(surface->lightmap_surface,
			dynamic_lightmap);
	}
	#endif
	for (i = 0; i < size; ++i)
	{
		int brightness = surface->ambient_light;
		int map;
		for (map = 0; map < 4 && surface->lightmap_styles[map] != 255;
			++map)
			brightness += surface->lightmap_samples[map * size + i] *
				surface->lightmap_scales[map] >> 8;
		#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
		if (surface->lightmap_dynamic && surface->lightmap_surface)
			brightness += dynamic_lightmap[i] >> 8;
		#endif
		if (brightness > 255)
			brightness = 255;
		if (brightness < 0)
			brightness = 0;
		lightmap_rgba[i] =
			(uint32)(((255 - brightness) * 128 / 255) << 24);
	}
}

static int lightmap_surface_eligible(
	const gs_world_batch_surface_t *surface)
{
	return surface->lightmap_samples && surface->lightmap_width > 0 &&
		surface->lightmap_height > 0 && surface->lightmap_width <= 32 &&
		surface->lightmap_height <= 32 &&
		(!surface->lightmap_dynamic
		#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
		 || surface->lightmap_surface
		#endif
		);
}

#ifdef PS2_GS_LIGHTMAP_CACHE
static uint32 lightmap_cache_touch(
	const gs_world_batch_surface_t *surface)
{
	int candidate = -1;
	int i;

	if (!lightmap_cache_ready)
		return 0;
	lightmap_use_serial++;
	if (!lightmap_use_serial)
	{
		for (i = 0; i < lightmap_cache_slot_count; ++i)
			lightmap_cache[i].last_used = 0;
		lightmap_use_serial = 1;
	}
	for (i = 0; i < lightmap_cache_slot_count; ++i)
	{
		gs_lightmap_slot_t *slot = &lightmap_cache[i];
		if (slot->key == surface->lightmap_samples)
		{
			if (!surface->lightmap_dynamic &&
				slot->width == surface->lightmap_width &&
				slot->height == surface->lightmap_height &&
				slot->ambient_light == surface->ambient_light &&
				!memcmp(slot->scales, surface->lightmap_scales,
					sizeof(slot->scales)))
			{
				slot->last_used = lightmap_use_serial;
				lightmap_cache_frame_hits++;
				return slot->address;
			}
			/* Rebuild this surface in place when a lightstyle changes. */
			if (candidate < 0)
				candidate = i;
			continue;
		}
		if (!slot->key && candidate < 0)
			candidate = i;
	}
	if (candidate < 0)
	{
		candidate = 0;
		for (i = 1; i < lightmap_cache_slot_count; ++i)
		{
			if (lightmap_cache[i].last_used <
				lightmap_cache[candidate].last_used)
				candidate = i;
		}
	}
	build_lightmap_probe(surface);
	upload_image(lightmap_cache[candidate].address, 64, GS_PSM_32,
		surface->lightmap_width, surface->lightmap_height,
		lightmap_rgba,
		surface->lightmap_width * surface->lightmap_height *
			sizeof(lightmap_rgba[0]));
	lightmap_cache[candidate].key = surface->lightmap_samples;
	lightmap_cache[candidate].last_used = lightmap_use_serial;
	lightmap_cache[candidate].width = surface->lightmap_width;
	lightmap_cache[candidate].height = surface->lightmap_height;
	memcpy(lightmap_cache[candidate].scales, surface->lightmap_scales,
		sizeof(lightmap_cache[candidate].scales));
	lightmap_cache[candidate].ambient_light = surface->ambient_light;
	lightmap_cache_frame_uploads++;
	texture_stats.lightmap_cache_hits = lightmap_cache_frame_hits;
	texture_stats.lightmap_cache_uploads = lightmap_cache_frame_uploads;
	texture_stats.lightmap_cache_slots = lightmap_cache_slot_count;
	return lightmap_cache[candidate].address;
}
#endif

static void draw_lightmap_surface(
	const gs_world_batch_surface_t *surface)
{
	uint32 texture_address;
	int i;
	int triangle_vertex_count;

	#ifdef PS2_GS_LIGHTMAP_CACHE
	texture_address = lightmap_cache_touch(surface);
	if (!texture_address)
		return;
	#else
	build_lightmap_probe(surface);
	upload_image(lightmap_probe_texture, 64, GS_PSM_32,
		surface->lightmap_width, surface->lightmap_height,
		lightmap_rgba,
		surface->lightmap_width * surface->lightmap_height *
			sizeof(lightmap_rgba[0]));
	texture_address = lightmap_probe_texture;
	#endif

	triangle_vertex_count = (surface->vertex_count - 2) * 3;
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 9 + triangle_vertex_count * 3, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_PSMZ_16, 1));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
	GIF_DATA_AD(gs_dma_buf, alpha_1, GS_ALPHA(0, 1, 0, 1, 0));
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex0_1,
		GS_SET_TEX0(texture_address >> 6, 1, GS_PSM_32,
			texture_log2(surface->lightmap_width),
			texture_log2(surface->lightmap_height), 1, 1,
			0, 0, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0, surface->lightmap_width - 1,
			0, surface->lightmap_height - 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_TRI, 0, 1, 0, 1, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	for (i = 1; i < surface->vertex_count - 1; ++i)
	{
		int indices[3] = {0, i, i + 1};
		int corner;
		for (corner = 0; corner < 3; ++corner)
		{
			const ps2_gs_screen_vertex_t *vertex =
				&surface->vertices[indices[corner]];
			GIF_DATA_AD(gs_dma_buf, st,
				pack_st(vertex->lightmap_s, vertex->lightmap_t));
			GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(vertex->q));
			GIF_DATA_AD(gs_dma_buf, xyz2,
				GS_XYZ2(vertex->x, vertex->y,
					world_depth(vertex->q)));
		}
	}
	SEND_GS_PACKET(gs_dma_buf);
}

static void draw_lightmap_probe(void)
{
	#ifndef PS2_GS_LIGHTMAP_CACHE
	if (!lightmap_probe_texture_ready)
		return;
	#endif

	#if defined(PS2_GS_LIGHTMAP_BATCH) || defined(PS2_GS_LIGHTMAP_CACHE)
	{
		int i;
		for (i = 0; i < world_batch_count; ++i)
		{
			if (lightmap_surface_eligible(&world_batch[i]))
				draw_lightmap_surface(&world_batch[i]);
		}
	}
	#else
	{
		const gs_world_batch_surface_t *surface = NULL;
		float largest_area = 0.0f;
		int i;
		for (i = 0; i < world_batch_count; ++i)
		{
			float area;
			if (!lightmap_surface_eligible(&world_batch[i]))
				continue;
			area = world_batch_surface_area(&world_batch[i]);
			if (area > largest_area)
			{
				largest_area = area;
				surface = &world_batch[i];
			}
		}
		if (surface)
			draw_lightmap_surface(surface);
	}
	#endif
	#ifdef PS2_GS_LIGHTMAP_CACHE
	/* Preserve the completed GS lightmap pass until the next software frame
	 * asks for diagnostic statistics.  The metrics overlay is drawn before
	 * put_image8(), so publishing the live counters there is one frame late. */
	lightmap_cache_last_hits = lightmap_cache_frame_hits;
	lightmap_cache_last_uploads = lightmap_cache_frame_uploads;
	#endif
}
#endif

static void draw_world_batch(void)
{
	int group_index;

	if (!depth_buffer_ready || world_batch_count <= 0)
		return;

	clear_world_depth();
	for (group_index = 0; group_index < world_batch_count; ++group_index)
	{
		gs_world_batch_surface_t *group = &world_batch[group_index];
		gs_texture_slot_t *slot;
		int slot_index;
		int previous;
		int surface_index;

		/* Each texture key is one batch, independent of earlier LRU evictions. */
		for (previous = 0; previous < group_index; ++previous)
			if (world_batch[previous].key == group->key)
				break;
		if (previous != group_index)
			continue;

		slot_index = PS2_GS_TextureCacheTouch(group->key,
			group->texture_width, group->texture_height,
			group->texture_pixels);
		if (slot_index < 0)
			continue;
		slot = &texture_cache[slot_index];

		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 6, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1,
			GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(slot->address >> 6,
				GS_TEXTURE_SLOT_WIDTH / 64, GS_PSM_8,
				texture_log2(group->texture_width),
				texture_log2(group->texture_height), 1, 1,
				texture_clut >> 6, GS_PSM_32, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 0, 1, 0, 0, 0, 0, 0, 0));
		SEND_GS_PACKET(gs_dma_buf);

		for (surface_index = group_index; surface_index < world_batch_count;
			++surface_index)
		{
			gs_world_batch_surface_t *surface = &world_batch[surface_index];
			if (surface->key != group->key)
				continue;
			draw_world_batch_surface(surface);
		}
	}
	#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH) || \
		defined(PS2_GS_LIGHTMAP_CACHE)
	draw_lightmap_probe();
	#endif

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 2, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_PSMZ_16, 1));
	SEND_GS_PACKET(gs_dma_buf);
}

void gs_set_viewmodel_overlay(uint16 x, uint16 y, uint16 w, uint16 h,
	uint32 *data)
{
	viewmodel_overlay_active = 0;
	if (!viewmodel_texture_ready || !data || !w || !h ||
		w > viewmodel_texture_stride || h > 128)
		return;
	upload_image(viewmodel_texture, viewmodel_texture_stride, GS_PSM_32,
		w, h, data, w * h * sizeof(*data));
	viewmodel_overlay_x = x;
	viewmodel_overlay_y = y;
	viewmodel_overlay_width = w;
	viewmodel_overlay_height = h;
	viewmodel_overlay_active = 1;
}

static void draw_viewmodel_overlay(void)
{
	if (!viewmodel_overlay_active)
		return;

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 14, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
	/* Discard transparent texels; changed view-model pixels stay opaque. */
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(1, 6, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, tex1_1,
		GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex0_1,
		GS_SET_TEX0(viewmodel_texture >> 6,
			viewmodel_texture_stride / 64, GS_PSM_32,
			texture_log2(viewmodel_overlay_width),
			texture_log2(viewmodel_overlay_height), 1, 1,
			0, 0, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0, viewmodel_overlay_width - 1,
			0, viewmodel_overlay_height - 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	draw_indexed_sprite(0, 0, viewmodel_overlay_width,
		viewmodel_overlay_height, viewmodel_overlay_x, viewmodel_overlay_y,
		viewmodel_overlay_x + viewmodel_overlay_width,
		viewmodel_overlay_y + viewmodel_overlay_height);
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	SEND_GS_PACKET(gs_dma_buf);
}

void PS2_GS_WorldBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count)
{
	gs_world_batch_surface_t *surface;
	if (world_batch_count >= PS2_GS_WORLD_BATCH_MAX_SURFACES ||
		texture_slot < 0 || !texture_key || !texture_pixels || !vertices ||
		vertex_count < 3 ||
		vertex_count > PS2_GS_WORLD_PROBE_MAX_VERTS)
		return;
	surface = &world_batch[world_batch_count++];
	texture_stats.world_queued++;
	surface->slot = texture_slot;
	surface->key = texture_key;
	surface->texture_width = texture_width;
	surface->texture_height = texture_height;
	surface->texture_pixels = texture_pixels;
	surface->lightmap_width = lightmap_width;
	surface->lightmap_height = lightmap_height;
	surface->lightmap_samples = lightmap_samples;
	memcpy(surface->lightmap_styles, lightmap_styles,
		sizeof(surface->lightmap_styles));
	memcpy(surface->lightmap_scales, lightmap_scales,
		sizeof(surface->lightmap_scales));
	surface->ambient_light = ambient_light;
	surface->lightmap_dynamic = lightmap_dynamic;
	surface->lightmap_surface = lightmap_surface;
	if (lightmap_samples && lightmap_width > 0 && lightmap_height > 0)
	{
		texture_stats.lightmap_surfaces++;
		texture_stats.lightmap_texels += lightmap_width * lightmap_height;
		texture_stats.lightmap_dynamic += lightmap_dynamic != 0;
	}
	surface->vertex_count = vertex_count;
	memcpy(surface->vertices, vertices,
		vertex_count * sizeof(surface->vertices[0]));
}
#else
void PS2_GS_WorldBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count)
{
	(void)texture_slot; (void)texture_key; (void)texture_width;
	(void)texture_height; (void)texture_pixels; (void)vertices;
	(void)lightmap_width; (void)lightmap_height; (void)lightmap_samples;
	(void)lightmap_styles; (void)lightmap_scales; (void)ambient_light;
	(void)lightmap_dynamic;
	(void)lightmap_surface;
	(void)vertex_count;
}
#endif

#ifdef PS2_GS_WORLD_PROBE
static void draw_world_probe(void)
{
	gs_texture_slot_t *slot;
	int i;
	int triangle_vertex_count;
	int register_count;

	if (world_probe.slot < 0 ||
		world_probe.slot >= GS_TEXTURE_CACHE_SLOTS ||
		world_probe.vertex_count < 3)
		return;

	slot = &texture_cache[world_probe.slot];
	if (slot->key != world_probe.key)
		return;

	triangle_vertex_count = (world_probe.vertex_count - 2) * 3;
	register_count = 6 + triangle_vertex_count * 3;
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, register_count, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex0_1,
		GS_SET_TEX0(slot->address >> 6, GS_TEXTURE_SLOT_WIDTH / 64,
			GS_PSM_8, texture_log2(world_probe.texture_width),
			texture_log2(world_probe.texture_height), 1, 1,
			texture_clut >> 6, GS_PSM_32, 0, 0, 1));
	/* Repeat both axes: Quake BSP texture coordinates commonly exceed 0..1. */
	GIF_DATA_AD(gs_dma_buf, clamp_1, GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_TRI, 0, 1, 0, 0, 0, 0, 0, 0));
	for (i = 1; i < world_probe.vertex_count - 1; ++i)
	{
		int indices[3];
		int corner;
		indices[0] = 0;
		indices[1] = i;
		indices[2] = i + 1;
		for (corner = 0; corner < 3; ++corner)
		{
			ps2_gs_screen_vertex_t *vertex =
				&world_probe.vertices[indices[corner]];
			/* ST must precede RGBAQ so the matching Q is active at XYZ kick. */
			GIF_DATA_AD(gs_dma_buf, st, pack_st(vertex->s, vertex->t));
			GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(vertex->q));
			GIF_DATA_AD(gs_dma_buf, xyz2,
				GS_XYZ2(vertex->x, vertex->y, 0));
		}
	}
	SEND_GS_PACKET(gs_dma_buf);
}

void PS2_GS_WorldProbeConsider(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count,
	float screen_area)
{
	if (texture_slot < 0 || !texture_key || !vertices || vertex_count < 3 ||
		vertex_count > PS2_GS_WORLD_PROBE_MAX_VERTS ||
		screen_area <= world_probe.screen_area)
		return;

	world_probe.slot = texture_slot;
	world_probe.key = texture_key;
	world_probe.texture_width = texture_width;
	world_probe.texture_height = texture_height;
	world_probe.vertex_count = vertex_count;
	world_probe.screen_area = screen_area;
	memcpy(world_probe.vertices, vertices,
		vertex_count * sizeof(world_probe.vertices[0]));
}
#else
void PS2_GS_WorldProbeConsider(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count,
	float screen_area)
{
	(void)texture_slot;
	(void)texture_key;
	(void)texture_width;
	(void)texture_height;
	(void)vertices;
	(void)vertex_count;
	(void)screen_area;
}
#endif

void PS2_GS_TextureCacheReset(void)
{
	int i;

	for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
	{
		texture_cache[i].key = NULL;
		texture_cache[i].last_used = 0;
	}
	memset(&texture_stats, 0, sizeof(texture_stats));
	texture_use_serial = 0;
	#ifdef PS2_GS_LIGHTMAP_CACHE
	for (i = 0; i < lightmap_cache_slot_count; ++i)
	{
		lightmap_cache[i].key = NULL;
		lightmap_cache[i].last_used = 0;
	}
	lightmap_use_serial = 0;
	lightmap_cache_frame_hits = 0;
	lightmap_cache_frame_uploads = 0;
	lightmap_cache_last_hits = 0;
	lightmap_cache_last_uploads = 0;
	#endif
}

void PS2_GS_TextureCacheBeginFrame(void)
{
	#ifdef PS2_GS_LIGHTMAP_CACHE
	lightmap_cache_frame_hits = 0;
	lightmap_cache_frame_uploads = 0;
	#endif
	memset(&texture_stats, 0, sizeof(texture_stats));
#ifdef PS2_GS_LIGHTMAP_CACHE
	/* The GS lightmap pass runs later in VID_Update, after metrics are drawn.
	 * Publish the counters from the last completed pass here so they survive
	 * the per-frame statistics reset and describe one coherent frame. */
	texture_stats.lightmap_cache_hits = lightmap_cache_last_hits;
	texture_stats.lightmap_cache_uploads = lightmap_cache_last_uploads;
	texture_stats.lightmap_cache_slots = lightmap_cache_slot_count;
#endif
#ifdef PS2_GS_TEXTURE_PROBE
	texture_probe_slot = -1;
#endif
#ifdef PS2_GS_WORLD_BATCH
	world_batch_count = 0;
#endif
#ifdef PS2_GS_WORLD_PROBE
	memset(&world_probe, 0, sizeof(world_probe));
	world_probe.slot = -1;
#endif
}

const ps2_gs_texture_stats_t *PS2_GS_GetTextureStats(void)
{
	return &texture_stats;
}

int PS2_GS_TextureCacheTouch(const void *key, int width, int height,
	const unsigned char *pixels)
{
	int candidate = -1;
	int i;

	texture_stats.touches++;
	if (!texture_cache_ready || !key || !pixels || width <= 0 || height <= 0 ||
		width > GS_TEXTURE_SLOT_WIDTH || height > GS_TEXTURE_SLOT_HEIGHT)
	{
		texture_stats.rejected++;
		return -1;
	}

	texture_use_serial++;
	if (!texture_use_serial)
	{
		/* Preserve LRU ordering across the practically unreachable wrap. */
		for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
			texture_cache[i].last_used = 0;
		texture_use_serial = 1;
	}

	for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
	{
		if (texture_cache[i].key == key)
		{
			texture_cache[i].last_used = texture_use_serial;
			texture_stats.hits++;
#ifdef PS2_GS_TEXTURE_PROBE
			if (texture_probe_slot < 0)
				texture_probe_slot = i;
#endif
			return i;
		}
		if (!texture_cache[i].key && candidate < 0)
			candidate = i;
	}

	if (candidate < 0)
	{
		candidate = 0;
		for (i = 1; i < GS_TEXTURE_CACHE_SLOTS; ++i)
		{
			if (texture_cache[i].last_used <
				texture_cache[candidate].last_used)
				candidate = i;
		}
	}
	if (texture_cache[candidate].key)
		texture_stats.evictions++;

	upload_image(texture_cache[candidate].address, GS_TEXTURE_SLOT_WIDTH,
		GS_PSM_8, width, height, (void *)pixels, width * height);
	texture_cache[candidate].key = key;
	texture_cache[candidate].last_used = texture_use_serial;
	texture_cache[candidate].width = width;
	texture_cache[candidate].height = height;
	texture_stats.uploads++;

#ifdef PS2_GS_TEXTURE_PROBE
	if (texture_probe_slot < 0)
		texture_probe_slot = candidate;
#endif
	return candidate;
}

#endif

void gs_init(GS_MODE mode)
{
	#ifdef PS2_EXPERIMENTAL_GS
	int i;
	#endif
	max_x=mode.width-1;		// current resolution max coordinates
	max_y=mode.height-1;
	frame_width=mode.width;
	frame_psm=mode.psm;

#ifdef PS2_EXPERIMENTAL_GS
	/*
	 * Use PS2SDK's format-aware allocator for every experimental surface. In
	 * particular, PSMT8 uses a different page geometry from PSMCT32; deriving
	 * its footprint as a linear byte range risks placing the CLUT in a page the
	 * texture swizzle still addresses.
	 */
	graph_vram_clear();
	frame_buffer[0] = graph_vram_allocate(mode.width, mode.height,
		GS_PSM_32, GRAPH_ALIGN_PAGE);
	frame_buffer[1] = graph_vram_allocate(mode.width, mode.height,
		GS_PSM_32, GRAPH_ALIGN_PAGE);
	#ifdef PS2_GS_WORLD_BATCH
	{
		int address = graph_vram_allocate(mode.width, mode.height,
			GS_PSMZ_16, GRAPH_ALIGN_PAGE);
		depth_buffer_ready = address >= 0;
		depth_buffer = depth_buffer_ready ? (uint32)address : 0;
	}
	viewmodel_texture_stride = mode.width >= 640 ? 256 : 128;
	{
		int address = graph_vram_allocate(viewmodel_texture_stride, 128,
			GS_PSM_32, GRAPH_ALIGN_PAGE);
		viewmodel_texture_ready = address >= 0;
		viewmodel_texture = viewmodel_texture_ready ? (uint32)address : 0;
		viewmodel_overlay_active = 0;
	}
	#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH)
	{
		int address = graph_vram_allocate(64, 32, GS_PSM_32,
			GRAPH_ALIGN_PAGE);
		lightmap_probe_texture_ready = address >= 0;
		lightmap_probe_texture = lightmap_probe_texture_ready
			? (uint32)address : 0;
	}
	#endif
	#endif
	/*
	 * PSMT8 pages are 128x64 pixels. graph_vram_allocate() rounds the final
	 * word count but does not round each texture dimension to the GS page
	 * geometry. With a 224-line texture that under-allocates the surface and
	 * lets the second upload overwrite the following CLUT allocation.
	 */
	indexed_texture_stride = (mode.width + 127) & ~127;
	indexed_texture_height = (mode.height + 63) & ~63;
	indexed_texture[0] = graph_vram_allocate(indexed_texture_stride,
		indexed_texture_height,
		GS_PSM_8, GRAPH_ALIGN_PAGE);
	indexed_texture[1] = graph_vram_allocate(indexed_texture_stride,
		indexed_texture_height,
		GS_PSM_8, GRAPH_ALIGN_PAGE);
	texture_clut = graph_vram_allocate(16, 16,
		GS_PSM_32, GRAPH_ALIGN_BLOCK);
	texture_cache_ready = 1;
	for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
	{
		int address = graph_vram_allocate(GS_TEXTURE_SLOT_WIDTH,
			GS_TEXTURE_SLOT_HEIGHT, GS_PSM_8, GRAPH_ALIGN_PAGE);
		if (address < 0)
		{
			texture_cache_ready = 0;
			break;
		}
		texture_cache[i].address = address;
	}
	#ifdef PS2_GS_LIGHTMAP_CACHE
	/* The indexed presenter and base-texture cache have priority.  Populate
	 * the lightmap cache from the VRAM that remains, retaining every slot
	 * that fits instead of disabling the entire cache on the first failure. */
	lightmap_cache_slot_count = 0;
	for (i = 0; i < GS_LIGHTMAP_CACHE_SLOTS; ++i)
	{
		int address = graph_vram_allocate(64, 32, GS_PSM_32,
			GRAPH_ALIGN_PAGE);
		if (address < 0)
			break;
		lightmap_cache[i].address = address;
		lightmap_cache_slot_count++;
	}
	lightmap_cache_ready = lightmap_cache_slot_count > 0;
	#endif
	PS2_GS_TextureCacheReset();
	indexed_presenter_ready = 0;
#else
	/* Frame buffers must begin on a 2048-word GS page. */
	frame_buffer[0] = 0;
	frame_buffer[1] = (mode.width * mode.height + 2047) & ~2047;
#endif
	draw_buffer = 1;

	dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0);

	GS_RESET();

	// - Can someone please tell me what the sync.p 
	// instruction does. Synchronizes something :-)
	__asm__(
				"sync.p" "\n\t"
				"nop"    "\n\t"
				:
				:
			);

	gs_set_imr();
	gs_set_crtc(NON_INTERLACED, mode.ntsc_pal, FRAME);

	GS_SET_PMODE(
		0,		// ReadCircuit1 OFF 
		1,		// ReadCircuit2 ON
		1,		// Use ALP register for Alpha Blending
		1,		// Alpha Value of ReadCircuit2 for output selection
		0,		// Blend Alpha with the output of ReadCircuit2
		0xFF	// Alpha Value = 1.0
	);

	GS_SET_DISPFB2(
		frame_buffer[0] >> 11,
		mode.width/64,	// Buffer Width (Address/64)
		mode.psm,			// Pixel Storage Format
		0,				// Upper Left X in Buffer = 0
		0				// Upper Left Y in Buffer = 0
	);

	//vDISPLAY(479,1279,0,1,18,356) 75 hertz
	GS_SET_DISPLAY2(
		mode.startx,		// X position in the display area (in VCK units)
		mode.starty,			// Y position in the display area (in Raster units)
		mode.magh-1,	// Horizontal Magnification - 1
		0,			// Vertical Magnification = 1x
		mode.width*mode.magh-1, // Display area width  - 1 (in VCK units) (Width*HMag-1)
		mode.height-1 // Display area height - 1 (in pixels)	  (Height-1)
	);

	GS_SET_BGCOLOR(
		0,	// RED
		0,	// GREEN
		0	// BLUE
	);


	BEGIN_GS_PACKET(gs_dma_buf);

	GIF_TAG_AD(gs_dma_buf, 5, 1, 0, 0, 0);

	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(
			frame_buffer[0] >> 11,
			mode.width/64,		// Frame buffer width (Pixels/64)
			mode.psm,				// Pixel Storage Format
			0));

	// No displacement between Primitive and Window coordinate systems.
	GIF_DATA_AD(gs_dma_buf, xyoffset_1,
		GS_XYOFFSET(
			0x0,
			0x0));

	// Clip to frame buffer.
	GIF_DATA_AD(gs_dma_buf, scissor_1,
		GS_SCISSOR(
			0,
			max_x,
			0,
			max_y));

	/* PRIM owns TME/FST and the remaining primitive attributes. Without this
	 * textured sprites can silently degrade to flat-colour sprites. */
	GIF_DATA_AD(gs_dma_buf, prmodecont, GS_SET_PRMODECONT(1));

	/* The presenter does not use alpha, destination-alpha or depth tests. */
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));

	SEND_GS_PACKET(gs_dma_buf);

#ifdef PS2_EXPERIMENTAL_GS
	indexed_presenter_ready = 1;
#endif
}

/*
	int gs_detect_mode(GS_MODE mode) -
*/
int gs_detect_mode()
{
	asm (
			"lui	$8,0x1fc8"		"\n\t"
			"lb		$8,-0xae($8)"   "\n\t"
			"li		$9,'E'"			"\n\t"
			"beql   $8,$9,pal_mode" "\n\t"

			"li		$2,2"			"\n\t"
			"jr		$31"			"\n\t"
			"pal_mode:"				"\n\t"
			"li		$2,3"			"\n\t"
			"jr		$31"			"\n\t"
		);

	return 0;
}

void put_image(uint16 x, uint16 y, uint16 w, uint16 h, uint32 *data)
{
	uint32 i;
	uint32 frac;
	uint32 current;
	uint32 qtotal;

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 4, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, bitbltbuf,
		GS_BITBLTBUF(0, 0, 0,
			frame_buffer[draw_buffer] >> 6,
			(max_x+1)/64,
			frame_psm));
	GIF_DATA_AD(gs_dma_buf, trxpos,
		GS_TRXPOS(
			0,
			0,
			x,
			y,
			0));
	GIF_DATA_AD(gs_dma_buf, trxreg, GS_TRXREG(w, h));
	GIF_DATA_AD(gs_dma_buf, trxdir, GS_TRXDIR(XDIR_EE_GS));
	SEND_GS_PACKET(gs_dma_buf);

	/* Four 32-bit pixels fit in one 128-bit GIF qword. */
	qtotal = (w*h+3)/4;
	current = qtotal % MAX_TRANSFER;
	frac=1;
	if(!current)
	{
		current = MAX_TRANSFER;
		frac=0;
	}
	for(i=0; i<(qtotal/MAX_TRANSFER)+frac; i++)
	{
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_IMG(gs_dma_buf, current);
		SEND_GS_PACKET(gs_dma_buf);

		ps2_flush_cache(0);
		dma_channel_send_normal(DMA_CHANNEL_GIF, data, current, 0, 0);
		dma_channel_wait(DMA_CHANNEL_GIF, 0);

		data += current*4;
		current = MAX_TRANSFER;
	}

	/* Present only complete frames, then upload the next frame off-screen. */
	graph_wait_vsync();
	GS_SET_DISPFB2(
		frame_buffer[draw_buffer] >> 11,
		frame_width / 64,
		frame_psm,
		0,
		0);
	draw_buffer ^= 1;
}

#ifdef PS2_EXPERIMENTAL_GS
void gs_set_texture_palette(const unsigned char *palette)
{
	int csm1;
	int i;

	if (!indexed_presenter_ready)
		return;

	/* CSM1 swaps index bits 3 and 4 within every 32-entry group. */
	for (i = 0; i < 256; ++i)
	{
		csm1 = (i & ~0x18) | ((i & 0x08) << 1) | ((i & 0x10) >> 1);
		texture_clut_data[csm1] =
			((uint32)palette[i * 3] << 0) |
			((uint32)palette[i * 3 + 1] << 8) |
			((uint32)palette[i * 3 + 2] << 16) |
			((uint32)0x80 << 24);
	}

	upload_image(texture_clut, 64, GS_PSM_32, 16, 16,
		texture_clut_data, sizeof(texture_clut_data));
}

void put_image8(uint16 w, uint16 h, unsigned char *data,
	int hud_top, int hud_source_x)
{
	int sprite_count = (w == 640 && hud_top < h) ? 2 : 1;
	int register_count = 9 + sprite_count * 4;

	upload_image(indexed_texture[draw_buffer], indexed_texture_stride,
		GS_PSM_8, w, h, data, w * h);
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, register_count, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, scissor_1,
		GS_SCISSOR(0, max_x, 0, max_y));
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex0_1,
		GS_SET_TEX0(indexed_texture[draw_buffer] >> 6,
			indexed_texture_stride / 64, GS_PSM_8,
			texture_log2(w), texture_log2(h), 1, 1,
			texture_clut >> 6, GS_PSM_32, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0, w - 1, 0, h - 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));

	if (sprite_count == 2)
	{
		draw_indexed_sprite(0, 0, w, hud_top, 0, 0, w, hud_top);
		draw_indexed_sprite(hud_source_x, hud_top,
			hud_source_x + 320, h, 0, hud_top, w, h);
	}
	else
	{
		draw_indexed_sprite(0, 0, w, h, 0, 0, w, h);
	}
	SEND_GS_PACKET(gs_dma_buf);

#ifdef PS2_GS_TEXTURE_PROBE
	draw_texture_probe();
#endif
#ifdef PS2_GS_WORLD_PROBE
	draw_world_probe();
#endif
#ifdef PS2_GS_WORLD_BATCH
	draw_world_batch();
	draw_viewmodel_overlay();
#endif

	graph_wait_vsync();
	GS_SET_DISPFB2(frame_buffer[draw_buffer] >> 11,
		frame_width / 64, frame_psm, 0, 0);
	draw_buffer ^= 1;
}
#endif

void fill_rect(uint16 x0, uint16 y0, uint16 x1, uint16 y1)
{
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 4, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, prim, GS_PRIM(PRIM_SPRITE, 0, 0, 0, 0, 1, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq,	GS_RGBAQ(100, 100, 100, 100, 0));
	GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(x0<<4, y0<<4, 0));
	GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2((x1+1)<<4, (y1+1)<<4, 0));
	SEND_GS_PACKET(gs_dma_buf);
}
