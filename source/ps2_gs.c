/*
	vid_ps2_lib.c

	by Nicolas Plourde <nicolasplourde@hotmail.com>

	Copyright (c) Nicolas Plourde - july 2004
*/

#include <string.h>
#include <math.h>
#include <kernel.h>
#include <dma.h>
#include <graph.h>
#include <gs_gp.h>
#ifdef PS2_EXPERIMENTAL_GS
#include <graph_vram.h>
#include <gs_psm.h>
#ifdef PS2_GS_TEXTURE_TRANSFER_TAIL
#include <dma_tags.h>
#include <gif_tags.h>
#endif

/* The project has its own draw.h, so declare these PS2SDK libdraw entry
 * points explicitly instead of relying on an ambiguous include name. */
extern qword_t *draw_texture_transfer(qword_t *q, void *src, int width,
	int height, int psm, int dest, int dest_width);
extern qword_t *draw_texture_flush(qword_t *q);
#endif
#include "ps2_gs.h"
#include "ps2_visual_test.h"
#include "ps2_a305p.h"
#ifdef PS2_GS_WARP
#include "ps2_warp.h"
#endif
#ifdef PS2_SCENE_BENCH
#include "ps2_scene_bench.h"
#endif
#include "ps2_hall_audit.h"
#include "ps2_gs_profile.h"
#ifdef PS2_BENCHMARK_NO_VSYNC
extern int CL_PS2_TimedemoUncapped(void);
#endif
#if defined(PS2_BENCHMARK_NO_VSYNC) || defined(PS2_SCENE_BENCH)
extern void draw_wait_finish(void);
#endif
#ifdef PS2_GS_PROFILE
double ps2_gp_current[GP_BUCKETS], ps2_gp_seconds[GP_BUCKETS];
unsigned ps2_gp_flags[GP_COUNTS], ps2_gp_counts[GP_COUNTS];
static double gp_start, gp_mark;
static int gp_bucket, gp_active;
#ifdef PS2_GS_SYNC_PROFILE
static int gp_in_transfer;
#define GS_SYNC_TIME(bucket, call) do { \
 double sync_started = gp_active ? Sys_FloatTime() : -1.0; \
 call; \
 if (sync_started >= 0.0 && gp_active) \
  ps2_gp_current[bucket] += Sys_FloatTime() - sync_started; \
} while (0)
#endif
void PS2_GPBegin(void)
{
	memset(ps2_gp_current, 0, sizeof(ps2_gp_current));
	memset(ps2_gp_flags, 0, sizeof(ps2_gp_flags));
	gp_start = gp_mark = Sys_FloatTime();
	gp_bucket = GP_BASE;
	gp_active = 1;
#ifdef PS2_GS_SYNC_PROFILE
	gp_in_transfer = 0;
#endif
}
void PS2_GPStage(int bucket)
{
	double now = Sys_FloatTime();
	ps2_gp_current[gp_bucket] += now - gp_mark;
	gp_mark = now; gp_bucket = bucket;
}
void PS2_GPEnd(void)
{
	PS2_GPStage(GP_REST);
	ps2_gp_current[GP_TOTAL] = gp_mark - gp_start;
	gp_active = 0;
}
static double PS2_GPTransferBegin(void)
{
#ifdef PS2_GS_SYNC_PROFILE
	gp_in_transfer = gp_active;
#endif
	return gp_active ? Sys_FloatTime() : -1.0;
}
static void PS2_GPTransferEnd(double started)
{
	if (started >= 0.0 && gp_active)
	{
		double elapsed = Sys_FloatTime() - started;
		/* Remove this interval from the enclosing stage: upload is exclusive. */
		ps2_gp_current[gp_bucket] -= elapsed;
		ps2_gp_current[GP_UPLOAD] += elapsed;
	}
#ifdef PS2_GS_SYNC_PROFILE
	gp_in_transfer = 0;
#endif
}
#endif
#ifdef PS2_EXPERIMENTAL_GS
#ifdef PS2_GS_NATIVE_SKY
#define PS2_SKY_IMPLEMENTATION
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_WORLD_AUDIT_IMPLEMENTATION
#endif
#include "ps2_gs_texture.h"
#ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
#define PS2_LIGHTMAP_AUDIT_IMPLEMENTATION
#endif
#include "ps2_lightmap_audit.h"
#ifdef PS2_GS_PAGE_AUDIT
#define PS2_PAGE_AUDIT_IMPLEMENTATION
#endif
#include "ps2_page_audit.h"
#include "ps2_pacing_audit.h"
#ifdef PS2_GS_UPLOAD_AUDIT
extern float Sys_FloatTime(void);
static ps2_upload_audit_t upload_audit, upload_audit_last;
const ps2_upload_audit_t *PS2_GS_GetUploadAudit(void) { return &upload_audit_last; }
static void PS2_GS_UploadAuditBeginSegment(void) { memset(&upload_audit,0,sizeof(upload_audit)); }
#endif

#ifdef PS2_GS_BRUSH_SPAN_CLIP
/* ps2_gs.c deliberately avoids the software renderer's broad header graph.
 * Mirror the stable espan ABI used by r_shared.h for the read-only capture
 * interface. */
struct espan_s
{
	int u, v, count;
	struct espan_s *pnext;
};
#endif
#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
extern void R_AddDynamicSurfaceLights(msurface_t *surf,
	unsigned *light_values);
#endif
#ifdef PS2_GS_TURBULENT_DIRECT
extern void R_GenTurbTile(unsigned char *base_pixels, void *destination);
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

#ifdef PS2_GS_SYNC_PROFILE
/* These statement-only wrappers retain synchronous ordering and buffer
 * lifetime. Record leaves independently of the existing parent-stage totals. */
#define ps2_flush_cache(command) \
 GS_SYNC_TIME(gp_in_transfer ? GP_TEXTURE_CACHE : GP_PACKET_CACHE, ps2_flush_cache(command))
#define dma_channel_send_normal(...) \
 GS_SYNC_TIME(GP_PACKET_SEND, dma_channel_send_normal(__VA_ARGS__))
#define dma_channel_send_chain(...) \
 GS_SYNC_TIME(GP_TEXTURE_SEND, dma_channel_send_chain(__VA_ARGS__))
#define dma_channel_wait(...) \
 GS_SYNC_TIME(gp_in_transfer ? GP_TEXTURE_WAIT : GP_PACKET_WAIT, dma_channel_wait(__VA_ARGS__))
#define draw_wait_finish() GS_SYNC_TIME(GP_FINISH, draw_wait_finish())
#undef SEND_GS_PACKET
#define SEND_GS_PACKET(NAME) do { \
 if (gp_active) ps2_gp_flags[GP_PACKETS]++; \
 ps2_flush_cache(0); \
 dma_channel_send_normal(DMA_CHANNEL_GIF, NAME, NAME##_dma_size, 0, 0); \
 dma_channel_wait(DMA_CHANNEL_GIF, 0); \
} while (0)
#endif

#ifdef PS2_A305P
#define ps2_flush_cache(cmd) AP_TIME(AP_CACHE, ps2_flush_cache(cmd))
#define dma_channel_wait(...) AP_TIME(AP_DMA, dma_channel_wait(__VA_ARGS__))
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#define dma_channel_send_normal(...) do { PS2_WABegin(WA_SEND); dma_channel_send_normal(__VA_ARGS__); PS2_WAEnd(); } while(0)
#define dma_channel_send_chain(...) do { PS2_WABegin(WA_SEND); dma_channel_send_chain(__VA_ARGS__); PS2_WAEnd(); } while(0)
#define dma_channel_wait(...) do { PS2_WABegin(WA_WAIT); dma_channel_wait(__VA_ARGS__); PS2_WAEnd(); } while(0)
#undef SEND_GS_PACKET
#define SEND_GS_PACKET(NAME) do { PS2_WABegin(WA_PACKET); ps2_flush_cache(0); dma_channel_send_normal(DMA_CHANNEL_GIF,NAME,NAME##_dma_size,0,0); dma_channel_wait(DMA_CHANNEL_GIF,0); PS2_WAEnd(); } while(0)
#endif

#ifdef PS2_GS_WORLD_REST_AUDIT
/* Same synchronous packet body; only native world batches contribute clocks. */
static void send_world_state_packet(void *packet, int qwords)
{
    double mark = ps2_pa_world_active ? PS2_PANow() : -1.0;
    ps2_flush_cache(0);
    if (mark >= 0.0) mark = PS2_PAMark(PA_STATE_CACHE, mark);
    dma_channel_send_normal(DMA_CHANNEL_GIF, packet, qwords, 0, 0);
    if (mark >= 0.0) mark = PS2_PAMark(PA_STATE_SEND, mark);
    dma_channel_wait(DMA_CHANNEL_GIF, 0);
    if (mark >= 0.0) PS2_PAMark(PA_STATE_WAIT, mark);
}
#undef SEND_GS_PACKET
#define SEND_GS_PACKET(NAME) send_world_state_packet(NAME, NAME##_dma_size)
#endif

#ifdef PS2_SCENE_BENCH
static int scene_tex_active, scene_tex_refresh, scene_tex_brush;
static int scene_tex_cache_enabled;
static unsigned scene_tex_revision;

static void scene_tex_lookup(unsigned start, int event)
{
    ps2_scene_tex_ticks[SCENE_TEX_LOOKUP] += PS2_SceneBenchReadCount() - start;
    ++ps2_scene_tex_events[event];
}

/* Time synchronous SDK calls only while draw_world_batch owns the GIF path. */
#define SCENE_SUBMIT_IO(bucket, statement) do { \
    if (ps2_scene_submit_active) { \
        unsigned start = PS2_SceneBenchReadCount(); \
        statement; \
        ps2_scene_submit_ticks[bucket] += PS2_SceneBenchReadCount() - start; \
    } else { statement; } \
} while (0)
static inline void scene_submit_cache(int command)
{
    SCENE_SUBMIT_IO(SCENE_SUBMIT_CACHE, ps2_flush_cache(command));
}
static inline void scene_submit_send(void *data, int qwc, int chain)
{
    if (ps2_scene_submit_active) ++ps2_scene_submit_packets[chain];
    if (chain)
        SCENE_SUBMIT_IO(SCENE_SUBMIT_SEND, dma_channel_send_chain(DMA_CHANNEL_GIF, data, qwc, 0, 0));
    else
        SCENE_SUBMIT_IO(SCENE_SUBMIT_SEND, dma_channel_send_normal(DMA_CHANNEL_GIF, data, qwc, 0, 0));
}
static inline void scene_submit_wait(void)
{
    SCENE_SUBMIT_IO(SCENE_SUBMIT_WAIT, dma_channel_wait(DMA_CHANNEL_GIF, 0));
}
#if !defined(PS2_GS_SYNC_PROFILE) && !defined(PS2_WORLD_STAGE_AUDIT) && !defined(PS2_GS_WORLD_REST_AUDIT)
#undef SEND_GS_PACKET
#define SEND_GS_PACKET(NAME) do { \
    scene_submit_cache(0); \
    scene_submit_send(NAME, NAME##_dma_size, 0); \
    scene_submit_wait(); \
} while (0)
#endif
#endif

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

#ifdef PS2_GS_WORLD_PACKET_EXPANDED
/* A clipped 24-vertex convex face expands to 22 triangles.  The largest
 * world/lightmap A+D packet is 9 state writes plus 22 * 3 vertices * 3
 * attributes = 207 writes.  The historical 160-entry scratch packet
 * overflowed before DMA submission and corrupted adjacent renderer state. */
#define GS_DMA_PACKET_ITEMS 256
_Static_assert(GS_DMA_PACKET_ITEMS >=
	9 + PS2_GS_WORLD_PROBE_MAX_VERTS * 9,
	"GS world packet cannot hold the largest clipped BSP face");
#else
#define GS_DMA_PACKET_ITEMS 160
#endif
DECLARE_GS_PACKET(gs_dma_buf,GS_DMA_PACKET_ITEMS);
#ifdef PS2_GS_WORLD_PACKET_BATCH
#ifdef PS2_GS_WORLD_BATCH_PACKETS
#define GS_WORLD_PAIR_ITEMS 512
#ifdef PS2_GS_LIGHTMAP_PAGES
#include "ps2_lightmap_pages.h"
#include <stdint.h>
static ps2_lm_page_plan_t world_lm_page_plan;
static unsigned int world_lm_page_pixels[128 * 128] __attribute__((aligned(64)));
static int world_lm_pages_ready, world_lm_page_resident = -1;
static unsigned world_lm_page_uploads, world_lm_page_draws, world_lm_page_fallbacks;
static unsigned world_lm_page_last_uploads, world_lm_page_last_draws, world_lm_page_last_fallbacks;
#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
static unsigned world_lm_page_keeps, world_lm_page_drops;
static unsigned world_lm_page_last_keeps, world_lm_page_last_drops;
#endif
void PS2_GS_LightmapPageStats(unsigned *uploads, unsigned *draws, unsigned *fallbacks)
{
    *uploads = world_lm_page_last_uploads; *draws = world_lm_page_last_draws;
    *fallbacks = world_lm_page_last_fallbacks;
}
#endif
static int world_batch_packet_active;
#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
/* Staged pixels remain immutable throughout one synchronous world batch. */
static const uint32 *lightmap_stream_pixels;
static uint32 lightmap_stream_address;
static int lightmap_stream_width, lightmap_stream_height;
static unsigned lightmap_stream_attempts, lightmap_stream_reuses;
static unsigned lightmap_stream_last_attempts, lightmap_stream_last_reuses;
void PS2_GS_LightmapStreamStats(unsigned *reuses, unsigned *attempts)
{
    *reuses = lightmap_stream_last_reuses;
    *attempts = lightmap_stream_last_attempts;
}
#endif
static void begin_world_batch_packets(void);
static void end_world_batch_packets(void);
#else
#define GS_WORLD_PAIR_ITEMS GS_DMA_PACKET_ITEMS
#endif
DECLARE_GS_PACKET(world_pair_dma,GS_WORLD_PAIR_ITEMS);
static int world_pair_active, world_pair_writes;
static void flush_world_pair_packet(void)
{
    if (!world_pair_writes) return;
    world_pair_dma[0] = (uint64)world_pair_writes | ((uint64)1 << 15) |
        ((uint64)1 << 60);
    world_pair_dma[1] = GIF_AD;
    world_pair_dma_dma_size = world_pair_writes + 1;
    #ifdef PS2_GS_PAGE_AUDIT
    if (ps2_pa_world_active) {
        double mark = PS2_PANow();
        ps2_flush_cache(0);
        mark = PS2_PAMark(PA_PACKET_CACHE, mark);
        dma_channel_send_normal(DMA_CHANNEL_GIF, world_pair_dma, world_pair_dma_dma_size, 0, 0);
        dma_channel_wait(DMA_CHANNEL_GIF, 0);
        PS2_PAMark(PA_PACKET_DMA, mark);
    } else
    #endif
    { SEND_GS_PACKET(world_pair_dma); }
    world_pair_writes = 0;
}
#ifdef PS2_GS_WORLD_BATCH_PACKETS
static void begin_world_batch_packets(void)
{
    flush_world_pair_packet();
    world_batch_packet_active = 1;
#ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
    PS2_LMAuditBeginBatch();
#endif
#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
    lightmap_stream_pixels = NULL;
#endif
}
static void end_world_batch_packets(void)
{
    flush_world_pair_packet();
    world_batch_packet_active = 0;
#ifdef PS2_GS_LIGHTMAP_PAGES
    world_lm_pages_ready = 0;
    world_lm_page_resident = -1;
#endif
#ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
    PS2_LMAuditEndBatch();
#endif
#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
    lightmap_stream_pixels = NULL;
#endif
    world_pair_active = 0;
}
#endif
static void send_world_pair_packet(void)
{
    int writes = gs_dma_buf_dma_size - 1;
    if (!world_pair_active)
    {
        SEND_GS_PACKET(gs_dma_buf);
        return;
    }
    if (world_pair_writes + writes > GS_WORLD_PAIR_ITEMS)
        flush_world_pair_packet();
    memcpy(world_pair_dma + 2 + world_pair_writes * 2,
        gs_dma_buf + 2, writes * 2 * sizeof(uint64));
    world_pair_writes += writes;
}
#define WORLD_SEND_GS_PACKET() send_world_pair_packet()
#else
#define WORLD_SEND_GS_PACKET() SEND_GS_PACKET(gs_dma_buf)
#endif

/* World A+D builders use one body cursor. Legacy builds still construct in
 * scratch; A246P reserves space in the final pair before emitting any writes. */
#ifdef PS2_GS_WORLD_PACKET_DIRECT
static uint64 *world_packet_body;
static int world_packet_cur, world_packet_requested;
static void begin_world_packet(int writes)
{
    world_packet_requested = writes;
    world_packet_cur = 0;
    if (world_pair_active)
    {
        if (world_pair_writes + writes > GS_WORLD_PAIR_ITEMS)
            flush_world_pair_packet();
        world_packet_body = world_pair_dma + 2 + world_pair_writes * 2;
    }
    else
        world_packet_body = gs_dma_buf + 2;
}
static void commit_world_packet(void)
{
    if (world_pair_active)
        world_pair_writes += world_packet_requested;
    else
    {
        gs_dma_buf[0] = (uint64)world_packet_requested | ((uint64)1 << 15) |
            ((uint64)1 << 60);
        gs_dma_buf[1] = GIF_AD;
        gs_dma_buf_dma_size = world_packet_requested + 1;
        SEND_GS_PACKET(gs_dma_buf);
    }
}
#define WORLD_BEGIN_PACKET(writes) begin_world_packet(writes)
#define WORLD_DATA_AD(reg, value) do { \
    world_packet_body[world_packet_cur++] = (uint64)(value); \
    world_packet_body[world_packet_cur++] = (uint64)(reg); \
} while (0)
#define WORLD_COMMIT_PACKET() commit_world_packet()
#define WORLD_PACKET_BODY world_packet_body
#define WORLD_PACKET_CUR world_packet_cur
#define WORLD_PACKET_ADVANCE(words) (world_packet_cur += (words))
#else
#define WORLD_BEGIN_PACKET(writes) do { \
    BEGIN_GS_PACKET(gs_dma_buf); \
    GIF_TAG_AD(gs_dma_buf, writes, 1, 0, 0, 0); \
} while (0)
#define WORLD_DATA_AD(reg, value) do { \
    GIF_DATA_AD(gs_dma_buf, reg, value); \
} while (0)
#define WORLD_COMMIT_PACKET() WORLD_SEND_GS_PACKET()
#define WORLD_PACKET_BODY (gs_dma_buf + 2)
#define WORLD_PACKET_CUR (gs_dma_buf_cur - 2)
#define WORLD_PACKET_ADVANCE(words) (gs_dma_buf_cur += (words))
#endif

#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
#define GS_VIEWMODEL_PACKET_TRIANGLES (GS_DMA_PACKET_ITEMS / 9)
_Static_assert(GS_VIEWMODEL_PACKET_TRIANGLES > 0 &&
	GS_VIEWMODEL_PACKET_TRIANGLES * 9 <= 32767,
	"Viewmodel packet must fit the scratch buffer and GIF NLOOP");
static int viewmodel_geometry_packets;
#ifdef PS2_GS_ALIAS_PACKET_BATCH
static int alias_geometry_packets;
int PS2_GS_AliasPacketCount(void)
{
	return alias_geometry_packets;
}
#endif

int PS2_GS_ViewModelPacketCount(void)
{
	return viewmodel_geometry_packets;
}

static void flush_alias_triangle_packet(int triangles, int viewmodel_pass)
{
	/* Preserve EOP/PRE/PRIM/FLG/NREG; finalize just the AD loop count.
	 * Each triangle contains 3 vertices * (UV, RGBAQ, XYZ2). */
	int writes = triangles * 9;
	gs_dma_buf[0] = (gs_dma_buf[0] & ~(uint64)0x7fff) | (uint64)writes;
	gs_dma_buf_dma_size = writes + 1;
	SEND_GS_PACKET(gs_dma_buf);
	if (viewmodel_pass)
		viewmodel_geometry_packets++;
	#ifdef PS2_GS_ALIAS_PACKET_BATCH
	else
		alias_geometry_packets++;
	#endif
}
#endif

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
#ifdef PS2_GS_WARP
static int warp_clut = -1;
#endif
#ifdef PS2_GS_NATIVE_SKY
static ps2_sky_vertex_t sky_triangles[PS2_SKY_MAX_TRIANGLES][3];
static unsigned char sky_tile[128*128] __attribute__((aligned(64)));
static int sky_triangle_count, sky_texture_ready, sky_frame_prepared;
static uint32 sky_texture;
extern void R_GenSkyTile(void *pixels);
#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_SkyAdd PS2_GS_SkyAdd_wa_raw
#endif
int PS2_GS_SkyAdd(const ps2_sky_point_t *polygon,int count,const ps2_sky_view_t *view)
{
 #ifdef PS2_GS_UPLOAD_AUDIT
 double started = Sys_FloatTime();
 int result = ps2_sky_tessellate(polygon,count,view,sky_triangles,&sky_triangle_count,PS2_SKY_MAX_TRIANGLES);
 upload_audit.sky_builds++;
 upload_audit.sky_ms += (Sys_FloatTime()-started)*1000.0;
 return result;
 #else
 return ps2_sky_tessellate(polygon,count,view,sky_triangles,&sky_triangle_count,PS2_SKY_MAX_TRIANGLES);
 #endif
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_SkyAdd
int PS2_GS_SkyAdd(const ps2_sky_point_t *polygon,int count,const ps2_sky_view_t *view)
{
    PS2_WABegin(WA_SKY);
    int result = PS2_GS_SkyAdd_wa_raw(polygon, count, view);
    PS2_WAEnd();
    return result;
}
#endif

int PS2_GS_SkyTriangleCount(void) { return sky_triangle_count; }
#endif

#ifdef PS2_GS_WORLD_SURFACE_ATLAS
#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
#define GS_WORLD_SURFACE_ATLAS_WIDTH 512
#define GS_WORLD_SURFACE_ATLAS_HEIGHT 512
typedef uint32 gs_world_surface_atlas_pixel_t;
#elif defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS)
#define GS_WORLD_SURFACE_ATLAS_WIDTH 1024
#define GS_WORLD_SURFACE_ATLAS_HEIGHT 512
typedef uint16 gs_world_surface_atlas_pixel_t;
#else
#define GS_WORLD_SURFACE_ATLAS_WIDTH 1024
#define GS_WORLD_SURFACE_ATLAS_HEIGHT 1024
typedef unsigned char gs_world_surface_atlas_pixel_t;
#endif
static uint32 world_surface_atlas_texture;
static int world_surface_atlas_ready;
#endif
static uint32 depth_buffer;
#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
static const short *software_depth_source;
static uint32 *software_depth_upload;
static int software_depth_width;
static int software_depth_height;
static int software_depth_required;
#endif
#ifdef PS2_GS_ALIAS_DIRECT
static uint32 alias_texture;
static uint32 alias_texture_clut;
static int alias_texture_ready;
static int alias_texture_clut_ready;
static uint32 alias_texture_clut_data[256] __attribute__((aligned(64)));
static unsigned char alias_texture_upload_data[512 * 256]
	__attribute__((aligned(64)));
#endif
static uint32 texture_clut_data[256] __attribute__((aligned(64)));
#ifdef PS2_GS_WORLD_UPLOAD_CHAIN
/* One additional REF tag; SDK/tail/flush retain all their existing storage. */
#define GS_TEXTURE_UPLOAD_QWORDS 65
static unsigned world_chain_joins, world_chain_qwords;
static unsigned world_chain_joins_last, world_chain_qwords_last;
#ifdef PS2_GS_WORLD_CACHE_PROTECT
static int world_cache_policy_active;
static unsigned world_cache_hits, world_cache_misses, world_cache_avoids;
static unsigned world_cache_last_hits, world_cache_last_misses, world_cache_last_avoids;
void PS2_GS_WorldCacheStats(unsigned *hits, unsigned *misses, unsigned *avoids)
{
    *hits = world_cache_last_hits; *misses = world_cache_last_misses; *avoids = world_cache_last_avoids;
}
#endif
#ifdef PS2_GS_REFRESH_UPLOAD_ONCE
static unsigned refresh_upload_skips, refresh_upload_last_skips;
unsigned PS2_GS_RefreshUploadSkips(void) { return refresh_upload_last_skips; }
#endif
void PS2_GS_WorldChainFinishFrame(void)
{
#ifdef PS2_GS_WORLD_CACHE_PROTECT
    world_cache_last_hits = world_cache_hits; world_cache_last_misses = world_cache_misses;
    world_cache_last_avoids = world_cache_avoids;
    world_cache_hits = world_cache_misses = world_cache_avoids = 0;
    world_cache_policy_active = 0;
#endif
#ifdef PS2_GS_REFRESH_UPLOAD_ONCE
    refresh_upload_last_skips = refresh_upload_skips;
    refresh_upload_skips = 0;
#endif
#ifdef PS2_GS_PAGE_AUDIT
    PS2_PAFinishFrame();
#endif
#ifdef PS2_GS_LIGHTMAP_PAGES
    world_lm_page_last_uploads = world_lm_page_uploads;
    world_lm_page_last_draws = world_lm_page_draws;
    world_lm_page_last_fallbacks = world_lm_page_fallbacks;
    world_lm_page_uploads = world_lm_page_draws = world_lm_page_fallbacks = 0;
    #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
    world_lm_page_last_keeps = world_lm_page_keeps;
    world_lm_page_last_drops = world_lm_page_drops;
    world_lm_page_keeps = world_lm_page_drops = 0;
    #endif
#endif
#ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
    PS2_LMAuditFinishFrame();
#endif
 world_chain_joins_last=world_chain_joins;world_chain_qwords_last=world_chain_qwords;
 world_chain_joins=world_chain_qwords=0;
#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
    lightmap_stream_last_attempts = lightmap_stream_attempts;
    lightmap_stream_last_reuses = lightmap_stream_reuses;
    lightmap_stream_attempts = lightmap_stream_reuses = 0;
#endif
}
void PS2_GS_WorldChainStats(unsigned *joins,unsigned *qwords)
{
 *joins=world_chain_joins_last;*qwords=world_chain_qwords_last;
}
#else
#define GS_TEXTURE_UPLOAD_QWORDS 64
#endif
static qword_t texture_upload_packet[GS_TEXTURE_UPLOAD_QWORDS] __attribute__((aligned(64)));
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
#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE
static const uint32 *viewmodel_overlay_data;
static uint32 viewmodel_upload_data[256 * 128]
	__attribute__((aligned(64)));
#endif
#if defined(PS2_GS_EXCLUSIVE_OWNERSHIP) && defined(PS2_GS_ALIAS_DIRECT)
static int entity_overlay_active;
static uint16 entity_overlay_width;
static uint16 entity_overlay_height;
static unsigned char *entity_overlay_data;
static int metrics_overlay_active;
static uint16 metrics_overlay_width;
static uint16 metrics_overlay_height;
static unsigned char *metrics_overlay_data;
#endif
#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH) || \
	defined(PS2_GS_LIGHTMAP_CACHE)
static uint32 lightmap_rgba[32 * 32] __attribute__((aligned(64)));
#define GS_WORLD_LIGHTMAP_STAGE_TEXELS (64 * 1024)
static uint32 world_lightmap_stage[GS_WORLD_LIGHTMAP_STAGE_TEXELS]
	__attribute__((aligned(64)));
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

#ifdef PS2_GS_WIDE_TEXTURE_SLOT
/* Reserve slot zero as 512x128 (same 64 KiB PSMT8 footprint as 256x256).
 * Ordinary textures use slots 1..23; the wide lane streams independently. */
static int texture_slot_width(int slot) { return slot==0?512:256; }
static int texture_slot_height(int slot) { return slot==0?128:256; }
static int texture_dimensions_supported(int width,int height)
{
 return width>0&&height>0&&((width<=256&&height<=256)||(width<=512&&height<=128));
}
static int texture_slot_fits(int slot,int width,int height)
{
 return texture_dimensions_supported(width,height)&&
        (width>256 ? slot==0 : slot>0);
}
#endif

typedef struct gs_texture_slot_s
{
	const void *key;
	uint32 address;
	uint32 last_used;
	uint16 width;
	uint16 height;
} gs_texture_slot_t;

static gs_texture_slot_t texture_cache[GS_TEXTURE_CACHE_SLOTS];
#ifdef PS2_GS_WORLD_CACHE_PROTECT
static unsigned char world_cache_protected[GS_TEXTURE_CACHE_SLOTS];
#endif
#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
/* graph_vram addresses/sizes are 32-bit words. Only full PSMT8 cache slots
 * with known page geometry may preserve the separate128x128 PSMCT32 page. */
typedef struct { uint32 first, end; int width, height, valid; } gs_page_upload_range_t;
static gs_page_upload_range_t world_lm_base_ranges[GS_TEXTURE_CACHE_SLOTS];
static gs_page_upload_range_t world_lm_page_range;
void PS2_GS_PageResidencyStats(unsigned *keeps, unsigned *drops)
{
    *keeps = world_lm_page_last_keeps; *drops = world_lm_page_last_drops;
}
static void record_world_lm_base_range(int slot, int address, int words, int width, int height)
{
    gs_page_upload_range_t *r;
    if (slot < 0 || slot >= GS_TEXTURE_CACHE_SLOTS) return;
    r = &world_lm_base_ranges[slot]; r->valid = 0;
    if (address < 0 || words != 16384 ||
        ((width != 256 || height != 256) && (width != 512 || height != 128)) ||
        (unsigned)address % GRAPH_ALIGN_PAGE ||
        (unsigned)address > GRAPH_VRAM_MAX_WORDS - 16384u) return;
    r->first = (uint32)address; r->end = r->first + 16384u;
    r->width = width; r->height = height; r->valid = 1;
}
static void record_world_lm_page_range(int address, int words)
{
    world_lm_page_range.valid = 0;
    if (address < 0 || words != 16384 || (unsigned)address % GRAPH_ALIGN_PAGE ||
        (unsigned)address > GRAPH_VRAM_MAX_WORDS - 16384u) return;
    world_lm_page_range.first = (uint32)address;
    world_lm_page_range.end = (uint32)address + 16384u;
    world_lm_page_range.valid = 1;
}
static int world_lm_upload_preserves_page(uint32 destination, uint32 stride,
    uint32 psm, unsigned width, unsigned height, uint32 bytes)
{
    int i;
    if (!world_lm_page_range.valid || psm != GS_PSM_8 || !width || !height ||
        width > 512 || height > 256 || bytes != width * height) return 0;
    for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i) {
        const gs_page_upload_range_t *r = &world_lm_base_ranges[i];
        if (!r->valid || destination != r->first || stride != (unsigned)r->width ||
            width > (unsigned)r->width || height > (unsigned)r->height) continue;
        /* Use full allocated ranges, never the smaller linear upload byte count:
         * GS swizzling can touch blocks throughout the slot's page layout. */
        if (r->end <= world_lm_page_range.first || world_lm_page_range.end <= r->first)
            return 1;
    }
    return 0;
}
#endif
static ps2_gs_texture_stats_t texture_stats;
#ifdef PS2_WORLD_FORCE_PROFILE
/* First cause is exclusive; the mask also preserves overlapping failures. */
static int world_failure_detail, world_failure_mask;
#ifdef PS2_WORLD_SURFACE_PROFILE
static int world_surface_failure;
void PS2_GS_WorldSurfaceRejectReason(int reason)
{
 if (!world_surface_failure) world_surface_failure = reason;
}
int PS2_GS_WorldSurfaceFailure(void) { return world_surface_failure; }
#endif
static void world_failure_note(int reason, int mask)
{
 if (!world_failure_detail) world_failure_detail = reason;
 world_failure_mask |= mask;
}
int PS2_GS_WorldFailureDetail(void) { return world_failure_detail; }
int PS2_GS_WorldFailureMask(void) { return world_failure_mask; }
void PS2_GS_WorldForceReason(int reason)
{
 world_failure_note(reason, 2);
 PS2_GS_WorldFrameForceSoftware();
}
#endif
static uint32 texture_use_serial;
static int texture_cache_ready;
#ifdef PS2_GS_NPOT_RESAMPLE
static unsigned char
	texture_resample_pixels[GS_TEXTURE_SLOT_WIDTH * GS_TEXTURE_SLOT_HEIGHT]
	__attribute__((aligned(64)));
#endif
#ifdef PS2_GS_WORLD_COLOR_COMPARE
static int world_colour_last_active;
static int world_colour_last_surfaces;
static int world_colour_last_surfaces_expected;
static int world_colour_last_lightmaps;
static int world_colour_last_lightmaps_expected;
static int world_colour_frame_lightmaps;
#endif
#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
static int world_colour_ownership_allowed;
static int world_colour_ownership_used;
#endif
#if defined(PS2_GS_ALIAS_PROBE) || defined(PS2_GS_ALIAS_DIRECT)
#define GS_ALIAS_PROBE_MAX_TRIANGLES 4096
#define GS_ALIAS_PROBE_MAX_MODELS 128
#define GS_ALIAS_TEXTURE_WIDTH 512
#define GS_ALIAS_TEXTURE_HEIGHT 256
typedef struct gs_alias_probe_model_s
{
	const unsigned char *skin_pixels;
	unsigned short skin_width;
	unsigned short skin_height;
	unsigned short first_triangle;
	unsigned char is_viewmodel;
} gs_alias_probe_model_t;
static volatile ps2_gs_alias_probe_vertex_t
	alias_probe_vertices[GS_ALIAS_PROBE_MAX_TRIANGLES * 3];
static unsigned char
	alias_probe_viewmodel[GS_ALIAS_PROBE_MAX_TRIANGLES];
static unsigned char
	alias_probe_model_index[GS_ALIAS_PROBE_MAX_TRIANGLES];
static gs_alias_probe_model_t
	alias_probe_models[GS_ALIAS_PROBE_MAX_MODELS];
static int alias_probe_frame_failed;
#ifdef PS2_SCENE_BENCH
static void scene_entity_failure(unsigned failure, unsigned used, unsigned limit)
{
    if (!ps2_hall_audit.entity_failure) {
        ps2_hall_audit.entity_failure = failure;
        ps2_hall_audit.entity_used = used;
        ps2_hall_audit.entity_limit = limit;
    }
}
#endif
#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
static int viewmodel_capture_complete;
static int viewmodel_gs_colour_owner;
#endif
static int alias_probe_model_count;
static int alias_probe_current_model;
static int alias_probe_triangle_count;
#endif
#ifdef PS2_GS_SPRITE_DIRECT
#define GS_SPRITE_MAX_MODELS 128
#define GS_SPRITE_MAX_VERTICES 1024
typedef struct gs_sprite_model_s
{
	const unsigned char *pixels;
	unsigned short width;
	unsigned short height;
	unsigned short first_vertex;
	unsigned char vertex_count;
} gs_sprite_model_t;
static gs_sprite_model_t sprite_models[GS_SPRITE_MAX_MODELS];
static ps2_gs_sprite_vertex_t sprite_vertices[GS_SPRITE_MAX_VERTICES];
static int sprite_model_count;
static int sprite_vertex_count;
#endif
#ifdef PS2_GS_PARTICLE_DIRECT
#define GS_PARTICLE_MAX 2048
typedef struct gs_particle_s
{
	unsigned short x;
	unsigned short y;
	unsigned char width;
	unsigned char height;
	unsigned char color;
	float inverse_z;
} gs_particle_t;
static gs_particle_t particles[GS_PARTICLE_MAX];
static int particle_count;
#endif
#ifdef PS2_GS_TURBULENT_DIRECT
#define GS_TURBULENT_MAX_SURFACES 48
#ifdef PS2_WATER_QUEUE_AB
#define GS_TURBULENT_STORAGE DEMO_WATER_HIGH_LIMIT
#define GS_TURBULENT_LIMIT() CL_PS2_DemoWaterLimit()
#else
#ifdef PS2_GS_TURBULENT_SURFACE_LIMIT
#define GS_TURBULENT_STORAGE PS2_GS_TURBULENT_SURFACE_LIMIT
#else
#define GS_TURBULENT_STORAGE GS_TURBULENT_MAX_SURFACES
#endif
#define GS_TURBULENT_LIMIT() GS_TURBULENT_STORAGE
#endif
typedef struct gs_turbulent_surface_s
{
	const unsigned char *base_pixels;
	unsigned char vertex_count;
#ifdef PS2_GS_TURBULENT_SPANS
	int span_first, span_count;
	float planes[9]; /* q, s/q numerator, t/q numerator; origin, dx, dy */
#endif
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
} gs_turbulent_surface_t;
static gs_turbulent_surface_t
	turbulent_surfaces[GS_TURBULENT_STORAGE];
static int turbulent_surface_count;
#ifdef PS2_GS_TURBULENT_SPANS
#define GS_TURBULENT_MAX_SPANS 8192
static struct { unsigned short x, y, count; } turbulent_spans[GS_TURBULENT_MAX_SPANS];
static int turbulent_span_count;
#endif
/* R_GenTurbTile writes TILE_SIZE squared bytes: the warp period is 128,
 * even though its source texture is only 64x64. */
static unsigned char turbulent_tile[128 * 128] __attribute__((aligned(64)));
#ifdef PS2_GS_TURBULENT_RGBA_TEXTURE
static uint32 turbulent_rgba_tile[128 * 128] __attribute__((aligned(64)));
#ifdef PS2_GS_TURBULENT_REUSE
/* One extra tile: 64 KiB, with no additional VRAM allocation. */
static uint32 turbulent_rgba_spare[128 * 128] __attribute__((aligned(64)));
typedef struct {
	const unsigned char *keys[2];
	int next, resident;
} turbulent_tile_cache_t;
static int turbulent_tile_slot(turbulent_tile_cache_t *cache,
	const unsigned char *pixels, int *generate)
{
	int slot;
	for (slot = 0; slot < 2; ++slot)
		if (cache->keys[slot] == pixels) { *generate = 0; return slot; }
	slot = cache->next;
	cache->next ^= 1;
	cache->keys[slot] = pixels;
	if (cache->resident == slot) cache->resident = -1;
	*generate = 1;
	return slot;
}
#endif
static uint32 turbulent_texture;
static int turbulent_texture_ready;
#endif
#endif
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
#ifdef PS2_GS_BRUSH_SPAN_CLIP
#define GS_BRUSH_SPAN_MAX_FRAGMENTS 3000
typedef struct gs_brush_span_fragment_s
{
	ps2_gs_screen_vertex_t vertices[4];
	#ifdef PS2_GS_BRUSH_AFFINE_ST
	float depth_q[4];
	#endif
} gs_brush_span_fragment_t;
static gs_brush_span_fragment_t
	brush_span_fragments[GS_BRUSH_SPAN_MAX_FRAGMENTS];
static int brush_span_fragment_count;
#endif

static uint64 pack_world_base_rgbaq(const ps2_gs_screen_vertex_t *vertex)
{
	#ifdef PS2_GS_WORLD_AFFINE_ST
	(void)vertex;
	return pack_rgbaq(1.0f);
	#else
	return pack_rgbaq(vertex->q);
	#endif
}

typedef struct gs_world_batch_surface_s
{
	#ifdef PS2_SCENE_BENCH
	unsigned texture_revision;
	#endif
	const void *key;
	int texture_width;
	int texture_height;
	const unsigned char *texture_pixels;
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	int atlas_x;
	int atlas_y;
	int atlas_source_width;
	int atlas_source_height;
	#endif
	int lightmap_width;
	int lightmap_height;
	const unsigned char *lightmap_samples;
	unsigned char lightmap_styles[4];
	int lightmap_scales[4];
	int ambient_light;
	int lightmap_dynamic;
	msurface_t *lightmap_surface;
	const uint32 *lightmap_staged;
	int depth_safe;
	int brush;
#ifdef PS2_GS_LIFT_DEPTH
	float lift_origin, lift_u, lift_v;
#endif
	int vertex_count;
	ps2_gs_screen_vertex_t vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	int span_first;
	int span_count;
	#endif
} gs_world_batch_surface_t;

static gs_world_batch_surface_t
	world_batch[PS2_GS_WORLD_BATCH_MAX_SURFACES];
static int world_batch_count;
#ifdef PS2_GS_LIFT_DEPTH
void PS2_GS_SetLastBrushDepthPlane(float origin, float u, float v)
{
	if (!world_batch_count) return;
	gs_world_batch_surface_t *surface = &world_batch[world_batch_count - 1];
	if (!surface->brush) return;
	surface->lift_origin = origin;
	surface->lift_u = u;
	surface->lift_v = v;
}

static float brush_depth_q(const gs_world_batch_surface_t *surface,
	const ps2_gs_screen_vertex_t *vertex)
{
	if (surface->brush && (surface->lift_v || surface->lift_u || surface->lift_origin))
	{
		float x = ((int)vertex->x - 32768) / 16.0f;
		float y = ((int)vertex->y - 32768) / 16.0f;
		float q = surface->lift_origin + x * surface->lift_u + y * surface->lift_v;
		/* Break coplanar rounding ties only in Z. Keep texture STQ intact. */
		if (q > 0 && q < 1.0f) return q * 1.000004f;
	}
	return vertex->q;
}
#endif
#ifdef PS2_SCENE_BENCH
void PS2_SceneBrushTextureRevision(unsigned revision)
{
    if (world_batch_count && world_batch[world_batch_count - 1].brush)
        world_batch[world_batch_count - 1].texture_revision = revision;
}
#endif
#ifdef PS2_GS_WORLD_CACHE_PROTECT
static void begin_world_cache_policy(int enabled)
{
    int slot, i;
    memset(world_cache_protected, 0, sizeof(world_cache_protected));
    world_cache_policy_active = enabled;
    if (!enabled) return;
    for (slot = 0; slot < GS_TEXTURE_CACHE_SLOTS; ++slot) {
        if (!texture_cache[slot].key) continue;
        for (i = 0; i < world_batch_count; ++i)
            if (world_batch[i].key == texture_cache[slot].key) {
                world_cache_protected[slot] = 1;
                break;
            }
    }
}
static void release_world_cache_group(const void *key)
{
    int slot;
    if (!world_cache_policy_active) return;
    /* Each first-key group draws once. The current group's slot may be reused
     * after its geometry; the upload chain drains that geometry before writes. */
    for (slot = 0; slot < GS_TEXTURE_CACHE_SLOTS; ++slot)
        if (texture_cache[slot].key == key) world_cache_protected[slot] = 0;
}
static void end_world_cache_policy(void)
{
    world_cache_policy_active = 0;
    memset(world_cache_protected, 0, sizeof(world_cache_protected));
}
#endif
#ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
/* Prepared lightmap geometry belongs only to the current base/lightmap pair. */
static uint64 world_pair_lightmap_ad[PS2_GS_WORLD_PROBE_MAX_VERTS * 18];
static const gs_world_batch_surface_t *world_pair_geometry_surface;
static int world_pair_geometry_active, world_pair_geometry_words;
#endif
#if defined(PS2_GS_WORLD_GROUP_INDEX) && !defined(PS2_GS_WORLD_SURFACE_ATLAS)
/* Frame-local index: preserve first-key order and capture order within a key.
 * Build after capture/validation, never retain pointers across queue resets. */
#define GS_WORLD_GROUP_HASH_SIZE 2048
#if PS2_GS_WORLD_BATCH_MAX_SURFACES >= GS_WORLD_GROUP_HASH_SIZE
#error World group hash needs an empty slot even with all distinct keys
#endif
static int world_group_hash[GS_WORLD_GROUP_HASH_SIZE];
static int world_group_tail[GS_WORLD_GROUP_HASH_SIZE];
static int world_group_roots[PS2_GS_WORLD_BATCH_MAX_SURFACES];
static int world_group_next[PS2_GS_WORLD_BATCH_MAX_SURFACES];
static int world_group_count;

static void index_world_groups(void)
{
    int i;
    memset(world_group_hash, 0, sizeof(world_group_hash));
    world_group_count = 0;
    for (i = 0; i < world_batch_count; ++i)
    {
        size_t key = (size_t)world_batch[i].key;
        unsigned int bucket = ((key >> 4) ^ (key >> 15)) &
            (GS_WORLD_GROUP_HASH_SIZE - 1);
        while (world_group_hash[bucket] &&
            world_batch[world_group_hash[bucket] - 1].key != world_batch[i].key)
            bucket = (bucket + 1) & (GS_WORLD_GROUP_HASH_SIZE - 1);
        world_group_next[i] = -1;
        if (!world_group_hash[bucket])
        {
            world_group_hash[bucket] = i + 1;
            world_group_roots[world_group_count++] = i;
        }
        else
            world_group_next[world_group_tail[bucket]] = i;
        world_group_tail[bucket] = i;
    }
}
#endif
#ifdef PS2_GS_WORLD_SURFACE_CACHE
#define GS_WORLD_SURFACE_STAGE_BYTES (2 * 1024 * 1024)
static unsigned char world_surface_stage[GS_WORLD_SURFACE_STAGE_BYTES]
	__attribute__((aligned(64)));
static int world_surface_stage_cursor;
#endif
#ifdef PS2_GS_WORLD_SURFACE_ATLAS
static gs_world_surface_atlas_pixel_t world_surface_atlas_pixels[
	GS_WORLD_SURFACE_ATLAS_WIDTH * GS_WORLD_SURFACE_ATLAS_HEIGHT]
	__attribute__((aligned(64)));
static int world_surface_atlas_x;
static int world_surface_atlas_y;
static int world_surface_atlas_row_height;
static int world_surface_atlas_used_height;
#endif

#ifdef PS2_GS_WORLD_SURFACE_ATLAS
static uint64 pack_world_base_st(const gs_world_batch_surface_t *surface,
	const ps2_gs_screen_vertex_t *vertex)
{
	#ifdef PS2_GS_WORLD_AFFINE_ST
	float q = vertex->q;
	float source_s = q > 0.000001f ? vertex->s / q : vertex->s;
	float source_t = q > 0.000001f ? vertex->t / q : vertex->t;
	float s = source_s * surface->atlas_source_width /
		GS_WORLD_SURFACE_ATLAS_WIDTH + (float)surface->atlas_x /
		GS_WORLD_SURFACE_ATLAS_WIDTH;
	float t = source_t * surface->atlas_source_height /
		GS_WORLD_SURFACE_ATLAS_HEIGHT + (float)surface->atlas_y /
		GS_WORLD_SURFACE_ATLAS_HEIGHT;
	#else
	float s = vertex->s * surface->atlas_source_width /
		GS_WORLD_SURFACE_ATLAS_WIDTH + vertex->q * surface->atlas_x /
		GS_WORLD_SURFACE_ATLAS_WIDTH;
	float t = vertex->t * surface->atlas_source_height /
		GS_WORLD_SURFACE_ATLAS_HEIGHT + vertex->q * surface->atlas_y /
		GS_WORLD_SURFACE_ATLAS_HEIGHT;
	#endif
	return pack_st(s, t);
}

#if defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS) || \
	defined(PS2_GS_WORLD_CACHE_HIGHCOLOR)
static gs_world_surface_atlas_pixel_t world_surface_colour(
	unsigned char palette_index)
{
	int csm1 = (palette_index & ~0x18) |
		((palette_index & 0x08) << 1) |
		((palette_index & 0x10) >> 1);
	uint32 colour = texture_clut_data[csm1];
	#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
	return colour;
	#else
	return (uint16)(((colour >> 3) & 0x001f) |
		((colour >> 6) & 0x03e0) |
		((colour >> 9) & 0x7c00) | 0x8000);
	#endif
}
#endif

#include "ps2_frame_profile.h"
#ifdef PS2_ATLAS_PROFILE
extern float Sys_FloatTime(void);
#endif
static int build_world_surface_atlas(void)
{
	int order[PS2_GS_WORLD_BATCH_MAX_SURFACES];
	int i;
	#ifdef PS2_ATLAS_PROFILE
	double atlas_sort_start = Sys_FloatTime();
	#endif
	world_surface_atlas_x = 0;
	world_surface_atlas_y = 0;
	world_surface_atlas_row_height = 0;
	world_surface_atlas_used_height = 0;
	for (i = 0; i < world_batch_count; ++i)
		order[i] = i;
	/* BSP traversal order interleaves tiny and tall cache rectangles. Packing
	 * tallest-first removes most shelf gaps without changing draw order. */
	for (i = 1; i < world_batch_count; ++i)
	{
		int selected = order[i];
		int selected_height =
			world_batch[selected].atlas_source_height;
		int selected_width = world_batch[selected].atlas_source_width;
		int position = i;
		while (position > 0)
		{
			gs_world_batch_surface_t *previous =
				&world_batch[order[position - 1]];
			if (previous->atlas_source_height > selected_height ||
				(previous->atlas_source_height == selected_height &&
				 previous->atlas_source_width >= selected_width))
				break;
			order[position] = order[position - 1];
			position--;
		}
		order[position] = selected;
	}
	#ifdef PS2_ATLAS_PROFILE
	ps2_render_rest_current[RP_ATLAS_SORT] += Sys_FloatTime() - atlas_sort_start;
	#endif
	for (i = 0; i < world_batch_count; ++i)
	{
		gs_world_batch_surface_t *surface = &world_batch[order[i]];
		int width = surface->atlas_source_width;
		int height = surface->atlas_source_height;
		int packed_width = width + 2;
		int packed_height = height + 2;
		int packed_x = world_surface_atlas_x;
		int packed_y = world_surface_atlas_y;
		int row;
		if (!surface->texture_pixels || width <= 0 || height <= 0)
			return 0;
		if (packed_x + packed_width > GS_WORLD_SURFACE_ATLAS_WIDTH)
		{
			packed_x = 0;
			packed_y += world_surface_atlas_row_height;
		}
		if (packed_y + packed_height > GS_WORLD_SURFACE_ATLAS_HEIGHT)
			return 0;
		surface->atlas_x = packed_x + 1;
		surface->atlas_y = packed_y + 1;
		#ifdef PS2_ATLAS_PROFILE
		{ double rows_start = Sys_FloatTime();
		#endif
		for (row = 0; row < height; ++row)
		{
			gs_world_surface_atlas_pixel_t *destination =
				&world_surface_atlas_pixels[
				(surface->atlas_y + row) * GS_WORLD_SURFACE_ATLAS_WIDTH +
				surface->atlas_x];
			#if defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS) || \
				defined(PS2_GS_WORLD_CACHE_HIGHCOLOR)
			const unsigned char *source =
				&surface->texture_pixels[row * width];
			int column;
			for (column = 0; column < width; ++column)
				destination[column] = world_surface_colour(source[column]);
			#else
			const unsigned char *source =
				&surface->texture_pixels[row * width];
			memcpy(destination, source, width);
			#endif
			destination[-1] = destination[0];
			destination[width] = destination[width - 1];
		}
		#ifdef PS2_ATLAS_PROFILE
		ps2_render_rest_current[RP_ATLAS_ROWS] += Sys_FloatTime() - rows_start; }
		{ double edges_start = Sys_FloatTime();
		#endif
		memcpy(&world_surface_atlas_pixels[
			packed_y * GS_WORLD_SURFACE_ATLAS_WIDTH + packed_x],
			&world_surface_atlas_pixels[
				surface->atlas_y * GS_WORLD_SURFACE_ATLAS_WIDTH + packed_x],
			packed_width * sizeof(world_surface_atlas_pixels[0]));
		memcpy(&world_surface_atlas_pixels[
			(packed_y + packed_height - 1) *
				GS_WORLD_SURFACE_ATLAS_WIDTH + packed_x],
			&world_surface_atlas_pixels[
				(surface->atlas_y + height - 1) *
				GS_WORLD_SURFACE_ATLAS_WIDTH + packed_x],
			packed_width * sizeof(world_surface_atlas_pixels[0]));
		#ifdef PS2_ATLAS_PROFILE
		ps2_render_rest_current[RP_ATLAS_EDGES] += Sys_FloatTime() - edges_start; }
		#endif
		if (packed_x == 0)
		{
			world_surface_atlas_y = packed_y;
			world_surface_atlas_row_height = packed_height;
		}
		world_surface_atlas_x = packed_x + packed_width;
		if (packed_y + packed_height > world_surface_atlas_used_height)
			world_surface_atlas_used_height = packed_y + packed_height;
		#ifdef PS2_SCENE_BENCH
		surface->texture_revision = 0;
		#endif
		surface->key = world_surface_atlas_pixels;
		surface->texture_width = GS_WORLD_SURFACE_ATLAS_WIDTH;
		surface->texture_height = GS_WORLD_SURFACE_ATLAS_HEIGHT;
		surface->texture_pixels =
			(const unsigned char *)world_surface_atlas_pixels;
	}
	return world_surface_atlas_used_height > 0;
}
#endif

static uint32 world_depth(float inverse_z)
{
	#if defined(PS2_GS_WORLD_Z32) || defined(PS2_GS_NATIVE_WORLD_Z32)
	/* Retain substantially more inverse-depth precision for nearly coplanar
	 * world/brush intersections while keeping the value signed-positive for a
	 * predictable float-to-integer conversion on the EE. */
	float scaled = inverse_z * 10737418235.0f;
	if (scaled < 1.0f)
		return 1;
	if (scaled > 2147483520.0f)
		return 2147483520u;
	return (uint32)scaled;
	#else
	#ifdef PS2_GS_NATIVE_WORLD_DEPTH
	/* A143Z: direct alias Z and Quake's signed Software Z both use
	 * inverse_z * 32768. Keep native GS world geometry in that same scale so
	 * its interpolated Z can replace, rather than be replaced by, Software Z. */
	float scaled = inverse_z * 32768.0f;
	#else
	/* Alias models may reach Quake's five-unit near clip plane.  Mapping
	 * 1 / 5 to the top of Z16 keeps muzzle-close projectiles representable
	 * instead of saturating their whole model at 65535. */
	float scaled = inverse_z * 327675.0f;
	#endif
	if (scaled < 1.0f)
		return 1;
	if (scaled > 65535.0f)
		return 65535;
	return (uint32)scaled;
	#endif
}

static uint32 world_surface_depth(const gs_world_batch_surface_t *surface,
	float inverse_z)
{
	uint32 depth = world_depth(inverse_z);
	#ifdef PS2_GS_BRUSH_DEPTH_BIAS
	/* A102B: a moving BSP brush can stop exactly flush with an ordinary BSP
	 * floor.  Their independently projected planes are only nearly coplanar,
	 * so GEQUAL cannot settle the tie: interpolated Z alternates by triangle.
	 * Give only the later brush layer a tiny fixed Z32 priority.  16384 is less
	 * than 0.02 world units around z=100 and leaves unrelated geometry alone. */
	if (surface && surface->brush)
	{
		const uint32 bias = 16384u;
		const uint32 maximum = 2147483520u;
		depth = depth < maximum - bias ? depth + bias : maximum;
	}
	#else
	(void)surface;
	#endif
	return depth;
}

#ifdef PS2_GS_NATIVE_WORLD_Z32
#define GS_WORLD_DEPTH_PSM GS_PSMZ_32
#elif defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16)
#define GS_WORLD_DEPTH_PSM GS_PSMZ_16
#elif defined(PS2_GS_WORLD_Z32)
#define GS_WORLD_DEPTH_PSM GS_PSMZ_32
#else
#define GS_WORLD_DEPTH_PSM GS_PSMZ_16
#endif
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

#ifdef PS2_GS_WIDE_TEXTURE_SLOT
static int texture_clamp_max(uint32 extent) { return (1 << texture_log2(extent))-1; }
#endif

#ifdef PS2_GS_NPOT_RESAMPLE
static const unsigned char *texture_upload_pixels(
	const unsigned char *pixels, int width, int height,
	int *upload_width, int *upload_height)
{
 #ifdef PS2_GS_UPLOAD_AUDIT
 double started;
 #endif
    #ifdef PS2_GS_NPOT_SHIFT_RESAMPLE
    int width_log2 = texture_log2(width);
    int height_log2 = texture_log2(height);
    int extent_width = 1 << width_log2;
    int extent_height = 1 << height_log2;
    #else
	int extent_width = 1 << texture_log2(width);
	int extent_height = 1 << texture_log2(height);
    #endif
	int y;

	*upload_width = extent_width;
	*upload_height = extent_height;
	if (extent_width == width && extent_height == height) {
        #ifdef PS2_GS_CACHE_PREP_AUDIT
        PS2_PACacheCount(PC_POT, 1);
        #endif
        return pixels;
    }
    #ifdef PS2_GS_CACHE_PREP_AUDIT
    double resample_started = ps2_pa_world_active ? PS2_PANow() : -1.0;
    #endif
    #ifdef PS2_SCENE_BENCH
    unsigned scene_resample_start = scene_tex_active ? PS2_SceneBenchReadCount() : 0;
    #endif

 #ifdef PS2_GS_UPLOAD_AUDIT
 started = Sys_FloatTime();
 #endif
	/* GS repeat uses the power-of-two extent encoded by TEX0. Resample the
	 * complete Quake texture into that extent so existing normalized ST keeps
	 * the original phase and repeat count. Merely padding a 48x48 button to
	 * 64x64 would expose the unused border and shift its artwork. */
    #if defined(PS2_GS_NPOT_ROW_RESAMPLE) || defined(PS2_A313B)
    {
        /* Call-local mapping: no pixel identity or content persists across uploads. */
        unsigned short columns[512];
        int previous_y = -1, x;
        if (width != extent_width)
            for (x = 0; x < extent_width; ++x)
                columns[x] = ((2 * x + 1) * width) >> (width_log2 + 1);
        for (y = 0; y < extent_height; ++y) {
            int source_y = ((2 * y + 1) * height) >> (height_log2 + 1);
            unsigned char *destination = texture_resample_pixels + y * extent_width;
            const unsigned char *source = pixels + source_y * width;
            if (source_y == previous_y)
                memcpy(destination, destination - extent_width, extent_width);
            else if (width == extent_width)
                memcpy(destination, source, extent_width);
            else {
#ifdef PS2_A313B
                #pragma GCC unroll 8
#endif
                for (x = 0; x < extent_width; ++x)
                    destination[x] = source[columns[x]];
            }
            previous_y = source_y;
        }
    }
    #else
	for (y = 0; y < extent_height; ++y)
	{
        #ifdef PS2_GS_NPOT_SHIFT_RESAMPLE
        /* Positive bounded coordinates: division by2*extent is an exact shift. */
        int source_y = ((2 * y + 1) * height) >> (height_log2 + 1);
        #else
		int source_y = (2 * y + 1) * height / (2 * extent_height);
        #endif
		int x;
		for (x = 0; x < extent_width; ++x)
		{
            #ifdef PS2_GS_NPOT_SHIFT_RESAMPLE
            int source_x = ((2 * x + 1) * width) >> (width_log2 + 1);
            #else
			int source_x = (2 * x + 1) * width / (2 * extent_width);
            #endif
			texture_resample_pixels[y * extent_width + x] =
				pixels[source_y * width + source_x];
		}
	}
    #endif
    #ifdef PS2_SCENE_BENCH
    if (scene_tex_active) {
        int timing = scene_tex_refresh ? SCENE_TEX_RESAMPLE_REFRESH : SCENE_TEX_RESAMPLE_MISS;
        int event = scene_tex_refresh ? SCENE_TEX_NPOT_REFRESH : SCENE_TEX_NPOT_MISS;
        ps2_scene_tex_ticks[timing] += PS2_SceneBenchReadCount() - scene_resample_start;
        ++ps2_scene_tex_events[event];
        ps2_scene_tex_events[SCENE_TEX_BRUSH_BUILD] += scene_tex_brush;
    }
    #endif
 #ifdef PS2_GS_UPLOAD_AUDIT
 upload_audit.npot_calls++;
 upload_audit.npot_ms += (Sys_FloatTime()-started)*1000.0;
 #endif
    #ifdef PS2_GS_CACHE_PREP_AUDIT
    if (resample_started >= 0.0) PS2_PAMark(PA_RESAMPLE, resample_started);
    PS2_PACacheCount(PC_INPUT_BYTES, width * height);
    PS2_PACacheCount(PC_OUTPUT_BYTES, extent_width * extent_height);
    #endif
	return texture_resample_pixels;
}

#ifdef PS2_SCENE_BENCH
#ifdef PS2_WATER_QUEUE_AB
void PS2_SceneTextureCacheReset(void) {}
void PS2_SceneTextureCacheStats(unsigned *used, unsigned *capacity,
    unsigned *entries, unsigned *entry_limit)
{
    *used = *capacity = *entries = *entry_limit = 0;
}
int PS2_SceneTextureCached(const void *key, int brush, int width, int height)
{
    (void)key; (void)brush; (void)width; (void)height;
    return 0;
}
#else
/* EE payloads survive eviction from VRAM. Brush revisions identify the exact
 * Software cache rebuild whose pixels were copied into the world batch. */
static unsigned char scene_npot_pixels[2][64 * 1024] __attribute__((aligned(64)));
static struct {
    const void *key;
    unsigned revision;
    unsigned short width, height, upload_width, upload_height;
} scene_npot_entries[2];
static unsigned scene_npot_count;

void PS2_SceneTextureCacheReset(void)
{
    scene_npot_count = 0;
}

void PS2_SceneTextureCacheStats(unsigned *used, unsigned *capacity,
    unsigned *entries, unsigned *entry_limit)
{
    *used = scene_npot_count * sizeof(scene_npot_pixels[0]);
    *capacity = sizeof(scene_npot_pixels);
    *entries = scene_npot_count;
    *entry_limit = sizeof(scene_npot_entries) / sizeof(scene_npot_entries[0]);
}

static unsigned scene_npot_find(const void *key, int width, int height)
{
    unsigned i;
    for (i = 0; i < scene_npot_count; ++i) {
        if (scene_npot_entries[i].key == key &&
            scene_npot_entries[i].width == width && scene_npot_entries[i].height == height)
            break;
    }
    return i;
}

int PS2_SceneTextureCached(const void *key, int brush, int width, int height)
{
    return brush && scene_npot_find(key, width, height) < scene_npot_count;
}

static const unsigned char *scene_npot_upload_pixels(const void *key,
    const unsigned char *pixels, int width, int height, int *upload_width, int *upload_height)
{
    if (!((width & (width - 1)) || (height & (height - 1))))
        return texture_upload_pixels(pixels, width, height, upload_width, upload_height);

    int audit = scene_tex_active && PS2_SceneBenchAuditNpot();
    /* Reserve the pool for the expensive brush conversions. Small textures
     * must not take space before the two full-size payloads are seen. */
    int eligible = scene_tex_brush && scene_tex_revision &&
        (1u << (texture_log2(width) + texture_log2(height))) == 65536;
    if (!scene_tex_cache_enabled || !eligible) {
        unsigned start = audit ? PS2_SceneBenchReadCount() : 0;
        const unsigned char *converted = texture_upload_pixels(pixels, width, height, upload_width, upload_height);
        if (audit) {
            unsigned elapsed = PS2_SceneBenchReadCount() - start;
            unsigned size = (unsigned)*upload_width * *upload_height;
            PS2_SceneBenchNpotSample(key, scene_tex_brush, width, height,
                (size + 63) & ~63u, elapsed, SCENE_NPOT_BUILD);
        }
        return converted;
    }

    unsigned i = scene_npot_find(key, width, height);
    if (i < scene_npot_count) {
        *upload_width = scene_npot_entries[i].upload_width;
        *upload_height = scene_npot_entries[i].upload_height;
        unsigned char *cached = scene_npot_pixels[i];
        unsigned bytes = sizeof(scene_npot_pixels[i]);
        if (scene_npot_entries[i].revision != scene_tex_revision) {
            if (scene_tex_active) ++ps2_scene_tex_events[SCENE_TEX_BRUSH_CHANGED];
#ifdef PS2_DEMO1_BENCHMARK
            CL_PS2_DemoNpotCount(DEMO_NPOT_CHANGED);
#endif
            const unsigned char *converted = texture_upload_pixels(pixels, width, height, upload_width, upload_height);
            memcpy(cached, converted, bytes);
            scene_npot_entries[i].revision = scene_tex_revision;
            if (audit) PS2_SceneBenchNpotSample(key, scene_tex_brush, width, height, bytes, 0, SCENE_NPOT_BUILD);
            return converted;
        }
        if (scene_tex_active) ++ps2_scene_tex_events[SCENE_TEX_REUSED];
        if (scene_tex_active && scene_tex_brush) ++ps2_scene_tex_events[SCENE_TEX_BRUSH_REUSED];
#ifdef PS2_DEMO1_BENCHMARK
        CL_PS2_DemoNpotCount(DEMO_NPOT_HIT);
#endif
        if (audit) PS2_SceneBenchNpotSample(key, scene_tex_brush, width, height, bytes, 0, SCENE_NPOT_HIT);
        return cached;
    }

    const unsigned char *converted = texture_upload_pixels(pixels, width, height, upload_width, upload_height);
    unsigned bytes = sizeof(scene_npot_pixels[0]);
    int outcome = SCENE_NPOT_REJECT;
    /* A full pool retains existing entries and serves new misses from scratch. */
    if (scene_npot_count == sizeof(scene_npot_entries) / sizeof(scene_npot_entries[0])) {
        if (scene_tex_active) ++ps2_scene_tex_events[SCENE_TEX_POOL_BYTES_REJECT];
#ifdef PS2_DEMO1_BENCHMARK
        CL_PS2_DemoNpotCount(DEMO_NPOT_FULL);
#endif
    } else {
        outcome = SCENE_NPOT_BUILD;
        ++scene_npot_count;
        scene_npot_entries[i].key = key;
        scene_npot_entries[i].width = width;
        scene_npot_entries[i].height = height;
        scene_npot_entries[i].upload_width = *upload_width;
        scene_npot_entries[i].upload_height = *upload_height;
        scene_npot_entries[i].revision = scene_tex_revision;
        memcpy(scene_npot_pixels[i], converted, bytes);
    }
    if (audit) PS2_SceneBenchNpotSample(key, scene_tex_brush, width, height, bytes, 0, outcome);
    return converted;
}
#endif
#endif
#endif

#ifdef PS2_GS_TEXTURE_TRANSFER_TAIL
static qword_t texture_upload_tail __attribute__((aligned(64)));
static qword_t *append_texture_transfer_tail(qword_t *q,
 const void *data, uint32 bytes)
{
 uint32 remainder = bytes & 15u;
 if (!remainder)
  return q;
 /* SDK draw_texture_transfer sends floor(bytes/16) qwords. TRXREG still
  * requests all pixels: complete the current image transfer before TEXFLUSH.
  * Copy only valid bytes, rather than DMA-reading past a caller's buffer. */
 memset(&texture_upload_tail, 0, sizeof(texture_upload_tail));
 memcpy(&texture_upload_tail, (const unsigned char *)data +
  (bytes & ~15u), remainder);
 DMATAG_CNT(q, 1, 0, 0, 0); q++;
 PACK_GIFTAG(q, GIF_SET_TAG(1, 0, 0, 0, 2, 0), 0); q++;
 DMATAG_REF(q, 1, (uint32)(unsigned long)&texture_upload_tail, 0, 0, 0); q++;
 return q;
}
#endif

#ifdef PS2_WORLD_STAGE_AUDIT
#define upload_image upload_image_wa_raw
#endif
static void upload_image(uint32 destination, uint32 destination_width,
	uint32 psm, uint16 width, uint16 height, void *data, uint32 bytes)
{
	qword_t *q = texture_upload_packet;
#ifdef PS2_SCENE_BENCH
    ps2_scene_submit_scope_t scene_chain_start;
    if (scene_tex_active) scene_chain_start = PS2_SceneSubmitStart();
#endif
#ifdef PS2_GS_PAGE_AUDIT
    double pa_started = ps2_pa_world_active ? PS2_PANow() : 0.0;
    double pa_mark = pa_started;
#endif
#ifdef PS2_GS_LIGHTMAP_PAGES
    #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
    if (world_lm_page_resident >= 0 &&
        world_lm_upload_preserves_page(destination, destination_width, psm, width, height, bytes))
        world_lm_page_keeps++;
    else {
        if (world_lm_page_resident >= 0) world_lm_page_drops++;
        world_lm_page_resident = -1;
    }
    #else
    /* Legacy page builds invalidate even after unrelated uploads. */
    world_lm_page_resident = -1;
    #endif
#endif
#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
    /* Any upload invalidates the proof, even when it targets another slot. */
    lightmap_stream_pixels = NULL;
#endif
    #if defined(PS2_GS_WORLD_UPLOAD_CHAIN)
    if (world_pair_writes)
    {
        /* REF submits the completed A+D body before the transfer commands.
         * Both referenced buffers stay immutable until the chain wait below. */
        world_pair_dma[0] = (uint64)world_pair_writes | ((uint64)1 << 15) | ((uint64)1 << 60);
        world_pair_dma[1] = GIF_AD;
        DMATAG_REF(q, world_pair_writes + 1,
            (uint32)(unsigned long)world_pair_dma, 0, 0, 0); q++;
        world_chain_joins++; world_chain_qwords += world_pair_writes + 1;
        world_pair_writes = 0;
    }
    #elif defined(PS2_GS_WORLD_PACKET_BATCH)
    /* Attribute pending geometry submission to its draw stage, not transfer. */
    flush_world_pair_packet();
    #endif
	#ifdef PS2_GS_PROFILE
	double transfer_started = PS2_GPTransferBegin();
	#endif
#ifdef PS2_GS_SYNC_PROFILE
	if (gp_active)
	{
		ps2_gp_flags[GP_TRANSFERS]++;
		ps2_gp_flags[GP_TRANSFER_QWORDS] += (bytes + 15) / 16;
	}
#endif
	(void)bytes;

	/*
	 * Let PS2SDK emit the source-chain REF/IMAGE sequence. Besides handling
	 * PSMT8 correctly, this avoids leaving the GIF waiting for image qwords
	 * when a transfer has a different packing ratio from the old RGBA path.
	 */
#ifdef PS2_A305P
	unsigned ap_upload = AP_Now();
#endif
	q = draw_texture_transfer(q, data, width, height, psm,
		destination, destination_width);
	#ifdef PS2_GS_TEXTURE_TRANSFER_TAIL
	q = append_texture_transfer_tail(q, data, bytes);
	#endif
	q = draw_texture_flush(q);
    #ifdef PS2_SCENE_BENCH
    if (scene_tex_active) {
        unsigned ticks = PS2_SceneBenchReadCount() - scene_chain_start.tick;
        ps2_scene_tex_ticks[SCENE_TEX_CHAIN] += ticks - (PS2_SceneSubmitIO() - scene_chain_start.io);
    }
    #endif
    #ifdef PS2_GS_PAGE_AUDIT
    if (ps2_pa_world_active && ps2_pa_page_transfer)
        pa_mark = PS2_PAMark(PA_PAGE_BUILD, pa_mark);
    #endif
#ifdef PS2_SCENE_BENCH
    scene_submit_cache(0);
#else
	ps2_flush_cache(0);
#endif
    #ifdef PS2_GS_PAGE_AUDIT
    if (ps2_pa_world_active && ps2_pa_page_transfer)
        pa_mark = PS2_PAMark(PA_PAGE_CACHE, pa_mark);
    #endif
#ifdef PS2_SCENE_BENCH
    scene_submit_send(texture_upload_packet, q - texture_upload_packet, 1);
    scene_submit_wait();
#else
	dma_channel_send_chain(DMA_CHANNEL_GIF, texture_upload_packet,
		q - texture_upload_packet, 0, 0);
	dma_channel_wait(DMA_CHANNEL_GIF, 0);
#endif
    #ifdef PS2_GS_PAGE_AUDIT
    if (ps2_pa_world_active)
        PS2_PAMark(ps2_pa_page_transfer ? PA_PAGE_DMA : PA_OTHER_UPLOAD,
            ps2_pa_page_transfer ? pa_mark : pa_started);
    #endif
	#ifdef PS2_GS_PROFILE
	PS2_GPTransferEnd(transfer_started);
	#endif
#ifdef PS2_A305P
	ap_row[AP_UPLOAD] += AP_Now() - ap_upload;
#endif
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef upload_image
static void upload_image(uint32 destination, uint32 destination_width,
	uint32 psm, uint16 width, uint16 height, void *data, uint32 bytes)
{
    PS2_WABegin(WA_UPLOAD);
    upload_image_wa_raw(destination, destination_width, psm, width, height, data, bytes);
    PS2_WAEnd();
}
#endif


#ifdef PS2_GS_UPLOAD_AUDIT
static void upload_image_classified(int kind, uint32 destination,
    uint32 destination_width, uint32 psm, uint16 width, uint16 height,
    const void *data, uint32 bytes)
{
    double started = Sys_FloatTime();
    upload_image(destination,destination_width,psm,width,height,(void *)data,bytes);
    upload_audit.calls[kind]++;
    upload_audit.bytes[kind] += bytes;
    upload_audit.ms[kind] += (Sys_FloatTime()-started)*1000.0;
}
/* All unclassified uploads, including models, overlays and water. */
#define upload_image(...) upload_image_classified(3, __VA_ARGS__)
#endif

#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
void PS2_GS_SoftwareDepthSetRequired(int required)
{
	software_depth_required = required != 0;
}

void PS2_GS_SetSoftwareDepth(const short *depth, unsigned int *upload,
	int width, int height)
{
	software_depth_source = depth;
	software_depth_upload = upload;
	software_depth_width = width;
	software_depth_height = height;
}

static int upload_software_depth(void)
{
	int i;
	int pixels;
	if (!software_depth_required || !depth_buffer_ready ||
		!software_depth_source ||
		#ifndef PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16
		!software_depth_upload ||
		#endif
		software_depth_width <= 0 || software_depth_height <= 0 ||
		software_depth_width > (int)frame_width ||
		software_depth_height > (int)(max_y + 1))
		return 0;

	pixels = software_depth_width * software_depth_height;
#ifdef PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16
	/* A134N: Quake already stores the authoritative inverse depth in exactly
	 * the 16-bit scale used below by direct alias vertices. Keep those bits
	 * unchanged so CPU and GS compare the same quantity. */
	upload_image(depth_buffer, frame_width, GS_PSMZ_16,
		software_depth_width, software_depth_height,
		(void *)software_depth_source,
		pixels * sizeof(software_depth_source[0]));
#else
	for (i = 0; i < pixels; ++i)
	{
#ifdef PS2_GS_SOFTWARE_DEPTH_ZERO_PROBE
		/* A1330: a uniform value is independent of PSMZ32 swizzle and must let
		 * every positive direct-alias depth pass GEQUAL. This separates the
		 * transfer/queue path from Software-Z conversion errors. */
		software_depth_upload[i] = 0;
#else
		int software_z = software_depth_source[i];
		unsigned long long scaled;
		if (software_z <= 0)
		{
			software_depth_upload[i] = 0;
			continue;
		}
		/* Quake stores inverse-Z * 32768 in a signed short. The direct GS
		 * mapping uses inverse-Z * 10737418235, so 327680 is the matching
		 * integer conversion factor. Clamp to the positive Z32 range shared
		 * by world_depth() and alias_depth(). */
		scaled = (unsigned long long)software_z * 327680ull;
		software_depth_upload[i] = scaled > 2147483520ull ?
			2147483520u : (uint32)scaled;
#endif
	}
	upload_image(depth_buffer, frame_width, GS_PSMZ_32,
		software_depth_width, software_depth_height,
		software_depth_upload, pixels * sizeof(software_depth_upload[0]));
#endif
	return 1;
}
#endif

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
		GS_SET_TEX0(slot->address >> 6,
            #ifdef PS2_GS_WIDE_TEXTURE_SLOT
            texture_slot_width((int)(slot-texture_cache)) / 64,
            #else
            GS_TEXTURE_SLOT_WIDTH / 64,
            #endif
			GS_PSM_8, texture_log2(slot->width),
			texture_log2(slot->height), 1, 1, texture_clut >> 6,
			GS_PSM_32, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0,
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        texture_clamp_max(slot->width),0,texture_clamp_max(slot->height)
        #else
        slot->width-1,0,slot->height-1
        #endif
        ));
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
	GIF_TAG_AD(gs_dma_buf,
        #ifdef PS2_GS_OVERLAY_ORIGIN_FIX
        10,
        #else
        9,
        #endif
        1, 0, 0, 0);
    #ifdef PS2_GS_OVERLAY_ORIGIN_FIX
    /* Screen-space passes must not inherit the preceding water/world origin. */
    GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
    #endif
	/* Mask every framebuffer bit: this sprite clears only shared Z memory. */
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0xFFFFFFFF));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0));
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
		#ifdef PS2_GS_WORLD_GEQUAL
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
		#else
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 3));
		#endif
	SEND_GS_PACKET(gs_dma_buf);
}

#ifdef PS2_GS_BRUSH_SPAN_CLIP
static void draw_brush_span_fragments(const gs_world_batch_surface_t *surface,
	int lightmap)
{
	static const unsigned char indices[6] = {0, 1, 2, 0, 2, 3};
	int first = 0;
	while (first < surface->span_count)
	{
		int batch_count = surface->span_count - first;
		int fragment;
		if (batch_count > 8)
			batch_count = 8;
		WORLD_BEGIN_PACKET(batch_count * 18);
		for (fragment = 0; fragment < batch_count; ++fragment)
		{
			const gs_brush_span_fragment_t *span =
				&brush_span_fragments[surface->span_first + first + fragment];
			int corner;
			for (corner = 0; corner < 6; ++corner)
			{
				int vertex_index = indices[corner];
				const ps2_gs_screen_vertex_t *vertex =
					&span->vertices[vertex_index];
				WORLD_DATA_AD(st, lightmap ?
					pack_st(vertex->lightmap_s, vertex->lightmap_t) :
					#ifdef PS2_GS_WORLD_SURFACE_ATLAS
					pack_world_base_st(surface, vertex));
					#else
					pack_st(vertex->s, vertex->t));
					#endif
				WORLD_DATA_AD(rgbaq, lightmap ?
					pack_rgbaq(vertex->q) :
					#ifdef PS2_GS_GLQUAKE_DEBUG
					(PS2_GS_WorldDebugMode() == 2 || PS2_GS_WorldDebugMode() == 3) && surface->brush ?
					GS_RGBAQ(255, 32, 32, 128, float_bits(vertex->q)) :
					#endif
					pack_world_base_rgbaq(vertex));
				WORLD_DATA_AD(xyz2,
					GS_XYZ2(vertex->x, vertex->y, world_surface_depth(surface,
						#ifdef PS2_GS_BRUSH_AFFINE_ST
						!lightmap ? span->depth_q[vertex_index] :
						#endif
						vertex->q)));
			}
		}
		WORLD_COMMIT_PACKET();
		first += batch_count;
	}
}
#endif

#ifdef PS2_GS_LIGHTMAP_PAGES
static const ps2_lm_page_rect_t *world_lightmap_page_rect(const gs_world_batch_surface_t *surface)
{
    uintptr_t address = (uintptr_t)surface, base = (uintptr_t)world_batch;
    unsigned index;
    const ps2_lm_page_rect_t *r;
    if (!world_lm_pages_ready || surface->brush || surface->span_count > 0 || address < base ||
        address - base >= (uintptr_t)world_batch_count * sizeof(world_batch[0]) ||
        (address - base) % sizeof(world_batch[0])) return NULL;
    index = (address - base) / sizeof(world_batch[0]);
    r = &world_lm_page_plan.rect[index];
    if (r->pixels != surface->lightmap_staged || !r->pixels ||
        r->width != surface->lightmap_width || r->height != surface->lightmap_height) return NULL;
    return r;
}
static uint64 pack_world_lightmap_st(const gs_world_batch_surface_t *surface,
    const ps2_gs_screen_vertex_t *v)
{
    const ps2_lm_page_rect_t *r = world_lightmap_page_rect(surface);
    if (!r) return pack_st(v->lightmap_s, v->lightmap_t);
    return pack_st((v->lightmap_s * (1 << texture_log2(r->width)) + v->q * r->x) / 128.0f,
        (v->lightmap_t * (1 << texture_log2(r->height)) + v->q * r->y) / 128.0f);
}
#ifdef PS2_GS_LIGHTMAP_PAGES_FAST
/* Local to one geometry call; no cached surface identity survives its return. */
typedef struct { float width, height, x, y; int active; } ps2_lm_page_transform_t;
static ps2_lm_page_transform_t prepare_world_lightmap_transform(const gs_world_batch_surface_t *surface)
{
    ps2_lm_page_transform_t transform = {0};
    const ps2_lm_page_rect_t *r = world_lightmap_page_rect(surface);
    if (r) {
        transform.width = (float)(1 << texture_log2(r->width));
        transform.height = (float)(1 << texture_log2(r->height));
        transform.x = (float)r->x; transform.y = (float)r->y;
        transform.active = 1;
    }
    return transform;
}
static uint64 pack_world_lightmap_st_fast(const ps2_lm_page_transform_t *transform,
    const ps2_gs_screen_vertex_t *v)
{
    if (!transform->active) return pack_st(v->lightmap_s, v->lightmap_t);
    /* Keep A262P arithmetic order, including the final power-of-two divide. */
    return pack_st((v->lightmap_s * transform->width + v->q * transform->x) / 128.0f,
        (v->lightmap_t * transform->height + v->q * transform->y) / 128.0f);
}
#endif

#endif

#ifdef PS2_GS_WORLD_TJUNCTION_MESH
static ps2_gs_screen_vertex_t world_polygon_center(
 const ps2_gs_screen_vertex_t *vertices, int count)
{
 ps2_gs_screen_vertex_t center = {0};
 float sum_x = 0, sum_y = 0, largest = 0;
 int a = 1, b = 2, i, j;
 for (i = 0; i < count; ++i) { sum_x += vertices[i].x; sum_y += vertices[i].y; }
 center.x = (uint16)(sum_x / count + 0.5f);
 center.y = (uint16)(sum_y / count + 0.5f);
 for (i = 1; i < count - 1; ++i) for (j = i + 1; j < count; ++j)
 {
  float dx1 = (float)vertices[i].x - vertices[0].x;
  float dy1 = (float)vertices[i].y - vertices[0].y;
  float dx2 = (float)vertices[j].x - vertices[0].x;
  float dy2 = (float)vertices[j].y - vertices[0].y;
  float area = fabsf(dx1 * dy2 - dx2 * dy1);
  if (area > largest) { largest = area; a = i; b = j; }
 }
 if (largest > 0.001f)
 {
  float dx1 = (float)vertices[a].x - vertices[0].x;
  float dy1 = (float)vertices[a].y - vertices[0].y;
  float dx2 = (float)vertices[b].x - vertices[0].x;
  float dy2 = (float)vertices[b].y - vertices[0].y;
  float determinant = dx1 * dy2 - dx2 * dy1;
  float x = (float)center.x - vertices[0].x;
  float y = (float)center.y - vertices[0].y;
  float wa = (x * dy2 - y * dx2) / determinant;
  float wb = (y * dx1 - x * dy1) / determinant;
  #define GS_CENTER_FIELD(field) center.field = vertices[0].field + \
   wa * (vertices[a].field - vertices[0].field) + \
   wb * (vertices[b].field - vertices[0].field)
  GS_CENTER_FIELD(q); GS_CENTER_FIELD(s); GS_CENTER_FIELD(t);
  GS_CENTER_FIELD(lightmap_s); GS_CENTER_FIELD(lightmap_t);
  #undef GS_CENTER_FIELD
 }
 else center = vertices[0];
 return center;
}
#endif

#ifdef PS2_GS_WORLD_REST_AUDIT
#define draw_world_surface_geometry draw_world_surface_geometry_rest_raw
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#define draw_world_surface_geometry draw_world_surface_geometry_wa_raw
#endif
#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface,
	int lightmap)
#else
static void draw_world_batch_surface(const gs_world_batch_surface_t *surface)
#endif
{
    #ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
    if (lightmap && world_pair_geometry_active &&
        world_pair_geometry_surface == surface && world_pair_geometry_words)
    {
        WORLD_BEGIN_PACKET(world_pair_geometry_words / 2);
        memcpy(WORLD_PACKET_BODY, world_pair_lightmap_ad,
            world_pair_geometry_words * sizeof(uint64));
        WORLD_PACKET_ADVANCE(world_pair_geometry_words);
        WORLD_COMMIT_PACKET();
        return;
    }
    if (!lightmap && world_pair_geometry_active)
    {
        world_pair_geometry_words = 0;
        world_pair_geometry_surface = NULL;
    }
    #endif

#ifdef PS2_GS_LIGHTMAP_PAGES_FAST
    ps2_lm_page_transform_t lm_transform = prepare_world_lightmap_transform(surface);
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
 PS2_WABegin(WA_COVER);
#endif
	int i;
	int triangle_vertex_count = (surface->vertex_count - 2) * 3;
	#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	int center_fan = !surface->brush && surface->span_count == 0;
	ps2_gs_screen_vertex_t center;
	if (center_fan) triangle_vertex_count = surface->vertex_count * 3;
	#endif
	#ifdef PS2_GS_WORLD_COVERAGE_DILATE
	uint16 coverage_x[PS2_GS_WORLD_PROBE_MAX_VERTS];
	uint16 coverage_y[PS2_GS_WORLD_PROBE_MAX_VERTS];
	#ifdef PS2_GS_GLQUAKE_COVERAGE_PLANES
	ps2_gs_screen_vertex_t coverage_vertices[PS2_GS_WORLD_PROBE_MAX_VERTS];
#if !defined(PS2_A320G) || !defined(PS2_GS_GLQUAKE_EXACT_COVERAGE) || defined(PS2_GS_WORLD_SUBPIXEL_GUARD)
	memcpy(coverage_vertices, surface->vertices,
		surface->vertex_count * sizeof(coverage_vertices[0]));
#endif
	#endif
	#ifdef PS2_GS_WORLD_DILATED_DEPTH_PLANE
	float coverage_q[PS2_GS_WORLD_PROBE_MAX_VERTS];
	#endif
	int use_coverage_dilate = !surface->brush;
	#ifdef PS2_GS_GLQUAKE_DEBUG
	/* Compare the same projection with original BSP boundaries. */
	if (PS2_GS_WorldDebugMode() == 4)
		use_coverage_dilate = 0;
	#endif
	#if defined(PS2_GS_GLQUAKE_EXACT_COVERAGE) && !defined(PS2_GS_WORLD_SUBPIXEL_GUARD)
	/* The shared base/lightmap path must not extend a face into a neighbour's
	 * lightmap region. Keep projected XY and its STQ/Z plane together. */
	use_coverage_dilate = 0;
	#endif
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	use_coverage_dilate = use_coverage_dilate && surface->span_count == 0;
	#endif
	for (i = 0; i < surface->vertex_count; ++i)
	{
		coverage_x[i] = surface->vertices[i].x;
		coverage_y[i] = surface->vertices[i].y;
		#ifdef PS2_GS_WORLD_DILATED_DEPTH_PLANE
		coverage_q[i] = surface->vertices[i].q;
		#endif
	}
	if (use_coverage_dilate)
	{
		#ifdef PS2_GS_WORLD_SUBPIXEL_GUARD
		/* One GS subpixel, not the previous one-pixel polygon expansion. */
		const float coverage_guard = 1.0f;
		const float coverage_miter_limit = 2.0f;
		#elif defined(PS2_GS_WORLD_COVERAGE_DILATE_FULL)
		const float coverage_guard = 16.0f;
		const float coverage_miter_limit = 32.0f;
		#else
		const float coverage_guard = 8.0f;
		const float coverage_miter_limit = 16.0f;
		#endif
		float area = 0.0f;
		float side;
		for (i = 0; i < surface->vertex_count; ++i)
		{
			int next = (i + 1) % surface->vertex_count;
			#ifdef PS2_GS_WORLD_SUBPIXEL_GUARD
			/* Translate first to avoid cancellation around the 2048 GS origin. */
			area += ((float)surface->vertices[i].x - surface->vertices[0].x) *
				((float)surface->vertices[next].y - surface->vertices[0].y) -
				((float)surface->vertices[next].x - surface->vertices[0].x) *
				((float)surface->vertices[i].y - surface->vertices[0].y);
			#else
			area += (float)surface->vertices[i].x *
				surface->vertices[next].y -
				(float)surface->vertices[next].x *
				surface->vertices[i].y;
			#endif
		}
		side = area >= 0.0f ? 1.0f : -1.0f;
		for (i = 0; i < surface->vertex_count; ++i)
		{
			int previous = (i + surface->vertex_count - 1) %
				surface->vertex_count;
			int next = (i + 1) % surface->vertex_count;
			float ax = surface->vertices[i].x -
				surface->vertices[previous].x;
			float ay = surface->vertices[i].y -
				surface->vertices[previous].y;
			float bx = surface->vertices[next].x -
				surface->vertices[i].x;
			float by = surface->vertices[next].y -
				surface->vertices[i].y;
			float alen = sqrtf(ax * ax + ay * ay);
			float blen = sqrtf(bx * bx + by * by);
			float n0x, n0y, n1x, n1y, mx, my, denominator;
			float offset_x, offset_y, offset_length;
			int rounded_x, rounded_y;
			if (alen < 0.001f || blen < 0.001f)
				continue;
			/* Positive screen-space winding has its exterior to the right.
			 * Offset both incident edge lines by the bounded 12.4 coverage
			 * guard, then use their miter intersection at this vertex. */
			n0x = side * ay / alen;
			n0y = side * -ax / alen;
			n1x = side * by / blen;
			n1y = side * -bx / blen;
			mx = n0x + n1x;
			my = n0y + n1y;
			denominator = mx * n1x + my * n1y;
			if (denominator < 0.125f)
			{
				mx = n1x;
				my = n1y;
				denominator = 1.0f;
			}
			offset_x = mx * (coverage_guard / denominator);
			offset_y = my * (coverage_guard / denominator);
			offset_length = sqrtf(offset_x * offset_x +
				offset_y * offset_y);
			if (offset_length > coverage_miter_limit)
			{
				offset_x *= coverage_miter_limit / offset_length;
				offset_y *= coverage_miter_limit / offset_length;
			}
			rounded_x = (int)(offset_x >= 0.0f ?
				offset_x + 0.5f : offset_x - 0.5f);
			rounded_y = (int)(offset_y >= 0.0f ?
				offset_y + 0.5f : offset_y - 0.5f);
			coverage_x[i] = (uint16)(surface->vertices[i].x + rounded_x);
			coverage_y[i] = (uint16)(surface->vertices[i].y + rounded_y);
		}
		#ifdef PS2_GS_WORLD_DILATED_DEPTH_PLANE
		/* A146P: coverage dilation changes XY but used to leave inverse-Z at
		 * its old vertex, tilting the GS depth plane in a camera-angle-dependent
		 * way. Recover q(x,y) from the original projected face and evaluate it
		 * at every expanded vertex. BSP faces are planar, so inverse-Z is affine
		 * in screen space. */
		{
			float x0 = (float)surface->vertices[0].x;
			float y0 = (float)surface->vertices[0].y;
			float q0 = surface->vertices[0].q;
			int third = -1;
			for (i = 2; i < surface->vertex_count; ++i)
			{
				float dx1 = (float)surface->vertices[1].x - x0;
				float dy1 = (float)surface->vertices[1].y - y0;
				float dx2 = (float)surface->vertices[i].x - x0;
				float dy2 = (float)surface->vertices[i].y - y0;
				float determinant = dx1 * dy2 - dx2 * dy1;
				if (determinant < -0.001f || determinant > 0.001f)
				{
					third = i;
					break;
				}
			}
			if (third >= 0)
			{
				float dx1 = (float)surface->vertices[1].x - x0;
				float dy1 = (float)surface->vertices[1].y - y0;
				float dx2 = (float)surface->vertices[third].x - x0;
				float dy2 = (float)surface->vertices[third].y - y0;
				float dq1 = surface->vertices[1].q - q0;
				float dq2 = surface->vertices[third].q - q0;
				float determinant = dx1 * dy2 - dx2 * dy1;
				float qx = (dq1 * dy2 - dq2 * dy1) / determinant;
				float qy = (dx1 * dq2 - dx2 * dq1) / determinant;
				for (i = 0; i < surface->vertex_count; ++i)
					coverage_q[i] = q0 +
						((float)coverage_x[i] - x0) * qx +
						((float)coverage_y[i] - y0) * qy;
			}
		}
		#endif
	}
	#endif
	#ifdef PS2_GS_GLQUAKE_COVERAGE_PLANES
	/* S, T, Q and lightmap S/T are affine in projected screen space. Moving
	 * XY while retaining their old values bends both depth and sampling planes.
	 * Re-evaluate all five at the quantized expanded XY, for both passes. */
	if (use_coverage_dilate)
	{
		int second = -1, third = -1, candidate;
		float x0 = surface->vertices[0].x;
		float y0 = surface->vertices[0].y;
		float dx1 = 0, dy1 = 0, dx2 = 0, dy2 = 0, determinant = 0;
		for (candidate = 1; candidate < surface->vertex_count - 1;
			++candidate)
			for (i = candidate + 1; i < surface->vertex_count; ++i)
			{
				float ax = surface->vertices[candidate].x - x0;
				float ay = surface->vertices[candidate].y - y0;
				float bx = surface->vertices[i].x - x0;
				float by = surface->vertices[i].y - y0;
				float area = ax * by - bx * ay;
				/* Clipping can leave almost-collinear leading vertices. Prefer
				 * the widest triangle; subpixel rounding otherwise amplifies the
				 * gradient and corrupts the whole face. */
				if (fabsf(area) > fabsf(determinant) && fabsf(area) > 0.001f)
				{
					dx1 = ax; dy1 = ay; dx2 = bx; dy2 = by;
					determinant = area;
					second = candidate; third = i;
				}
			}
		if (third >= 0)
		{
			for (i = 0; i < surface->vertex_count; ++i)
			{
				/* Original STQ was computed before XY was rounded to 12.4.
				 * Preserve each vertex's value, applying only the dilation delta;
				 * refitting the whole face destroys those original samples. */
				float offset_x = (float)coverage_x[i] - surface->vertices[i].x;
				float offset_y = (float)coverage_y[i] - surface->vertices[i].y;
				#define GS_REPROJECT_FIELD(field) do { \
					float origin = surface->vertices[0].field; \
					float da = surface->vertices[second].field - origin; \
					float db = surface->vertices[third].field - origin; \
					coverage_vertices[i].field = surface->vertices[i].field + \
						offset_x * ((da * dy2 - db * dy1) / determinant) + \
						offset_y * ((dx1 * db - dx2 * da) / determinant); \
				} while (0)
				GS_REPROJECT_FIELD(q);
				GS_REPROJECT_FIELD(s); GS_REPROJECT_FIELD(t);
				GS_REPROJECT_FIELD(lightmap_s); GS_REPROJECT_FIELD(lightmap_t);
				#undef GS_REPROJECT_FIELD
				coverage_vertices[i].x = coverage_x[i];
				coverage_vertices[i].y = coverage_y[i];
			}
		}
		else
		{
			/* A degenerate projected face has no recoverable affine plane. */
			for (i = 0; i < surface->vertex_count; ++i)
			{
				coverage_x[i] = surface->vertices[i].x;
				coverage_y[i] = surface->vertices[i].y;
			}
		}
	}
	#endif
#ifdef PS2_WORLD_STAGE_AUDIT
 PS2_WAEnd();
#endif
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	if (surface->span_count > 0)
	{
		#if defined(PS2_GS_WORLD_SURFACE_ATLAS) && \
			defined(PS2_GS_WORLD_ATLAS_REGION_CLAMP)
		WORLD_BEGIN_PACKET(1);
		WORLD_DATA_AD(clamp_1,
			GS_SET_CLAMP(2, 2, surface->atlas_x,
				surface->atlas_x + surface->atlas_source_width - 1,
				surface->atlas_y,
				surface->atlas_y + surface->atlas_source_height - 1));
		WORLD_COMMIT_PACKET();
		#endif
		draw_brush_span_fragments(surface,
			#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
			lightmap
			#else
			0
			#endif
			);
		#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
		if (!lightmap)
		#endif
		{
		texture_stats.world_drawn++;
		texture_stats.world_triangles += surface->span_count * 2;
		}
		return;
	}
	#endif

	WORLD_BEGIN_PACKET(triangle_vertex_count * 3
		#if defined(PS2_GS_WORLD_SURFACE_ATLAS) && \
			defined(PS2_GS_WORLD_ATLAS_REGION_CLAMP)
		+ 1
		#endif
		);
	#if defined(PS2_GS_WORLD_SURFACE_ATLAS) && \
		defined(PS2_GS_WORLD_ATLAS_REGION_CLAMP)
	/* STQ belongs to one surface-local cache rectangle. Clamp to that exact
	 * rectangle so perspective/subpixel excursions cannot sample an empty
	 * atlas shelf or an unrelated neighbouring face. Keep the state write in
	 * the draw packet to avoid one extra DMA submission per ordinary face. */
	WORLD_DATA_AD(clamp_1,
		GS_SET_CLAMP(2, 2, surface->atlas_x,
			surface->atlas_x + surface->atlas_source_width - 1,
			surface->atlas_y,
			surface->atlas_y + surface->atlas_source_height - 1));
	#endif
	#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	/* A vertex fan drops collinear junctions on its two incident edges.
	 * An interior fan preserves every shared boundary segment. */
	if (center_fan) center = world_polygon_center(
		#ifdef PS2_GS_WORLD_SUBPIXEL_GUARD
		coverage_vertices,
		#else
		surface->vertices,
		#endif
		surface->vertex_count);
#ifdef PS2_A320G
	/* In a paired world fan, the two passes differ only in ST. Write
	 * (center, rim[0]) once, then append each new rim and copy the
	 * shared edge. Close with the original rim[0] in both streams. */
	if (center_fan && !lightmap && world_pair_geometry_active)
	{
		enum { vertex_words = 6, triangle_words = 3 * vertex_words };
		uint64 *const first_base = WORLD_PACKET_BODY + WORLD_PACKET_CUR;
		uint64 *base = first_base;
		uint64 *lm = world_pair_lightmap_ad;
		const ps2_gs_screen_vertex_t *rim = use_coverage_dilate ?
			coverage_vertices : surface->vertices;
		const int count = surface->vertex_count;
		for (i = -1; i <= count; ++i)
		{
			if (i > 1)
			{
				memcpy(base, first_base, vertex_words * sizeof(uint64));
				memcpy(lm, world_pair_lightmap_ad, vertex_words * sizeof(uint64));
				memcpy(base + vertex_words, base - vertex_words, vertex_words * sizeof(uint64));
				memcpy(lm + vertex_words, lm - vertex_words, vertex_words * sizeof(uint64));
				base += 2 * vertex_words;
				lm += 2 * vertex_words;
			}
			if (i == count)
			{
				memcpy(base, first_base + vertex_words, vertex_words * sizeof(uint64));
				memcpy(lm, world_pair_lightmap_ad + vertex_words, vertex_words * sizeof(uint64));
				break;
			}
			const ps2_gs_screen_vertex_t *v = i < 0 ? &center : &rim[i];
			uint64 color = pack_world_base_rgbaq(v);
			uint64 xyz = GS_XYZ2(v->x, v->y, world_surface_depth(surface, v->q));
			base[0] = pack_st(v->s, v->t);
			lm[0] = pack_world_lightmap_st_fast(&lm_transform, v);
			base[1] = lm[1] = st;
			base[2] = lm[2] = color;
			base[3] = lm[3] = rgbaq;
			base[4] = lm[4] = xyz;
			base[5] = lm[5] = xyz2;
			base += vertex_words;
			lm += vertex_words;
		}
		world_pair_geometry_words = count * triangle_words;
		WORLD_PACKET_ADVANCE(world_pair_geometry_words);
	}
	else
#endif
	for (i = center_fan ? 0 : 1;
		i < surface->vertex_count - (center_fan ? 0 : 1); ++i)
	#else
	for (i = 1; i < surface->vertex_count - 1; ++i)
	#endif
	{
		int indices[3] = {0, i, (i + 1) % surface->vertex_count};
		int corner;
		for (corner = 0; corner < 3; ++corner)
		{
            #if defined(PS2_A317W) && !defined(PS2_A320G)
            /* (center, rim[i], rim[i+1]) shares corners 0 and 2 of
             * the preceding triangle. Each vertex is three A+D pairs. */
            if (center_fan && i > 0 && corner < 2 && !lightmap && world_pair_geometry_active)
            {
                const int back = corner ? 12 : 18;
                uint64 *base = WORLD_PACKET_BODY + WORLD_PACKET_CUR;
                uint64 *lm = world_pair_lightmap_ad + world_pair_geometry_words;
                memcpy(base, base - back, 6 * sizeof(uint64));
                memcpy(lm, lm - back, 6 * sizeof(uint64));
                WORLD_PACKET_ADVANCE(6);
                world_pair_geometry_words += 6;
                continue;
            }
            #endif
			const ps2_gs_screen_vertex_t *vertex =
				#ifdef PS2_GS_WORLD_TJUNCTION_MESH
				center_fan && corner == 0 ? &center :
				#endif
				#ifdef PS2_GS_GLQUAKE_COVERAGE_PLANES
				#ifdef PS2_A320G
				!use_coverage_dilate ? &surface->vertices[indices[corner]] :
				#endif
				&coverage_vertices[indices[corner]];
				#else
				&surface->vertices[indices[corner]];
				#endif
			WORLD_DATA_AD(st,
				#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
				lightmap ?
                #ifdef PS2_GS_LIGHTMAP_PAGES_FAST
                pack_world_lightmap_st_fast(&lm_transform, vertex)
                #elif defined(PS2_GS_LIGHTMAP_PAGES)
                pack_world_lightmap_st(surface, vertex)
                #else
                pack_st(vertex->lightmap_s, vertex->lightmap_t)
                #endif
                :
				#endif
				#ifdef PS2_GS_WORLD_SURFACE_ATLAS
				pack_world_base_st(surface, vertex));
				#else
				pack_st(vertex->s, vertex->t));
				#endif
			WORLD_DATA_AD(rgbaq,
				#ifdef PS2_GS_GLQUAKE_DEBUG
				(PS2_GS_WorldDebugMode() == 2 || PS2_GS_WorldDebugMode() == 3) && surface->brush ?
				GS_RGBAQ(255, 32, 32, 128, float_bits(vertex->q)) :
				#endif
				pack_world_base_rgbaq(vertex));
			WORLD_DATA_AD(xyz2,
				GS_XYZ2(
					#ifdef PS2_GS_WORLD_TJUNCTION_MESH
					vertex->x, vertex->y,
					#elif defined(PS2_GS_WORLD_COVERAGE_DILATE)
					coverage_x[indices[corner]],
					coverage_y[indices[corner]],
					#else
					vertex->x, vertex->y,
					#endif
					world_surface_depth(surface,
						#if defined(PS2_GS_WORLD_COVERAGE_DILATE) && \
							defined(PS2_GS_WORLD_DILATED_DEPTH_PLANE)
						coverage_q[indices[corner]]
						#elif defined(PS2_GS_LIFT_DEPTH)
						brush_depth_q(surface, vertex)
						#else
						vertex->q
						#endif
						)));
            #ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
            if (!lightmap && world_pair_geometry_active)
            {
                uint64 *prepared = world_pair_lightmap_ad + world_pair_geometry_words;
                /* Preserve exact emitted RGBAQ/XYZ and register order, replacing
                 * only base ST with the same prepared vertex's lightmap ST. */
                memcpy(prepared, WORLD_PACKET_BODY + WORLD_PACKET_CUR - 6,
                    6 * sizeof(uint64));
                prepared[0] =
                #ifdef PS2_GS_LIGHTMAP_PAGES_FAST
                pack_world_lightmap_st_fast(&lm_transform, vertex)
                #elif defined(PS2_GS_LIGHTMAP_PAGES)
                pack_world_lightmap_st(surface, vertex)
                #else
                pack_st(vertex->lightmap_s, vertex->lightmap_t)
                #endif
                ;
                world_pair_geometry_words += 6;
            }
            #endif

		}
	}
    #ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
    if (!lightmap && world_pair_geometry_active)
        world_pair_geometry_surface = surface;
    #endif

	WORLD_COMMIT_PACKET();
	#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
	if (!lightmap)
	#endif
	{
	texture_stats.world_drawn++;
	texture_stats.world_triangles +=
	#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	center_fan ? surface->vertex_count :
	#endif
	surface->vertex_count - 2;
	}
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef draw_world_surface_geometry
static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface,int lightmap)
{
 PS2_WABegin(WA_GEOMETRY);
 draw_world_surface_geometry_wa_raw(surface,lightmap);
 PS2_WAEnd();
}
#endif

#ifdef PS2_GS_WORLD_REST_AUDIT
#undef draw_world_surface_geometry
static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface, int lightmap)
{
    double children_before = ps2_pa_world_active ? PS2_PAChildTime() : 0.0;
    double started = ps2_pa_world_active ? PS2_PANow() : -1.0;
    draw_world_surface_geometry_rest_raw(surface, lightmap);
    if (started >= 0.0) PS2_PAEndGeometry(started, children_before);
}
#endif

#ifdef PS2_A305P
#define draw_world_surface_geometry(s,l) AP_TIME(AP_GEOM, draw_world_surface_geometry(s,l))
#endif
#if defined(PS2_SCENE_BENCH) && defined(PS2_GS_GLQUAKE_GEOMETRY_FIX)
static void scene_submit_geometry(const gs_world_batch_surface_t *surface, int lightmap)
{
    ps2_scene_submit_scope_t start = PS2_SceneSubmitStart();
    draw_world_surface_geometry(surface, lightmap);
    PS2_SceneSubmitEnd(SCENE_SUBMIT_GEOM, start);
}
#define draw_world_surface_geometry scene_submit_geometry
#endif

#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
static void draw_world_batch_surface(const gs_world_batch_surface_t *surface)
{
	draw_world_surface_geometry(surface, 0);
}
#endif

#ifdef PS2_GS_BRUSH_OCCLUSION_PREFILL
static void draw_brush_occlusion_prefill(
	const gs_world_batch_surface_t *surface)
{
	int i;
	int triangle_vertex_count;
	if (!surface || !surface->brush || surface->span_count <= 0 ||
		surface->vertex_count < 3)
		return;
	triangle_vertex_count = (surface->vertex_count - 2) * 3;
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, triangle_vertex_count + 1, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_TRI, 0, 0, 0, 0, 0, 0, 0, 0));
	for (i = 1; i < surface->vertex_count - 1; ++i)
	{
		int indices[3] = {0, i, i + 1};
		int corner;
		for (corner = 0; corner < 3; ++corner)
		{
			const ps2_gs_screen_vertex_t *vertex =
				&surface->vertices[indices[corner]];
			GIF_DATA_AD(gs_dma_buf, xyz2,
				GS_XYZ2(vertex->x, vertex->y,
					world_surface_depth(surface, vertex->q)));
		}
	}
	SEND_GS_PACKET(gs_dma_buf);
}
#endif

#if defined(PS2_GS_LIGHTMAP_PROBE) || defined(PS2_GS_LIGHTMAP_BATCH) || \
	defined(PS2_GS_LIGHTMAP_CACHE)
static float world_batch_surface_area(const gs_world_batch_surface_t *surface)
{
	float area = 0.0f;
	int i;
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	if (surface->span_count > 0)
	{
		for (i = 0; i < surface->span_count; ++i)
		{
			const gs_brush_span_fragment_t *span =
				&brush_span_fragments[surface->span_first + i];
			area += (span->vertices[1].x - span->vertices[0].x) / 16.0f;
		}
		return area;
	}
	#endif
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

#ifdef PS2_WORLD_STAGE_AUDIT
#define build_lightmap_probe build_lightmap_probe_wa_raw
#endif
static void build_lightmap_probe(const gs_world_batch_surface_t *surface)
{
	int size = surface->lightmap_width * surface->lightmap_height;
	int i;
	#ifdef PS2_GS_GLQUAKE_LIGHTING
	if (PS2_GS_WorldFullbright())
	{
		memset(lightmap_rgba, 0, size * sizeof(lightmap_rgba[0]));
		return;
	}
	#endif
	#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
	if (surface->lightmap_dynamic && surface->lightmap_surface)
	{
		memset(dynamic_lightmap, 0, size * sizeof(dynamic_lightmap[0]));
		R_AddDynamicSurfaceLights(surface->lightmap_surface,
			dynamic_lightmap);
	}
	#endif
#if defined(PS2_A321R) && defined(PS2_GS_GLQUAKE_LIGHTING)
    /* Most BSP lightmaps have a single style and no dynamic light.
     * Hoist the invariant style, scale and ambient out of the texel loop. */
    if (!surface->lightmap_dynamic && surface->lightmap_samples &&
        surface->lightmap_styles[0] != 255 && surface->lightmap_styles[1] == 255)
    {
        const int ambient = surface->ambient_light << 8;
        const int scale = surface->lightmap_scales[0];
        const unsigned char *samples = surface->lightmap_samples;
        for (i = 0; i < size; ++i)
        {
            int brightness = (ambient + samples[i] * scale) >> 7;
            if (brightness > 255) brightness = 255;
            if (brightness < 0) brightness = 0;
            lightmap_rgba[i] = (uint32)(((255 - brightness) * 128 / 255) << 24);
        }
        return;
    }
#endif
	for (i = 0; i < size; ++i)
	{
		#ifdef PS2_GS_GLQUAKE_LIGHTING
		int brightness = surface->ambient_light << 8;
		#else
		int brightness = surface->ambient_light;
		#endif
		int map;
		if (surface->lightmap_samples)
			for (map = 0;
				map < 4 && surface->lightmap_styles[map] != 255; ++map)
				brightness += surface->lightmap_samples[map * size + i] *
					#ifdef PS2_GS_GLQUAKE_LIGHTING
					surface->lightmap_scales[map];
					#else
					surface->lightmap_scales[map] >> 8;
					#endif
		#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
		if (surface->lightmap_dynamic && surface->lightmap_surface)
			brightness += dynamic_lightmap[i]
				#ifndef PS2_GS_GLQUAKE_LIGHTING
				>> 8
				#endif
				;
		#endif
		#ifdef PS2_GS_GLQUAKE_LIGHTING
		/* GLQuake shifts the accumulated 8.8 light by seven, not eight.
		 * Clamp only after all styles and dynamic light have been combined. */
		brightness >>= 7;
		#endif
		if (brightness > 255)
			brightness = 255;
		if (brightness < 0)
			brightness = 0;
		lightmap_rgba[i] =
			(uint32)(((255 - brightness) * 128 / 255) << 24);
	}
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef build_lightmap_probe
static void build_lightmap_probe(const gs_world_batch_surface_t *surface)
{
    PS2_WABegin(WA_LIGHT);
    build_lightmap_probe_wa_raw(surface);
    PS2_WAEnd();
}
#endif


#ifdef PS2_GS_UPLOAD_AUDIT
static void build_lightmap_audited(const gs_world_batch_surface_t *surface)
{
    double started = Sys_FloatTime();
    build_lightmap_probe(surface);
    upload_audit.light_builds++;
    upload_audit.light_ms += (Sys_FloatTime()-started)*1000.0;
}
#define build_lightmap_probe(surface) build_lightmap_audited(surface)
#endif

static int lightmap_surface_eligible(
	const gs_world_batch_surface_t *surface)
{
	return (surface->lightmap_samples || surface->lightmap_surface) &&
		surface->lightmap_width > 0 &&
		surface->lightmap_height > 0 && surface->lightmap_width <= 32 &&
		surface->lightmap_height <= 32 &&
		(!surface->lightmap_dynamic
		#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
		 || surface->lightmap_surface
		#endif
		);
}

static const void *lightmap_surface_key(
	const gs_world_batch_surface_t *surface)
{
	/* A NULL BSP lightofs is a valid ambient-only surface in Quake. Use its
	 * stable msurface identity as the cache key; NULL remains reserved for an
	 * unused cache slot. */
	return surface->lightmap_samples ?
		(const void *)surface->lightmap_samples :
		(const void *)surface->lightmap_surface;
}

#ifdef PS2_GS_LIGHTMAP_CACHE
static uint32 lightmap_cache_touch(
	const gs_world_batch_surface_t *surface)
{
	const void *key = lightmap_surface_key(surface);
	const uint32 *upload_pixels = surface->lightmap_staged;
	int candidate = -1;
	int i;

	if (!lightmap_cache_ready || !key)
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
		if (slot->key == key)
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
	/* Atomic preflight owns the future colour payload. Keep the legacy build as
	 * a fallback for diagnostic configurations that do not run that preflight. */
	if (!upload_pixels)
	{
		build_lightmap_probe(surface);
		upload_pixels = lightmap_rgba;
	}
	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(1,
 #else
 upload_image(
 #endif
 lightmap_cache[candidate].address, 64, GS_PSM_32,
		surface->lightmap_width, surface->lightmap_height,
		upload_pixels,
		surface->lightmap_width * surface->lightmap_height *
			sizeof(lightmap_rgba[0]));
	lightmap_cache[candidate].key = key;
	lightmap_cache[candidate].last_used = lightmap_use_serial;
	lightmap_cache[candidate].width = surface->lightmap_width;
	lightmap_cache[candidate].height = surface->lightmap_height;
	memcpy(lightmap_cache[candidate].scales, surface->lightmap_scales,
		sizeof(lightmap_cache[candidate].scales));
	lightmap_cache[candidate].ambient_light = surface->ambient_light;
	lightmap_cache_frame_uploads++;
	if (surface->lightmap_staged)
	{
		texture_stats.world_upload_lightmap_uploads++;
		texture_stats.world_upload_lightmap_texels +=
			surface->lightmap_width * surface->lightmap_height;
	}
	texture_stats.lightmap_cache_hits = lightmap_cache_frame_hits;
	texture_stats.lightmap_cache_uploads = lightmap_cache_frame_uploads;
	texture_stats.lightmap_cache_slots = lightmap_cache_slot_count;
	return lightmap_cache[candidate].address;
}
#endif

#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
static void upload_lightmap_stream(uint32 address, int width, int height,
    const uint32 *pixels)
{
    unsigned bytes = width * height * sizeof(*pixels);
    lightmap_stream_attempts++;
#ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
    PS2_LMAuditObserve(width, height, pixels);
#endif
    if (world_batch_packet_active && lightmap_stream_pixels &&
        lightmap_stream_address == address && lightmap_stream_width == width &&
        lightmap_stream_height == height &&
        memcmp(lightmap_stream_pixels, pixels, bytes) == 0)
    {
        lightmap_stream_reuses++;
        return;
    }
    upload_image(address, 64, GS_PSM_32, width, height, (void *)pixels, bytes);
    if (world_batch_packet_active)
    {
        lightmap_stream_pixels = pixels;
        lightmap_stream_address = address;
        lightmap_stream_width = width;
        lightmap_stream_height = height;
    }
}
#endif

#ifdef PS2_GS_WORLD_MATERIAL_AUDIT
#define draw_lightmap_surface draw_lightmap_surface_material_raw
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#define draw_lightmap_surface draw_lightmap_surface_wa_raw
#endif
static void draw_lightmap_surface(
	const gs_world_batch_surface_t *surface)
{
	uint32 texture_address;
	int i;
	int triangle_vertex_count;
    #ifdef PS2_GS_LIGHTMAP_PAGES
    const ps2_lm_page_rect_t *page_rect = world_lightmap_page_rect(surface);
    #endif

	#ifdef PS2_GS_LIGHTMAP_CACHE
	#ifdef PS2_GS_LIGHTMAP_DRAW_STREAM
	/* A70S bypasses final-draw LRU identity entirely. Atomic preflight and
	 * residency have already validated every aligned staged payload, so upload
	 * that exact payload to one fixed slot immediately before its geometry. */
	if (!lightmap_cache_ready || lightmap_cache_slot_count <= 0 ||
		!surface->lightmap_staged)
		return;
	texture_address = lightmap_cache[0].address;
    #ifdef PS2_GS_LIGHTMAP_PAGES
    if (page_rect) {
        if (world_lm_page_resident != page_rect->page) {
            #ifdef PS2_GS_PAGE_AUDIT
            double fill_started = PS2_PANow();
            #endif
            #ifdef PS2_SCENE_BENCH
            ps2_scene_submit_scope_t fill = PS2_SceneSubmitStart();
            #endif
            PS2_LMPagesFill(&world_lm_page_plan, page_rect->page, world_lm_page_pixels);
            #ifdef PS2_SCENE_BENCH
            PS2_SceneSubmitEnd(SCENE_SUBMIT_FILL, fill);
            #endif
            #ifdef PS2_GS_PAGE_AUDIT
            PS2_PAMark(PA_FILL, fill_started);
            ps2_pa_page_transfer = 1;
            #endif
            upload_image(texture_address, 128, GS_PSM_32, 128, 128, world_lm_page_pixels, sizeof(world_lm_page_pixels));
            #ifdef PS2_GS_PAGE_AUDIT
            ps2_pa_page_transfer = 0;
            #endif
            world_lm_page_resident = page_rect->page;
            world_lm_page_uploads++;
        }
        world_lm_page_draws++;
    } else {
        world_lm_page_fallbacks++;
        upload_lightmap_stream(texture_address, surface->lightmap_width,
            surface->lightmap_height, surface->lightmap_staged);
    }
    #elif defined(PS2_GS_LIGHTMAP_STREAM_REUSE)
    upload_lightmap_stream(texture_address, surface->lightmap_width,
        surface->lightmap_height, surface->lightmap_staged);
    #else
	#ifdef PS2_GS_UPLOAD_AUDIT
    upload_image_classified(4,
    #else
    upload_image(
    #endif
    texture_address, 64, GS_PSM_32,
		surface->lightmap_width, surface->lightmap_height,
		(void *)surface->lightmap_staged,
		surface->lightmap_width * surface->lightmap_height *
			sizeof(surface->lightmap_staged[0]));
    #endif
	#else
	texture_address = lightmap_cache_touch(surface);
	if (!texture_address)
		return;
	#endif
	#else
	build_lightmap_probe(surface);
	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(1,
 #else
 upload_image(
 #endif
 lightmap_probe_texture, 64, GS_PSM_32,
		surface->lightmap_width, surface->lightmap_height,
		lightmap_rgba,
		surface->lightmap_width * surface->lightmap_height *
			sizeof(lightmap_rgba[0]));
	texture_address = lightmap_probe_texture;
	#endif

	#ifdef PS2_GS_GLQUAKE_GEOMETRY_FIX
	/* Base and lighting must replay identical XY/Z. The inherited base pass
	 * dilates coverage; drawing undilated lightmap vertices changes the Z plane
	 * and lets unrelated faces darken the visible layer. Share its rasterizer. */
	#ifdef PS2_SCENE_BENCH
	ps2_scene_submit_scope_t state = PS2_SceneSubmitStart();
	#endif
	WORLD_BEGIN_PACKET(9);
	WORLD_DATA_AD(zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
	WORLD_DATA_AD(test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
	WORLD_DATA_AD(alpha_1, GS_ALPHA(0, 1, 0, 1, 0));
	WORLD_DATA_AD(texflush, GS_SET_TEXFLUSH(0));
	WORLD_DATA_AD(tex1_1, GS_SET_TEX1(1, 0, 1, 1, 0, 0, 0));
	WORLD_DATA_AD(tex0_1,
		GS_SET_TEX0(texture_address >> 6,
            #ifdef PS2_GS_LIGHTMAP_PAGES
            page_rect ? 2 : 1,
            #else
            1,
            #endif
            GS_PSM_32,
            #ifdef PS2_GS_LIGHTMAP_PAGES
            page_rect ? 7 : texture_log2(surface->lightmap_width),
            page_rect ? 7 : texture_log2(surface->lightmap_height),
            #else
			texture_log2(surface->lightmap_width),
			texture_log2(surface->lightmap_height),
            #endif
            1, 1, 0, 0, 0, 0, 1));
	WORLD_DATA_AD(clamp_1,
        #ifdef PS2_GS_LIGHTMAP_PAGES
        /* Each packed rectangle has a replicated one-texel border for
         * bilinear filtering. Region clamp can black out an entire face
         * as its rectangle moves between page rows on E1M1. */
        #ifdef PS2_A316L
        page_rect ? GS_SET_CLAMP(1, 1, 0, 0, 0, 0) :
        #else
        page_rect ? GS_SET_CLAMP(2, 2, page_rect->x, page_rect->x + page_rect->width - 1,
            page_rect->y, page_rect->y + page_rect->height - 1) :
        #endif
        #endif
		GS_SET_CLAMP(2, 2, 0, surface->lightmap_width - 1,
			0, surface->lightmap_height - 1));
	WORLD_DATA_AD(prim, GS_PRIM(PRIM_TRI, 0, 1, 0, 1, 0, 0, 0, 0));
	WORLD_DATA_AD(rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	WORLD_COMMIT_PACKET();
	#ifdef PS2_SCENE_BENCH
	PS2_SceneSubmitEnd(SCENE_SUBMIT_STATE, state);
	#endif
	draw_world_surface_geometry(surface, 1);
	world_colour_frame_lightmaps++;
	#else
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	if (surface->span_count > 0)
	{
		WORLD_BEGIN_PACKET(9);
		WORLD_DATA_AD(zbuf_1,
			GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
		WORLD_DATA_AD(test_1,
			GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
		WORLD_DATA_AD(alpha_1, GS_ALPHA(0, 1, 0, 1, 0));
		WORLD_DATA_AD(texflush, GS_SET_TEXFLUSH(0));
		WORLD_DATA_AD(tex1_1, GS_SET_TEX1(1, 0,
			#ifdef PS2_GS_LIGHTMAP_LINEAR
			1, 1,
			#else
			0, 0,
			#endif
			0, 0, 0));
		WORLD_DATA_AD(tex0_1,
			GS_SET_TEX0(texture_address >> 6, 1, GS_PSM_32,
				texture_log2(surface->lightmap_width),
				texture_log2(surface->lightmap_height), 1, 1,
				0, 0, 0, 0, 1));
		WORLD_DATA_AD(clamp_1,
			GS_SET_CLAMP(1, 1, 0, surface->lightmap_width - 1,
				0, surface->lightmap_height - 1));
		WORLD_DATA_AD(prim,
			GS_PRIM(PRIM_TRI, 0, 1, 0, 1, 0, 0, 0, 0));
		WORLD_DATA_AD(rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
		WORLD_COMMIT_PACKET();
		draw_brush_span_fragments(surface, 1);
		#ifdef PS2_GS_GLQUAKE_WORLD
		world_colour_frame_lightmaps++;
		#endif
		return;
	}
	#endif

	triangle_vertex_count = (surface->vertex_count - 2) * 3;
	WORLD_BEGIN_PACKET(9 + triangle_vertex_count * 3);
	WORLD_DATA_AD(zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
	WORLD_DATA_AD(test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
	WORLD_DATA_AD(alpha_1, GS_ALPHA(0, 1, 0, 1, 0));
	WORLD_DATA_AD(texflush, GS_SET_TEXFLUSH(0));
	WORLD_DATA_AD(tex1_1, GS_SET_TEX1(1, 0,
		#ifdef PS2_GS_LIGHTMAP_LINEAR
		1, 1,
		#else
		0, 0,
		#endif
		0, 0, 0));
	WORLD_DATA_AD(tex0_1,
		GS_SET_TEX0(texture_address >> 6, 1, GS_PSM_32,
			texture_log2(surface->lightmap_width),
			texture_log2(surface->lightmap_height), 1, 1,
			0, 0, 0, 0, 1));
	WORLD_DATA_AD(clamp_1,
		GS_SET_CLAMP(1, 1, 0, surface->lightmap_width - 1,
			0, surface->lightmap_height - 1));
	WORLD_DATA_AD(prim,
		GS_PRIM(PRIM_TRI, 0, 1, 0, 1, 0, 0, 0, 0));
	WORLD_DATA_AD(rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	for (i = 1; i < surface->vertex_count - 1; ++i)
	{
		int indices[3] = {0, i, i + 1};
		int corner;
		for (corner = 0; corner < 3; ++corner)
		{
			const ps2_gs_screen_vertex_t *vertex =
				&surface->vertices[indices[corner]];
			WORLD_DATA_AD(st,
				pack_st(vertex->lightmap_s, vertex->lightmap_t));
			WORLD_DATA_AD(rgbaq, pack_rgbaq(vertex->q));
			WORLD_DATA_AD(xyz2,
				GS_XYZ2(vertex->x, vertex->y,
					world_depth(vertex->q)));
		}
	}
	WORLD_COMMIT_PACKET();
	#ifdef PS2_GS_WORLD_COLOR_COMPARE
	world_colour_frame_lightmaps++;
	#endif
	#endif /* PS2_GS_GLQUAKE_GEOMETRY_FIX */
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef draw_lightmap_surface
static void draw_lightmap_surface(
	const gs_world_batch_surface_t *surface)
{
    PS2_WABegin(WA_MATERIAL);
    draw_lightmap_surface_wa_raw(surface);
    PS2_WAEnd();
}
#endif
#ifdef PS2_GS_WORLD_MATERIAL_AUDIT
#undef draw_lightmap_surface
static void draw_lightmap_surface(const gs_world_batch_surface_t *surface)
{
    double children = ps2_pa_world_active ? PS2_PAWorkChildren() : 0.0;
    double started = ps2_pa_world_active ? PS2_PANow() : -1.0;
    draw_lightmap_surface_material_raw(surface);
    if (started >= 0.0) PS2_PAEndScope(PA_LIGHT_MATERIAL, started, children);
}
#endif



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
			#ifdef PS2_GS_BRUSH_BASE_ONLY
			/* A62B isolates brush base sampling from the separate GS
			 * lightmap blend. Ordinary BSP lightmaps remain unchanged. */
			if (world_batch[i].brush)
				continue;
			#endif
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

#ifdef PS2_GS_DIRECT_DYNAMIC_LIGHTS
static void draw_direct_dynamic_lights(void)
{
	int surface_index;
	if (!lightmap_cache_ready || lightmap_cache_slot_count <= 0)
		return;
	for (surface_index = 0; surface_index < world_batch_count; ++surface_index)
	{
		gs_world_batch_surface_t *surface = &world_batch[surface_index];
		int size;
		int texel;
		int triangle_vertex_count;
		if (!surface->lightmap_dynamic || !surface->lightmap_surface ||
			surface->lightmap_width <= 0 || surface->lightmap_width > 32 ||
			surface->lightmap_height <= 0 || surface->lightmap_height > 32)
			continue;
		size = surface->lightmap_width * surface->lightmap_height;
		memset(dynamic_lightmap, 0, size * sizeof(dynamic_lightmap[0]));
		R_AddDynamicSurfaceLights(surface->lightmap_surface, dynamic_lightmap);
		for (texel = 0; texel < size; ++texel)
		{
			uint32 brightness = dynamic_lightmap[texel] >> 8;
			if (brightness > 255)
				brightness = 255;
			lightmap_rgba[texel] = 0x80000000u | brightness |
				(brightness << 8) | (brightness << 16);
		}
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(1,
 #else
 upload_image(
 #endif
 lightmap_cache[0].address, 64, GS_PSM_32,
			surface->lightmap_width, surface->lightmap_height,
			lightmap_rgba, size * sizeof(lightmap_rgba[0]));

		triangle_vertex_count = (surface->vertex_count - 2) * 3;
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 9 + triangle_vertex_count * 3, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, zbuf_1,
			GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
		GIF_DATA_AD(gs_dma_buf, test_1,
			GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
		GIF_DATA_AD(gs_dma_buf, alpha_1, GS_ALPHA(0, 2, 2, 1, 128));
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 1, 1, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(lightmap_cache[0].address >> 6, 1, GS_PSM_32,
				texture_log2(surface->lightmap_width),
				texture_log2(surface->lightmap_height), 1, 1,
				0, 0, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(1, 1, 0, surface->lightmap_width - 1,
				0, surface->lightmap_height - 1));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 0, 1, 0, 1, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
		for (texel = 1; texel < surface->vertex_count - 1; ++texel)
		{
			int indices[3] = {0, texel, texel + 1};
			int corner;
			for (corner = 0; corner < 3; ++corner)
			{
				const ps2_gs_screen_vertex_t *vertex =
					&surface->vertices[indices[corner]];
				GIF_DATA_AD(gs_dma_buf, st,
					pack_st(vertex->lightmap_s, vertex->lightmap_t));
				GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(vertex->q));
				GIF_DATA_AD(gs_dma_buf, xyz2,
					GS_XYZ2(vertex->x, vertex->y, world_depth(vertex->q)));
			}
		}
		SEND_GS_PACKET(gs_dma_buf);
	}
}
#endif
#endif

#ifdef PS2_GS_GLQUAKE_PAIRED_PASSES
#ifdef PS2_GS_WORLD_MATERIAL_AUDIT
#define set_world_base_material set_world_base_material_material_raw
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#define set_world_base_material set_world_base_material_wa_raw
#endif
static void set_world_base_material(const gs_world_batch_surface_t *group,
	const gs_texture_slot_t *slot)
{
	/* The preceding lightmap masked Z writes and changed TEX0/CLAMP/PRIM.
	 * Restore every affected base state. Equal-depth surfaces overwrite their
	 * own base colour before lighting, instead of multiplying an earlier map. */
	WORLD_BEGIN_PACKET(8);
	WORLD_DATA_AD(zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0));
	WORLD_DATA_AD(test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
	WORLD_DATA_AD(texflush, GS_SET_TEXFLUSH(0));
	WORLD_DATA_AD(texclut, GS_SET_TEXCLUT(1, 0, 0));
	WORLD_DATA_AD(tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	WORLD_DATA_AD(tex0_1,
		GS_SET_TEX0(slot->address >> 6,
            #ifdef PS2_GS_WIDE_TEXTURE_SLOT
            texture_slot_width((int)(slot-texture_cache)) / 64,
            #else
            GS_TEXTURE_SLOT_WIDTH / 64,
            #endif
			GS_PSM_8, texture_log2(group->texture_width),
			texture_log2(group->texture_height), 1, 1,
			texture_clut >> 6, GS_PSM_32, 0, 0, 1));
	WORLD_DATA_AD(clamp_1, group->brush ?
		GS_SET_CLAMP(1, 1, 0,
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        texture_clamp_max(group->texture_width),0,texture_clamp_max(group->texture_height)
        #else
        group->texture_width-1,0,group->texture_height-1
        #endif
        ) : GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
	WORLD_DATA_AD(prim, GS_PRIM(PRIM_TRI, 0,
		#ifdef PS2_GS_GLQUAKE_DEBUG
		(PS2_GS_WorldDebugMode() != 2 && PS2_GS_WorldDebugMode() != 3),
		#else
		1,
		#endif
		0, 0, 0, 0, 0, 0));
	WORLD_COMMIT_PACKET();
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef set_world_base_material
static void set_world_base_material(const gs_world_batch_surface_t *group,
	const gs_texture_slot_t *slot)
{
    PS2_WABegin(WA_MATERIAL);
    set_world_base_material_wa_raw(group, slot);
    PS2_WAEnd();
}
#endif
#ifdef PS2_GS_WORLD_MATERIAL_AUDIT
#undef set_world_base_material
static void set_world_base_material(const gs_world_batch_surface_t *group, const gs_texture_slot_t *slot)
{
    double children = ps2_pa_world_active ? PS2_PAWorkChildren() : 0.0;
    double started = ps2_pa_world_active ? PS2_PANow() : -1.0;
    set_world_base_material_material_raw(group, slot);
    if (started >= 0.0) PS2_PAEndScope(PA_BASE_MATERIAL, started, children);
}
#endif



static void draw_world_surface_pair(const gs_world_batch_surface_t *surface,
	const gs_world_batch_surface_t *group, const gs_texture_slot_t *slot,
	int draw_colour)
{
    #ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
    world_pair_geometry_active = 1;
    world_pair_geometry_words = 0;
    world_pair_geometry_surface = NULL;
    #endif
    #ifdef PS2_GS_WORLD_PACKET_BATCH
    #ifdef PS2_GS_WORLD_BATCH_PACKETS
    /* Span/brush helpers can submit scratch directly: isolate their pair. */
    if (surface->brush || surface->span_count) flush_world_pair_packet();
    #endif
    world_pair_active = 1;
    #endif
    #ifdef PS2_SCENE_BENCH
    ps2_scene_submit_scope_t state = PS2_SceneSubmitStart();
    #endif
	set_world_base_material(group, slot);
    #ifdef PS2_SCENE_BENCH
    PS2_SceneSubmitEnd(SCENE_SUBMIT_STATE, state);
    #endif
	draw_world_batch_surface(surface);
	if (draw_colour && !surface->brush && lightmap_surface_eligible(surface)
#ifdef PS2_SCENE_BENCH
        && !PS2_SceneBenchSkipLightmaps()
#endif
        )
		draw_lightmap_surface(surface);
    #ifdef PS2_GS_WORLD_PACKET_BATCH
    #ifdef PS2_GS_WORLD_BATCH_PACKETS
    if (!world_batch_packet_active || surface->brush || surface->span_count)
    #endif
    flush_world_pair_packet();
    world_pair_active = 0;
    #endif
    #ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
    world_pair_geometry_active = 0;
    world_pair_geometry_words = 0;
    world_pair_geometry_surface = NULL;
    #endif

}
#endif

#ifdef PS2_GS_NATIVE_SKY
static void draw_native_sky(void)
{
 int first=0,i,corner;
 if(!sky_frame_prepared||!sky_triangle_count)return;
 BEGIN_GS_PACKET(gs_dma_buf);
 GIF_TAG_AD(gs_dma_buf,10,1,0,0,0);
 GIF_DATA_AD(gs_dma_buf,frame_1,GS_FRAME(frame_buffer[draw_buffer]>>11,frame_width/64,frame_psm,0));
 GIF_DATA_AD(gs_dma_buf,xyoffset_1,GS_XYOFFSET(2048<<4,2048<<4));
 GIF_DATA_AD(gs_dma_buf,zbuf_1,GS_SET_ZBUF(depth_buffer>>11,GS_WORLD_DEPTH_PSM,0));
 GIF_DATA_AD(gs_dma_buf,test_1,GS_SET_TEST(0,0,0,0,0,0,1,2));
 GIF_DATA_AD(gs_dma_buf,texflush,GS_SET_TEXFLUSH(0));
 GIF_DATA_AD(gs_dma_buf,texclut,GS_SET_TEXCLUT(1,0,0));
 GIF_DATA_AD(gs_dma_buf,tex1_1,GS_SET_TEX1(1,0,0,0,0,0,0));
 GIF_DATA_AD(gs_dma_buf,tex0_1,GS_SET_TEX0(sky_texture>>6,2,GS_PSM_8,7,7,1,1,texture_clut>>6,GS_PSM_32,0,0,1));
 GIF_DATA_AD(gs_dma_buf,clamp_1,GS_SET_CLAMP(0,0,0,127,0,127));
 GIF_DATA_AD(gs_dma_buf,prim,GS_PRIM(PRIM_TRI,0,1,0,0,0,0,0,0));
 SEND_GS_PACKET(gs_dma_buf);
 while(first<sky_triangle_count){
  int n=sky_triangle_count-first;if(n>24)n=24;
  BEGIN_GS_PACKET(gs_dma_buf);GIF_TAG_AD(gs_dma_buf,n*9,1,0,0,0);
  for(i=0;i<n;i++)for(corner=0;corner<3;corner++){
   const ps2_sky_vertex_t *v=&sky_triangles[first+i][corner];
   GIF_DATA_AD(gs_dma_buf,st,pack_st(v->s,v->t));
   GIF_DATA_AD(gs_dma_buf,rgbaq,GS_RGBAQ(128,128,128,128,float_bits(1.0f)));
   GIF_DATA_AD(gs_dma_buf,xyz2,GS_XYZ2((unsigned short)((v->x+2048)*16+0.5f),
    (unsigned short)((v->y+2048)*16+0.5f),world_depth(v->q)));
  }
  SEND_GS_PACKET(gs_dma_buf);first+=n;
 }
}
#endif

#ifdef PS2_GS_LIGHTMAP_PAGES
static void prepare_world_lightmap_pages(void)
{
    int root, i;
    #ifndef PS2_A317W
    int previous;
    #endif
    world_lm_pages_ready = 0; world_lm_page_resident = -1;
    if (!PS2_LMPagesBegin(&world_lm_page_plan, world_batch_count)) return;
    #ifdef PS2_A317W
    /* Match submission order exactly, including interleaved keys. */
    for (int g = 0; g < world_group_count; ++g) {
        root = world_group_roots[g];
        for (i = root; i >= 0; i = world_group_next[i]) {
    #else
    for (root = 0; root < world_batch_count; ++root) {
        for (previous = 0; previous < root; ++previous)
            if (world_batch[previous].key == world_batch[root].key) break;
        if (previous < root) continue;
        for (i = root; i < world_batch_count; ++i) {
    #endif
            const gs_world_batch_surface_t *surface = &world_batch[i];
            if (surface->key != world_batch[root].key || surface->brush || surface->span_count > 0 ||
                !lightmap_surface_eligible(surface)) continue;
            if (!PS2_LMPagesAdd(&world_lm_page_plan, i, surface->lightmap_width,
                surface->lightmap_height, surface->lightmap_staged)) return;
        }
    }
    world_lm_pages_ready = 1;
}
#endif

#ifdef PS2_GS_PAGE_AUDIT
#define draw_world_batch draw_world_batch_pa_raw
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#define draw_world_batch draw_world_batch_wa_raw
#endif
static void draw_world_batch(void)
{
	#ifndef PS2_GS_WORLD_SURFACE_ATLAS
	int group_index;
    #ifdef PS2_GS_WORLD_GROUP_INDEX
    int group_cursor;
    #endif
	#endif
	#ifdef PS2_GS_WORLD_COLOR_COMPARE
	int draw_colour = texture_stats.world_frame_ready &&
		texture_stats.world_frame_reason == 0 &&
		texture_stats.world_preflight_reason == 0;
	world_colour_last_active = 0;
	world_colour_last_surfaces = 0;
	world_colour_last_surfaces_expected = 0;
	world_colour_last_lightmaps = 0;
	world_colour_last_lightmaps_expected = 0;
	world_colour_frame_lightmaps = 0;
	#endif

	if (!depth_buffer_ready || world_batch_count <= 0 ||
		texture_stats.world_depth_queued <= 0)
		return;

    #ifdef PS2_A317W
    index_world_groups();
    #endif
    #ifdef PS2_GS_LIGHTMAP_PAGES
    if (draw_colour) {
        #ifdef PS2_GS_PAGE_AUDIT
        double plan_started = PS2_PANow();
        #endif
        #ifdef PS2_SCENE_BENCH
        ps2_scene_submit_scope_t plan = PS2_SceneSubmitStart();
        #endif
        #ifdef PS2_RAMP_TEST
        extern int PS2_RampReference(void);
        if (PS2_RampReference()) world_lm_pages_ready = 0;
        else
        #endif
        prepare_world_lightmap_pages();
        #ifdef PS2_SCENE_BENCH
        PS2_SceneSubmitEnd(SCENE_SUBMIT_PLAN, plan);
        #endif
        #ifdef PS2_GS_PAGE_AUDIT
        PS2_PAMark(PA_PLAN, plan_started);
        #endif
    }
    #endif
	clear_world_depth();
    #ifdef PS2_GS_NATIVE_SKY
    if(draw_colour) draw_native_sky();
    #endif
	#ifdef PS2_GS_BRUSH_OCCLUSION_PREFILL
	/* Exact Software spans remain authoritative for brush colour, but their
	 * row-sized GS triangles can leave subpixel depth gaps for a later alias
	 * pass. Fill only Z from the already clipped convex face first. Ordinary
	 * BSP and other brush faces still resolve visibility through shared Z32. */
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 2, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0xFFFFFFFF));
	GIF_DATA_AD(gs_dma_buf, xyoffset_1,
		GS_XYOFFSET(2048 << 4, 2048 << 4));
	SEND_GS_PACKET(gs_dma_buf);
	{
		int surface_index;
		for (surface_index = 0; surface_index < world_batch_count;
			++surface_index)
			draw_brush_occlusion_prefill(&world_batch[surface_index]);
	}
	#endif
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 2, 1, 0, 0, 0);
	/* The stable bridge masks colour and builds only shared GS depth.  The
	 * comparison profile removes that mask only after the complete ordinary-BSP
	 * frame and all future payloads have passed their atomic gates. */
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm,
			#ifdef PS2_GS_WORLD_COLOR_COMPARE
			draw_colour ? 0 : 0xFFFFFFFF
			#else
			0xFFFFFFFF
			#endif
			));
	GIF_DATA_AD(gs_dma_buf, xyoffset_1,
		GS_XYOFFSET(2048 << 4, 2048 << 4));
	SEND_GS_PACKET(gs_dma_buf);
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	/* A74A turns the exact Software surface-cache frame into one PSMT8 image.
	 * The old path synchronously uploaded once per visible face here. */
	if (draw_colour)
	{
		upload_image(world_surface_atlas_texture,
			GS_WORLD_SURFACE_ATLAS_WIDTH,
			#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
			GS_PSM_32,
			#elif defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS)
			GS_PSM_16,
			#else
			GS_PSM_8,
			#endif
			GS_WORLD_SURFACE_ATLAS_WIDTH,
			world_surface_atlas_used_height,
			world_surface_atlas_pixels,
			GS_WORLD_SURFACE_ATLAS_WIDTH *
				world_surface_atlas_used_height *
				sizeof(world_surface_atlas_pixels[0]));
		texture_stats.uploads++;
	}
	{
		int surface_index;
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 6, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1,
			#ifdef PS2_GS_SURFACE_TRUECOLOR_ATLAS
			GS_SET_TEX1(1, 0, 1, 1, 0, 0, 0));
			#else
			GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
			#endif
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(world_surface_atlas_texture >> 6,
				GS_WORLD_SURFACE_ATLAS_WIDTH / 64,
				#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
				GS_PSM_32,
				#elif defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS)
				GS_PSM_16,
				#else
				GS_PSM_8,
				#endif
				texture_log2(GS_WORLD_SURFACE_ATLAS_WIDTH),
				texture_log2(GS_WORLD_SURFACE_ATLAS_HEIGHT), 1, 1,
				texture_clut >> 6, GS_PSM_32, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(1, 1, 0, GS_WORLD_SURFACE_ATLAS_WIDTH - 1,
				0, GS_WORLD_SURFACE_ATLAS_HEIGHT - 1));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 0,
				#ifdef PS2_GS_WORLD_FLAT_SHADE
				0,
				#else
				1,
				#endif
				0, 0, 0, 0, 0, 0));
		SEND_GS_PACKET(gs_dma_buf);
		for (surface_index = 0; surface_index < world_batch_count;
			++surface_index)
		{
			gs_world_batch_surface_t *surface =
				&world_batch[surface_index];
			if (!draw_colour && (surface->brush || !surface->depth_safe))
				continue;
			draw_world_batch_surface(surface);
		}
	}
	#else
    #ifdef PS2_GS_WORLD_BATCH_PACKETS
    begin_world_batch_packets();
    #endif
    #ifdef PS2_GS_WORLD_CACHE_PROTECT
    begin_world_cache_policy(draw_colour);
    #endif
    #ifdef PS2_GS_WORLD_GROUP_INDEX
    #ifndef PS2_A317W
    #ifdef PS2_GS_WORLD_MATERIAL_AUDIT
    { double started = PS2_PANow();
    index_world_groups();
    PS2_PAMark(PA_GROUP, started); }
    #else
    index_world_groups();
    #endif
    #endif
    for (group_cursor = 0; group_cursor < world_group_count; ++group_cursor)
    {
        group_index = world_group_roots[group_cursor];
    #else
	for (group_index = 0; group_index < world_batch_count; ++group_index)
	{
    #endif
		gs_world_batch_surface_t *group = &world_batch[group_index];
		gs_texture_slot_t *slot;
		int slot_index;
		#ifndef PS2_GS_WORLD_GROUP_INDEX
		int previous;
		#endif
		int surface_index;

		#ifndef PS2_GS_WORLD_GROUP_INDEX
		/* Each texture key is one batch, independent of earlier LRU evictions. */
		for (previous = 0; previous < group_index; ++previous)
			if (world_batch[previous].key == group->key)
				break;
		if (previous != group_index)
			continue;
		#endif

        #ifdef PS2_GS_WORLD_CACHE_PROTECT
        release_world_cache_group(group->key);
        #endif
        #if defined(PS2_GS_WORLD_MATERIAL_AUDIT) || defined(PS2_GS_CACHE_PREP_AUDIT)
        { double children = PS2_PAWorkChildren(); double started = PS2_PANow();
        #endif
        #ifdef PS2_SCENE_BENCH
        ps2_scene_submit_scope_t texture = PS2_SceneSubmitStart();
        scene_tex_active = ps2_scene_submit_active;
        scene_tex_brush = group->brush != 0;
        scene_tex_revision = group->texture_revision;
        #ifdef PS2_GS_GLQUAKE_WORLD
        scene_tex_cache_enabled = PS2_SceneBenchUseTextureCache();
        #endif
        #endif
		#ifdef PS2_GS_GLQUAKE_WORLD
		/* Brush cache pixels may change without their stable face key changing.
		 * Raw BSP textures are immutable and may use normal LRU hits. */
#ifdef PS2_A305P
		unsigned ap_tex = AP_Now();
#endif
		slot_index = group->brush ? PS2_GS_TextureCacheRefresh(group->key,
			group->texture_width, group->texture_height,
			group->texture_pixels) : PS2_GS_TextureCacheTouch(group->key,
			group->texture_width, group->texture_height,
			group->texture_pixels);
#ifdef PS2_A305P
		ap_row[AP_TEXTURE] += AP_Now() - ap_tex;
#endif
		#else
		slot_index = PS2_GS_TextureCacheTouch(group->key,
			group->texture_width, group->texture_height,
			group->texture_pixels);
		#endif
        #ifdef PS2_SCENE_BENCH
        scene_tex_active = 0;
        scene_tex_cache_enabled = 0;
        PS2_SceneSubmitEnd(SCENE_SUBMIT_TEXTURE, texture);
        #endif
        #if defined(PS2_GS_WORLD_MATERIAL_AUDIT) || defined(PS2_GS_CACHE_PREP_AUDIT)
        PS2_PAEndScope(PA_TEXTURE_PREP, started, children); }
        #endif
		if (slot_index < 0)
			continue;
		slot = &texture_cache[slot_index];

		#ifndef PS2_GS_GLQUAKE_PAIRED_PASSES
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 6, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1,
			GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(slot->address >> 6,
				#ifdef PS2_GS_WIDE_TEXTURE_SLOT
                texture_slot_width((int)(slot-texture_cache)) / 64,
                #else
                GS_TEXTURE_SLOT_WIDTH / 64,
                #endif
                GS_PSM_8,
				texture_log2(group->texture_width),
				texture_log2(group->texture_height), 1, 1,
				texture_clut >> 6, GS_PSM_32, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			#ifdef PS2_GS_BRUSH_SURFACE_CACHE
			group->brush ?
			GS_SET_CLAMP(1, 1, 0,
                #ifdef PS2_GS_WIDE_TEXTURE_SLOT
                texture_clamp_max(group->texture_width),0,texture_clamp_max(group->texture_height)
                #else
                group->texture_width-1,0,group->texture_height-1
                #endif
                ) :
			#endif
			GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 0,
				#ifdef PS2_GS_WORLD_FLAT_SHADE
				0,
				#else
				1,
				#endif
				0, 0, 0, 0, 0, 0));
		SEND_GS_PACKET(gs_dma_buf);
		#endif

        #ifdef PS2_GS_WORLD_GROUP_INDEX
        for (surface_index = group_index; surface_index >= 0;
            surface_index = world_group_next[surface_index])
        #else
		for (surface_index = group_index; surface_index < world_batch_count;
			++surface_index)
        #endif
		{
			gs_world_batch_surface_t *surface = &world_batch[surface_index];
			if (surface->key != group->key)
				continue;
			#ifndef PS2_GS_WORLD_COLOR_COMPARE
			if (!surface->depth_safe)
				continue;
			#else
			if (!draw_colour && (surface->brush || !surface->depth_safe))
				continue;
			#endif
			#ifdef PS2_GS_GLQUAKE_PAIRED_PASSES
			draw_world_surface_pair(surface, group, slot, draw_colour);
			#else
			draw_world_batch_surface(surface);
			#endif
		}
	}
    #ifdef PS2_GS_WORLD_CACHE_PROTECT
    end_world_cache_policy();
    #endif
    #ifdef PS2_GS_WORLD_BATCH_PACKETS
    end_world_batch_packets();
    #endif
	#endif
	#ifdef PS2_GS_WORLD_COLOR_COMPARE
	if (draw_colour)
	{
		#if !defined(PS2_GS_WORLD_BASE_ONLY) && !defined(PS2_GS_GLQUAKE_PAIRED_PASSES)
		draw_lightmap_probe();
		#endif
		#ifdef PS2_GS_DIRECT_DYNAMIC_LIGHTS
		draw_direct_dynamic_lights();
		#endif
		world_colour_last_active = 1;
		world_colour_last_surfaces = texture_stats.world_drawn;
		world_colour_last_surfaces_expected = texture_stats.world_queued
			#ifdef PS2_GS_BRUSH_COLOR_COMPARE
			+ texture_stats.brush_capture_ready
			#endif
			;
		world_colour_last_lightmaps = world_colour_frame_lightmaps;
		#ifdef PS2_GS_GLQUAKE_WORLD
		world_colour_last_lightmaps_expected = 0;
		for (int lightmap_index = 0; lightmap_index < world_batch_count; ++lightmap_index)
			if (!world_batch[lightmap_index].brush &&
				lightmap_surface_eligible(&world_batch[lightmap_index]))
				world_colour_last_lightmaps_expected++;
		#else
		world_colour_last_lightmaps_expected =
			texture_stats.world_preflight_lightmaps;
		#endif
	}
	#else
	/* Lightmaps affect colour only and are intentionally skipped in this
	 * depth-only BSP bridge. */
	#endif

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 4, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
	SEND_GS_PACKET(gs_dma_buf);
}
#ifdef PS2_GS_PAGE_AUDIT
#undef draw_world_batch
static void draw_world_batch(void)
{
    double started = PS2_PANow();
    ps2_pa_world_active = 1;
    draw_world_batch_pa_raw();
    PS2_PAMark(PA_WORLD, started);
    ps2_pa_world_active = 0;
    #if defined(PS2_GS_WORLD_MATERIAL_AUDIT) || defined(PS2_GS_CACHE_PREP_AUDIT)
    PS2_PAProbe();
    #endif
}
#endif
#ifdef PS2_WORLD_STAGE_AUDIT
#undef draw_world_batch
static void draw_world_batch(void)
{
    PS2_WABegin(WA_WORLD);
    draw_world_batch_wa_raw();
    PS2_WAEnd();
}
#endif


void gs_set_viewmodel_overlay(uint16 x, uint16 y, uint16 w, uint16 h,
	uint32 *data)
{
	viewmodel_overlay_active = 0;
	if (!viewmodel_texture_ready || !data || !w || !h ||
		#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE
		x + w > frame_width || y + h > max_y + 1)
		#else
		w > viewmodel_texture_stride || h > 128)
		#endif
		return;
	#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE
	/* Full-frame CPU mask; stream bounded tiles at draw time into the original
	 * 256x128 (128x128 at 320 width) VRAM allocation. */
	viewmodel_overlay_data = data;
	#else
	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(6,
 #else
 upload_image(
 #endif
 viewmodel_texture, viewmodel_texture_stride, GS_PSM_32,
		w, h, data, w * h * sizeof(*data));
	#endif
	viewmodel_overlay_x = x;
	viewmodel_overlay_y = y;
	viewmodel_overlay_width = w;
	viewmodel_overlay_height = h;
	viewmodel_overlay_active = 1;
}

static void draw_viewmodel_overlay_tile(int x, int y, int w, int h)
{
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
			texture_log2(w), texture_log2(h), 1, 1,
			0, 0, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0, w - 1, 0, h - 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	draw_indexed_sprite(0, 0, w, h, x, y, x + w, y + h);
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	SEND_GS_PACKET(gs_dma_buf);
}

static void draw_viewmodel_overlay(void)
{
	if (!viewmodel_overlay_active)
		return;
	#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE
	int x, y, row, column;
	for (y = 0; y < viewmodel_overlay_height; y += 128)
	for (x = 0; x < viewmodel_overlay_width; x += viewmodel_texture_stride)
	{
		int w = viewmodel_overlay_width - x;
		int h = viewmodel_overlay_height - y;
		int opaque = 0;
		if (w > viewmodel_texture_stride) w = viewmodel_texture_stride;
		if (h > 128) h = 128;
		for (row = 0; row < h; ++row)
		{
			const uint32 *source = viewmodel_overlay_data +
				(y + row) * viewmodel_overlay_width + x;
			memcpy(viewmodel_upload_data + row * w, source, w * sizeof(*source));
			for (column = 0; column < w; ++column)
				opaque |= source[column] & 0x80000000u;
		}
		if (!opaque) continue;
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(6,
 #else
 upload_image(
 #endif
 viewmodel_texture, viewmodel_texture_stride, GS_PSM_32,
			w, h, viewmodel_upload_data, w * h * sizeof(*viewmodel_upload_data));
		draw_viewmodel_overlay_tile(viewmodel_overlay_x + x,
			viewmodel_overlay_y + y, w, h);
	}
	#else
	draw_viewmodel_overlay_tile(viewmodel_overlay_x, viewmodel_overlay_y,
		viewmodel_overlay_width, viewmodel_overlay_height);
	#endif
}

#if defined(PS2_GS_EXCLUSIVE_OWNERSHIP) && defined(PS2_GS_ALIAS_DIRECT)
void gs_set_entity_overlay(uint16 w, uint16 h, unsigned char *data)
{
	entity_overlay_active = 0;
	if (!alias_texture_ready || !data || !w || !h ||
		w > frame_width || h > 256)
		return;
	entity_overlay_width = w;
	entity_overlay_height = h;
	entity_overlay_data = data;
	entity_overlay_active = 1;
}

void gs_set_metrics_overlay(uint16 w, uint16 h, unsigned char *data)
{
	metrics_overlay_active = 0;
	if (!alias_texture_ready || !data || !w || !h ||
		w > frame_width || h > 256)
		return;
	metrics_overlay_width = w;
	metrics_overlay_height = h;
	metrics_overlay_data = data;
	metrics_overlay_active = 1;
}

static void draw_indexed_overlay(uint16 overlay_width, uint16 overlay_height,
	const unsigned char *overlay_data, uint32 frame_mask, int opaque)
{
	int strip_x;
	if (!alias_texture_clut_ready || !overlay_data)
		return;

	for (strip_x = 0; strip_x < overlay_width;
		strip_x += GS_ALIAS_TEXTURE_WIDTH)
	{
		int strip_width = overlay_width - strip_x;
		int y;
		if (strip_width > GS_ALIAS_TEXTURE_WIDTH)
			strip_width = GS_ALIAS_TEXTURE_WIDTH;
		for (y = 0; y < overlay_height; ++y)
			memcpy(alias_texture_upload_data + y * strip_width,
				overlay_data + y * overlay_width + strip_x,
				strip_width);
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(6,
 #else
 upload_image(
 #endif
 alias_texture, GS_ALIAS_TEXTURE_WIDTH, GS_PSM_8,
			strip_width, overlay_height, alias_texture_upload_data,
			strip_width * overlay_height);

		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf,
        #ifdef PS2_GS_OVERLAY_ORIGIN_FIX
        18,
        #else
        17,
        #endif
        1, 0, 0, 0);
    #ifdef PS2_GS_OVERLAY_ORIGIN_FIX
    /* Screen-space passes must not inherit the preceding water/world origin. */
    GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
    #endif
		GIF_DATA_AD(gs_dma_buf, frame_1,
			GS_FRAME(frame_buffer[draw_buffer] >> 11,
				frame_width / 64, frame_psm, frame_mask));
		GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
		GIF_DATA_AD(gs_dma_buf, zbuf_1,
			GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
		GIF_DATA_AD(gs_dma_buf, test_1,
			GS_SET_TEST(!opaque, 6, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1,
			GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(alias_texture >> 6,
				GS_ALIAS_TEXTURE_WIDTH / 64, GS_PSM_8, 9, 8, 1, 1,
				(opaque ? texture_clut : alias_texture_clut) >> 6, GS_PSM_32, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(1, 1, 0, strip_width - 1,
				0, overlay_height - 1));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
		draw_indexed_sprite(0, 0, strip_width, overlay_height,
			strip_x, 0, strip_x + strip_width, overlay_height);
		GIF_DATA_AD(gs_dma_buf, test_1,
			GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, zbuf_1,
			GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
		SEND_GS_PACKET(gs_dma_buf);
	}
}

static void draw_entity_overlay(void)
{
	if (entity_overlay_active)
		draw_indexed_overlay(entity_overlay_width, entity_overlay_height,
			entity_overlay_data, 0, 0);
}

#if defined(PS2_GS_ALIAS_VISIBILITY_MASK) || \
	defined(PS2_GS_VIEWMODEL_VISIBILITY_MASK)
static void clear_framebuffer_alpha(void)
{
	/* Clear only destination alpha while preserving completed scene colour. */
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf,
        #ifdef PS2_GS_OVERLAY_ORIGIN_FIX
        8,
        #else
        7,
        #endif
        1, 0, 0, 0);
    #ifdef PS2_GS_OVERLAY_ORIGIN_FIX
    /* Screen-space passes must not inherit the preceding water/world origin. */
    GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
    #endif
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0x00FFFFFF));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, xyz2,
		GS_XYZ2((max_x + 1) << 4, (max_y + 1) << 4, 0));
	SEND_GS_PACKET(gs_dma_buf);
}
#endif

#ifdef PS2_GS_ALIAS_VISIBILITY_MASK
static void prepare_entity_visibility_mask(void)
{
	/* The sparse exact Software alias overlay writes alpha=1 only where
	 * Quake's Z-tested rasterizer found a visible alias pixel. */
	clear_framebuffer_alpha();
	if (entity_overlay_active)
		draw_indexed_overlay(entity_overlay_width, entity_overlay_height,
			entity_overlay_data, 0x00FFFFFF, 0);
}
#endif

static void draw_metrics_overlay(int opaque)
{
	if (metrics_overlay_active)
		draw_indexed_overlay(metrics_overlay_width, metrics_overlay_height,
			metrics_overlay_data, 0, opaque);
}
#else
void gs_set_entity_overlay(uint16 w, uint16 h, unsigned char *data)
{
	(void)w; (void)h; (void)data;
}
void gs_set_metrics_overlay(uint16 w, uint16 h, unsigned char *data)
{
	(void)w; (void)h; (void)data;
}
#endif

#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_BatchAdd PS2_GS_BatchAdd_wa_raw
#endif
static int PS2_GS_BatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe, int brush)
{
	gs_world_batch_surface_t *surface;
	if (texture_slot < 0 || !texture_key || !texture_pixels || !vertices ||
		vertex_count < 3 ||
		vertex_count > PS2_GS_WORLD_PROBE_MAX_VERTS)
	{
		if (brush)
			PS2_GS_BrushCaptureReject();
		else
		{
			texture_stats.world_invalid_rejected++;
			texture_stats.world_rejected++;
		}
		return 0;
	}
	if (world_batch_count >= PS2_GS_WORLD_BATCH_MAX_SURFACES)
	{
		#ifdef PS2_WORLD_FORCE_PROFILE
		world_failure_note(WFR_BATCH, 1);
		#endif
		if (brush)
			PS2_GS_BrushCaptureReject();
		else
			texture_stats.world_dropped++;
		return 0;
	}
	surface = &world_batch[world_batch_count++];
	if (brush)
		PS2_GS_BrushCaptureReady(vertices, vertex_count,
			texture_width, texture_height);
	else
	{
		texture_stats.world_queued++;
		texture_stats.world_clipped += clipped != 0;
	}
	#ifdef PS2_SCENE_BENCH
	surface->texture_revision = 0;
	#endif
	surface->key = texture_key;
	surface->texture_width = texture_width;
	surface->texture_height = texture_height;
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	{
		int texture_bytes = texture_width * texture_height;
		int stage_start = (world_surface_stage_cursor + 15) & ~15;
		if (texture_width <= 0 || texture_height <= 0 ||
			#ifdef PS2_GS_WIDE_TEXTURE_SLOT
            !texture_dimensions_supported(texture_width,texture_height) ||
            #else
            texture_width > GS_TEXTURE_SLOT_WIDTH ||
            texture_height > GS_TEXTURE_SLOT_HEIGHT ||
            #endif
            texture_bytes <= 0 ||
			stage_start + texture_bytes > GS_WORLD_SURFACE_STAGE_BYTES)
		{
			#ifdef PS2_WORLD_FORCE_PROFILE
			world_failure_note(WFR_STAGE, 1);
			#endif
			world_batch_count--;
			if (brush)
			{
				texture_stats.brush_capture_ready--;
				texture_stats.brush_capture_vertices -= vertex_count;
				PS2_GS_BrushCaptureReject();
			}
			else
			{
				texture_stats.world_queued--;
				texture_stats.world_dropped++;
			}
			return 0;
		}
		surface->atlas_source_width = texture_width;
		surface->atlas_source_height = texture_height;
		memcpy(&world_surface_stage[stage_start], texture_pixels,
			texture_bytes);
		surface->texture_pixels = &world_surface_stage[stage_start];
		world_surface_stage_cursor = stage_start + texture_bytes;
	}
	#elif defined(PS2_GS_WORLD_SURFACE_CACHE)
	{
		#ifdef PS2_GS_GLQUAKE_WORLD
		int previous;
		/* Original BSP pixels are immutable within the frame. Share their
		 * snapshot by key, instead of spending the stage pool once per face. */
		for (previous = 0; !brush && previous < world_batch_count - 1; ++previous)
			if (!world_batch[previous].brush &&
				world_batch[previous].key == texture_key &&
				world_batch[previous].texture_width == texture_width &&
				world_batch[previous].texture_height == texture_height)
				break;
		if (!brush && previous < world_batch_count - 1)
			surface->texture_pixels = world_batch[previous].texture_pixels;
		else
		#endif
		{
		int texture_bytes = texture_width * texture_height;
		int stage_start = (world_surface_stage_cursor + 15) & ~15;
		if (texture_bytes <= 0 || stage_start + texture_bytes >
			GS_WORLD_SURFACE_STAGE_BYTES)
		{
			#ifdef PS2_WORLD_FORCE_PROFILE
			world_failure_note(WFR_STAGE, 1);
			#endif
			world_batch_count--;
			if (brush)
			{
				texture_stats.brush_capture_ready--;
				texture_stats.brush_capture_vertices -= vertex_count;
				PS2_GS_BrushCaptureReject();
			}
			else
			{
				texture_stats.world_queued--;
				texture_stats.world_dropped++;
			}
			return 0;
		}
		memcpy(&world_surface_stage[stage_start], texture_pixels,
			texture_bytes);
		surface->texture_pixels = &world_surface_stage[stage_start];
		world_surface_stage_cursor = stage_start + texture_bytes;
		}
	}
	#else
	surface->texture_pixels = texture_pixels;
	#endif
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
	surface->depth_safe = depth_safe != 0;
	surface->brush = brush != 0;
#ifdef PS2_GS_LIFT_DEPTH
	if (brush) surface->lift_origin = surface->lift_u = surface->lift_v = 0;
#endif
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	surface->span_first = 0;
	surface->span_count = 0;
	#endif
	if (!brush)
	{
		texture_stats.world_depth_queued += surface->depth_safe;
		texture_stats.world_depth_skipped += !surface->depth_safe;
	}
	if (lightmap_samples && lightmap_width > 0 && lightmap_height > 0)
	{
		texture_stats.lightmap_surfaces++;
		texture_stats.lightmap_texels += lightmap_width * lightmap_height;
		texture_stats.lightmap_dynamic += lightmap_dynamic != 0;
	}
	surface->vertex_count = vertex_count;
	memcpy(surface->vertices, vertices,
		vertex_count * sizeof(surface->vertices[0]));
	return 1;
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_BatchAdd
static int PS2_GS_BatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe, int brush)
{
    PS2_WABegin(WA_QUEUE);
    int result = PS2_GS_BatchAdd_wa_raw(texture_slot, texture_key, texture_width, texture_height, texture_pixels, lightmap_width, lightmap_height, lightmap_samples, lightmap_styles, lightmap_scales, ambient_light, lightmap_dynamic, lightmap_surface, vertices, vertex_count, clipped, depth_safe, brush);
    PS2_WAEnd();
    return result;
}
#endif


int PS2_GS_WorldBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe)
{
	return PS2_GS_BatchAdd(texture_slot, texture_key,
		texture_width, texture_height, texture_pixels,
		lightmap_width, lightmap_height, lightmap_samples,
		lightmap_styles, lightmap_scales, ambient_light, lightmap_dynamic,
		lightmap_surface, vertices, vertex_count, clipped, depth_safe, 0);
}

int PS2_GS_BrushBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe)
{
	return PS2_GS_BatchAdd(texture_slot, texture_key,
		texture_width, texture_height, texture_pixels,
		lightmap_width, lightmap_height, lightmap_samples,
		lightmap_styles, lightmap_scales, ambient_light, lightmap_dynamic,
		lightmap_surface, vertices, vertex_count, clipped, depth_safe, 1);
}

#ifdef PS2_GS_BRUSH_SPAN_CLIP
typedef struct gs_screen_plane_s
{
	float x, y, origin;
} gs_screen_plane_t;

static float gs_screen_vertex_x(const ps2_gs_screen_vertex_t *vertex)
{
	return vertex->x / 16.0f - 2048.0f;
}

static float gs_screen_vertex_y(const ps2_gs_screen_vertex_t *vertex)
{
	return vertex->y / 16.0f - 2048.0f;
}

static gs_screen_plane_t gs_screen_plane(const ps2_gs_screen_vertex_t *a,
	const ps2_gs_screen_vertex_t *b, const ps2_gs_screen_vertex_t *c,
	float fa, float fb, float fc)
{
	gs_screen_plane_t plane;
	float ax = gs_screen_vertex_x(a);
	float ay = gs_screen_vertex_y(a);
	float bx = gs_screen_vertex_x(b);
	float by = gs_screen_vertex_y(b);
	float cx = gs_screen_vertex_x(c);
	float cy = gs_screen_vertex_y(c);
	float determinant = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
	plane.x = ((fb - fa) * (cy - ay) - (fc - fa) * (by - ay)) /
		determinant;
	plane.y = ((bx - ax) * (fc - fa) - (cx - ax) * (fb - fa)) /
		determinant;
	plane.origin = fa - plane.x * ax - plane.y * ay;
	return plane;
}

static float gs_screen_plane_value(const gs_screen_plane_t *plane,
	float x, float y)
{
	return plane->origin + plane->x * x + plane->y * y;
}
#endif

static int PS2_GS_SpanBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	const struct espan_s *spans, int mip_level,
	float s_offset, float t_offset,
	float sdivz_step_u, float sdivz_step_v, float sdivz_origin,
	float tdivz_step_u, float tdivz_step_v, float tdivz_origin,
	float zi_step_u, float zi_step_v, float zi_origin,
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t,
	int brush)
{
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	gs_screen_plane_t s_plane, t_plane, lightmap_s_plane;
	gs_screen_plane_t lightmap_t_plane, q_plane;
	const struct espan_s *span;
	int span_count = 0;
	int third = -1;
	int i;
	for (i = 2; i < vertex_count; ++i)
	{
		float ax = gs_screen_vertex_x(&vertices[0]);
		float ay = gs_screen_vertex_y(&vertices[0]);
		float bx = gs_screen_vertex_x(&vertices[1]);
		float by = gs_screen_vertex_y(&vertices[1]);
		float cx = gs_screen_vertex_x(&vertices[i]);
		float cy = gs_screen_vertex_y(&vertices[i]);
		float determinant = (bx - ax) * (cy - ay) -
			(cx - ax) * (by - ay);
		if (determinant < -0.001f || determinant > 0.001f)
		{
			third = i;
			break;
		}
	}
	for (span = spans; span; span = span->pnext)
	{
		if (span->count <= 0 || span->u < 0 || span->v < 0 ||
			span->u + span->count > (int)frame_width ||
			span->v > (int)max_y)
		{
			if (brush)
				PS2_GS_BrushCaptureReject();
			else
				PS2_GS_WorldBatchReject();
			return 0;
		}
		span_count++;
	}
	if (third < 0 || span_count <= 0 ||
		brush_span_fragment_count + span_count > GS_BRUSH_SPAN_MAX_FRAGMENTS)
	{
		if (brush)
			PS2_GS_BrushCaptureReject();
		else
			PS2_GS_WorldBatchReject();
		return 0;
	}
	s_plane = gs_screen_plane(&vertices[0], &vertices[1], &vertices[third],
		vertices[0].s, vertices[1].s, vertices[third].s);
	t_plane = gs_screen_plane(&vertices[0], &vertices[1], &vertices[third],
		vertices[0].t, vertices[1].t, vertices[third].t);
	lightmap_s_plane = gs_screen_plane(&vertices[0], &vertices[1],
		&vertices[third], vertices[0].lightmap_s,
		vertices[1].lightmap_s, vertices[third].lightmap_s);
	lightmap_t_plane = gs_screen_plane(&vertices[0], &vertices[1],
		&vertices[third], vertices[0].lightmap_t,
		vertices[1].lightmap_t, vertices[third].lightmap_t);
	q_plane = gs_screen_plane(&vertices[0], &vertices[1], &vertices[third],
		vertices[0].q, vertices[1].q, vertices[third].q);
	#ifdef PS2_GS_BRUSH_SOFTWARE_STQ
	{
		#ifdef PS2_GS_BRUSH_SURFACE_CACHE
		#ifdef PS2_GS_GLQUAKE_WORLD
		if (brush)
		#endif
		{
		float s_bias = s_adjust / 65536.0f;
		float t_bias = t_adjust / 65536.0f;
		q_plane.x = zi_step_u;
		q_plane.y = zi_step_v;
		q_plane.origin = zi_origin;
		/* D_CacheSurface is already phased, mip-selected, and lightmapped.
		 * Address it directly in its surface-local mip coordinates. */
		s_plane.x = (sdivz_step_u + zi_step_u * s_bias) /
			texture_width;
		s_plane.y = (sdivz_step_v + zi_step_v * s_bias) /
			texture_width;
		s_plane.origin = (sdivz_origin + zi_origin * s_bias) /
			texture_width;
		t_plane.x = (tdivz_step_u + zi_step_u * t_bias) /
			texture_height;
		t_plane.y = (tdivz_step_v + zi_step_v * t_bias) /
			texture_height;
		t_plane.origin = (tdivz_origin + zi_origin * t_bias) /
			texture_height;
		}
		#endif
		#if !defined(PS2_GS_BRUSH_SURFACE_CACHE) || defined(PS2_GS_GLQUAKE_WORLD)
		#ifdef PS2_GS_BRUSH_SURFACE_CACHE
		else
		#endif
		{
		float mip_factor = (float)(1 << mip_level);
		float s_bias = (s_adjust / 65536.0f) * mip_factor +
			texture_min_s - s_offset * texture_width;
		float t_bias = (t_adjust / 65536.0f) * mip_factor +
			texture_min_t - t_offset * texture_height;
		q_plane.x = zi_step_u;
		q_plane.y = zi_step_v;
		q_plane.origin = zi_origin;
		s_plane.x = (sdivz_step_u * mip_factor + zi_step_u * s_bias) /
			texture_width;
		s_plane.y = (sdivz_step_v * mip_factor + zi_step_v * s_bias) /
			texture_width;
		s_plane.origin = (sdivz_origin * mip_factor + zi_origin * s_bias) /
			texture_width;
		t_plane.x = (tdivz_step_u * mip_factor + zi_step_u * t_bias) /
			texture_height;
		t_plane.y = (tdivz_step_v * mip_factor + zi_step_v * t_bias) /
			texture_height;
		t_plane.origin = (tdivz_origin * mip_factor + zi_origin * t_bias) /
			texture_height;
		#ifdef PS2_GS_GLQUAKE_SPAN_PLANES
		/* Raw ST/Q and Q above are exact Software affine planes. The old
		 * lightmap planes were fitted independently through rounded GS XY, then
		 * divided by the replacement Q. Near-clipped faces could therefore use
		 * two incompatible projections in one pass. Derive lightmap ST/Q from
		 * this same raw texel basis, including the half-luxel centre. */
		{
			float s_scale = texture_width /
				(16.0f * (1 << texture_log2(lightmap_width)));
			float t_scale = texture_height /
				(16.0f * (1 << texture_log2(lightmap_height)));
			float lm_s_bias = (s_offset * texture_width - texture_min_s + 8.0f) /
				(16.0f * (1 << texture_log2(lightmap_width)));
			float lm_t_bias = (t_offset * texture_height - texture_min_t + 8.0f) /
				(16.0f * (1 << texture_log2(lightmap_height)));
			#define GS_SPAN_LIGHTMAP_FIELD(field) do { \
				lightmap_s_plane.field = s_plane.field * s_scale + \
					q_plane.field * lm_s_bias; \
				lightmap_t_plane.field = t_plane.field * t_scale + \
					q_plane.field * lm_t_bias; \
			} while (0)
			GS_SPAN_LIGHTMAP_FIELD(x); GS_SPAN_LIGHTMAP_FIELD(y);
			GS_SPAN_LIGHTMAP_FIELD(origin);
			#undef GS_SPAN_LIGHTMAP_FIELD
		}
		#endif
		}
		#endif
	}
	#else
	(void)mip_level; (void)s_offset; (void)t_offset;
	(void)sdivz_step_u; (void)sdivz_step_v; (void)sdivz_origin;
	(void)tdivz_step_u; (void)tdivz_step_v; (void)tdivz_origin;
	(void)zi_step_u; (void)zi_step_v; (void)zi_origin;
	(void)s_adjust; (void)t_adjust; (void)texture_min_s; (void)texture_min_t;
	#endif
	if (!PS2_GS_BatchAdd(texture_slot, texture_key, texture_width,
		texture_height, texture_pixels, lightmap_width, lightmap_height,
		lightmap_samples, lightmap_styles, lightmap_scales, ambient_light,
		lightmap_dynamic, lightmap_surface, vertices, vertex_count, clipped,
		!brush, brush))
		return 0;
	world_batch[world_batch_count - 1].span_first = brush_span_fragment_count;
	world_batch[world_batch_count - 1].span_count = span_count;
	if (brush)
	{
		texture_stats.brush_span_surfaces++;
		texture_stats.brush_span_fragments += span_count;
	}
	for (span = spans; span; span = span->pnext)
	{
		gs_brush_span_fragment_t *fragment =
			&brush_span_fragments[brush_span_fragment_count++];
		float x[4] = {(float)span->u, (float)(span->u + span->count),
			(float)(span->u + span->count), (float)span->u};
		float y[4] = {(float)span->v, (float)span->v,
			(float)(span->v + 1), (float)(span->v + 1)};
		for (i = 0; i < 4; ++i)
		{
			ps2_gs_screen_vertex_t *vertex = &fragment->vertices[i];
			vertex->x = (unsigned short)((x[i] + 2048.0f) * 16.0f);
			vertex->y = (unsigned short)((y[i] + 2048.0f) * 16.0f);
			vertex->s = gs_screen_plane_value(&s_plane, x[i], y[i]);
			vertex->t = gs_screen_plane_value(&t_plane, x[i], y[i]);
			vertex->lightmap_s = gs_screen_plane_value(&lightmap_s_plane,
				x[i], y[i]);
			vertex->lightmap_t = gs_screen_plane_value(&lightmap_t_plane,
				x[i], y[i]);
			vertex->q = gs_screen_plane_value(&q_plane, x[i], y[i]);
			#ifdef PS2_GS_BRUSH_AFFINE_ST
			/* Keep the stable STQ packet format but make interpolation affine.
			 * Actual inverse depth remains separate for XYZ/Z testing. */
			fragment->depth_q[i] = vertex->q;
			if (vertex->q > 0.000001f)
			{
				vertex->s /= vertex->q;
				vertex->t /= vertex->q;
				vertex->q = 1.0f;
			}
			#endif
		}
	}
	return 1;
	#else
	(void)texture_slot; (void)texture_key; (void)texture_width;
	(void)texture_height; (void)texture_pixels; (void)lightmap_width;
	(void)lightmap_height; (void)lightmap_samples; (void)lightmap_styles;
	(void)lightmap_scales; (void)ambient_light; (void)lightmap_dynamic;
	(void)lightmap_surface; (void)vertices; (void)vertex_count;
	(void)clipped; (void)spans; (void)mip_level;
	(void)s_offset; (void)t_offset;
	(void)sdivz_step_u; (void)sdivz_step_v; (void)sdivz_origin;
	(void)tdivz_step_u; (void)tdivz_step_v; (void)tdivz_origin;
	(void)zi_step_u; (void)zi_step_v; (void)zi_origin;
	(void)s_adjust; (void)t_adjust; (void)texture_min_s; (void)texture_min_t;
	if (brush)
		PS2_GS_BrushCaptureReject();
	else
		PS2_GS_WorldBatchReject();
	return 0;
	#endif
}

#define PS2_GS_SPAN_BATCH_ARGS \
	texture_slot, texture_key, texture_width, texture_height, texture_pixels, \
	lightmap_width, lightmap_height, lightmap_samples, lightmap_styles, \
	lightmap_scales, ambient_light, lightmap_dynamic, lightmap_surface, \
	vertices, vertex_count, clipped, spans, mip_level, s_offset, t_offset, \
	sdivz_step_u, sdivz_step_v, sdivz_origin, tdivz_step_u, tdivz_step_v, \
	tdivz_origin, zi_step_u, zi_step_v, zi_origin, s_adjust, t_adjust, \
	texture_min_s, texture_min_t

int PS2_GS_BrushSpanBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	const struct espan_s *spans, int mip_level,
	float s_offset, float t_offset,
	float sdivz_step_u, float sdivz_step_v, float sdivz_origin,
	float tdivz_step_u, float tdivz_step_v, float tdivz_origin,
	float zi_step_u, float zi_step_v, float zi_origin,
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t)
{
	return PS2_GS_SpanBatchAdd(PS2_GS_SPAN_BATCH_ARGS, 1);
}

int PS2_GS_WorldSpanBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	const struct espan_s *spans, int mip_level,
	float s_offset, float t_offset,
	float sdivz_step_u, float sdivz_step_v, float sdivz_origin,
	float tdivz_step_u, float tdivz_step_v, float tdivz_origin,
	float zi_step_u, float zi_step_v, float zi_origin,
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t)
{
	return PS2_GS_SpanBatchAdd(PS2_GS_SPAN_BATCH_ARGS, 0);
}

#undef PS2_GS_SPAN_BATCH_ARGS

void PS2_GS_WorldBatchCandidate(void)
{
	texture_stats.world_candidates++;
}

void PS2_GS_WorldBatchReject(void)
{
	texture_stats.world_invalid_rejected++;
	texture_stats.world_rejected++;
}

void PS2_GS_WorldBatchClipReject(void)
{
	texture_stats.world_clip_rejected++;
	texture_stats.world_rejected++;
}

void PS2_GS_WorldBatchNearReject(void)
{
	texture_stats.world_near_rejected++;
	texture_stats.world_clip_rejected++;
	texture_stats.world_rejected++;
}

void PS2_GS_WorldBatchRangeReject(void)
{
	texture_stats.world_range_rejected++;
	texture_stats.world_clip_rejected++;
	texture_stats.world_rejected++;
}

void PS2_GS_WorldBatchUVReject(void)
{
	texture_stats.world_uv_rejected++;
	texture_stats.world_rejected++;
}

#ifdef PS2_SCENE_BENCH
/* Cache CPU payloads only. DMA still reads the current aligned staging pool. */
#define SCENE_LM_CACHE_SLOTS 512
#define SCENE_LM_CACHE_TEXELS 128
static struct scene_lm_cache_entry {
    const void *surface, *samples;
    int width, height, ambient, fullbright;
    unsigned char styles[4];
    int scales[4];
    uint32 pixels[SCENE_LM_CACHE_TEXELS];
} scene_lightmap_cache[SCENE_LM_CACHE_SLOTS];

void PS2_SceneLightmapCacheReset(void)
{
    for (unsigned i = 0; i < SCENE_LM_CACHE_SLOTS; ++i)
        scene_lightmap_cache[i].surface = NULL;
}

static const uint32 *scene_lightmap_payload(const gs_world_batch_surface_t *surface, int *hit)
{
    const void *key = surface->lightmap_surface;
    unsigned count = surface->lightmap_width * surface->lightmap_height;
    *hit = 0;
    if (!PS2_SceneBenchUseLightmapCache() || !key || surface->lightmap_dynamic ||
        !count || count > SCENE_LM_CACHE_TEXELS) {
        build_lightmap_probe(surface);
        return lightmap_rgba;
    }

    uintptr_t address = (uintptr_t)key;
    unsigned index = ((address >> 4) ^ (address >> 11) ^ (address >> 19)) & (SCENE_LM_CACHE_SLOTS - 1);
    struct scene_lm_cache_entry *entry = &scene_lightmap_cache[index];
    int fullbright = PS2_GS_WorldFullbright();
    if (entry->surface == key && entry->samples == surface->lightmap_samples &&
        entry->width == surface->lightmap_width && entry->height == surface->lightmap_height &&
        entry->ambient == surface->ambient_light && entry->fullbright == fullbright &&
        !memcmp(entry->styles, surface->lightmap_styles, sizeof(entry->styles)) &&
        !memcmp(entry->scales, surface->lightmap_scales, sizeof(entry->scales))) {
        *hit = 1;
        return entry->pixels;
    }

    build_lightmap_probe(surface);
    entry->surface = key;
    entry->samples = surface->lightmap_samples;
    entry->width = surface->lightmap_width;
    entry->height = surface->lightmap_height;
    entry->ambient = surface->ambient_light;
    entry->fullbright = fullbright;
    memcpy(entry->styles, surface->lightmap_styles, sizeof(entry->styles));
    memcpy(entry->scales, surface->lightmap_scales, sizeof(entry->scales));
    memcpy(entry->pixels, lightmap_rgba, count * sizeof(*lightmap_rgba));
    return lightmap_rgba;
}
#endif

#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_WorldResourcePreflight PS2_GS_WorldResourcePreflight_wa_raw
#endif
static int PS2_GS_WorldResourcePreflight(void)
{
	#ifndef PS2_GS_WORLD_SURFACE_ATLAS
	const void *texture_plan_keys[GS_TEXTURE_CACHE_SLOTS];
	uint32 texture_plan_used[GS_TEXTURE_CACHE_SLOTS];
    #ifdef PS2_GS_WIDE_TEXTURE_SLOT
    int texture_plan_width[GS_TEXTURE_CACHE_SLOTS]={0};
    int texture_plan_height[GS_TEXTURE_CACHE_SLOTS]={0};
    #endif
	#endif
	typedef struct gs_lightmap_plan_slot_s
	{
		const void *key;
		uint32 last_used;
		int width;
		int height;
		int scales[4];
		int ambient_light;
	} gs_lightmap_plan_slot_t;
	#ifdef PS2_GS_LIGHTMAP_CACHE
	gs_lightmap_plan_slot_t lightmap_plan[GS_LIGHTMAP_CACHE_SLOTS];
	int lightmap_plan_slots = lightmap_cache_slot_count;
	#else
	gs_lightmap_plan_slot_t lightmap_plan[1];
	int lightmap_plan_slots = 1;
	#endif
	#ifndef PS2_GS_WORLD_SURFACE_ATLAS
	uint32 texture_plan_serial = 0;
	#endif
	uint32 lightmap_plan_serial = 0;
	int lightmap_stage_cursor = 0;
	int unique_textures = 0;
	int i;

	#ifndef PS2_GS_WORLD_SURFACE_ATLAS
	memset(texture_plan_keys, 0, sizeof(texture_plan_keys));
	memset(texture_plan_used, 0, sizeof(texture_plan_used));
	#endif
	memset(lightmap_plan, 0, sizeof(lightmap_plan));

	if (!texture_cache_ready)
	{
		texture_stats.world_preflight_reason = 1; /* cache unavailable */
		return 0;
	}
	#ifdef PS2_GS_LIGHTMAP_CACHE
	if (!lightmap_cache_ready)
	{
		texture_stats.world_preflight_reason = 1; /* cache unavailable */
		return 0;
	}
	#else
	if (!lightmap_probe_texture_ready)
	{
		texture_stats.world_preflight_reason = 1; /* cache unavailable */
		return 0;
	}
	#endif
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	#ifdef PS2_ATLAS_PROFILE
	int atlas_built;
	PS2_RENDER_MEASURE(RP_ATLAS_TOTAL, atlas_built = build_world_surface_atlas());
	if (!atlas_built)
	#else
	if (!build_world_surface_atlas())
	#endif
	{
		texture_stats.world_preflight_reason = 2; /* atlas packing */
		texture_stats.world_preflight_width = GS_WORLD_SURFACE_ATLAS_WIDTH;
		texture_stats.world_preflight_height = world_surface_atlas_used_height;
		return 0;
	}
	#endif

#ifdef PS2_A321R
    /* Capture order is stable through finalization. Use the same first-key
     * order as the draw index for diagnostics and residency validation. */
    index_world_groups();
#endif
	for (i = 0; i < world_batch_count; ++i)
	{
		gs_world_batch_surface_t *surface = &world_batch[i];
		const void *lightmap_key;
		#ifndef PS2_GS_WORLD_SURFACE_ATLAS
		int texture_candidate = -1;
#ifdef PS2_A321R
        int texture_lru = -1;
#else
        int previous;
#endif
		#endif
		int lightmap_candidate = -1;
#ifdef PS2_A321R
        int lightmap_lru = 0;
#endif
		int slot;

		if (!surface->key || !surface->texture_pixels ||
			surface->texture_width <= 0 || surface->texture_height <= 0 ||
			#ifdef PS2_GS_WORLD_SURFACE_ATLAS
			surface->texture_width != GS_WORLD_SURFACE_ATLAS_WIDTH ||
			surface->texture_height != GS_WORLD_SURFACE_ATLAS_HEIGHT ||
			surface->key != (const void *)world_surface_atlas_pixels ||
			surface->atlas_source_width <= 0 ||
			surface->atlas_source_height <= 0 ||
			surface->atlas_x <= 0 || surface->atlas_y <= 0 ||
			surface->atlas_x + surface->atlas_source_width >=
				GS_WORLD_SURFACE_ATLAS_WIDTH ||
			surface->atlas_y + surface->atlas_source_height >=
				GS_WORLD_SURFACE_ATLAS_HEIGHT
			#else
			#ifdef PS2_GS_WIDE_TEXTURE_SLOT
            !texture_dimensions_supported(surface->texture_width,surface->texture_height)
            #else
            surface->texture_width > GS_TEXTURE_SLOT_WIDTH ||
            surface->texture_height > GS_TEXTURE_SLOT_HEIGHT
            #endif
			#endif
			)
		{
			texture_stats.world_preflight_reason = 2; /* base texture */
			texture_stats.world_preflight_width = surface->texture_width;
			texture_stats.world_preflight_height = surface->texture_height;
			texture_stats.world_preflight_textures = unique_textures;
			return 0;
		}

		#ifdef PS2_GS_WORLD_SURFACE_ATLAS
		unique_textures = 1;
		#else
		#ifdef PS2_A321R
        if (unique_textures < world_group_count &&
            world_group_roots[unique_textures] == i)
#else
        for (previous = 0; previous < i; ++previous)
			if (world_batch[previous].key == surface->key)
				break;
		if (previous == i)
#endif
			unique_textures++;
		#endif
		texture_stats.world_preflight_textures = unique_textures;

		/* Simulate the exact bounded base-texture cache before any future
		 * colour submission. This turns source validation into a deterministic
		 * upload schedule without touching GS VRAM. */
		#ifndef PS2_GS_WORLD_SURFACE_ATLAS
		texture_plan_serial++;
		for (slot = 0; slot < GS_TEXTURE_CACHE_SLOTS; ++slot)
		{
            #ifdef PS2_GS_WIDE_TEXTURE_SLOT
            if(texture_plan_keys[slot]==surface->key &&
               (texture_plan_width[slot]!=surface->texture_width ||
                texture_plan_height[slot]!=surface->texture_height)) texture_plan_keys[slot]=NULL;
            #ifdef PS2_A321R
            /* The dimensions gate above has already verified the lane. */
            if (surface->texture_width > 256 ? slot != 0 : slot == 0) continue;
            if (texture_lru < 0 || texture_plan_used[slot] < texture_plan_used[texture_lru])
                texture_lru = slot;
#else
            if(!texture_slot_fits(slot,surface->texture_width,surface->texture_height)) continue;
#endif
            #endif
			if (texture_plan_keys[slot] == surface->key)
			{
				texture_plan_used[slot] = texture_plan_serial;
				break;
			}
			if (!texture_plan_keys[slot] && texture_candidate < 0)
				texture_candidate = slot;
		}
		if (slot == GS_TEXTURE_CACHE_SLOTS)
		{
			if (texture_candidate < 0)
			{
                #ifdef PS2_GS_WIDE_TEXTURE_SLOT
                #ifdef PS2_A321R
                texture_candidate = texture_lru;
#else
                for(slot=0;slot<GS_TEXTURE_CACHE_SLOTS;slot++)
                    if(texture_slot_fits(slot,surface->texture_width,surface->texture_height) &&
                       (texture_candidate<0 || texture_plan_used[slot]<texture_plan_used[texture_candidate])) texture_candidate=slot;
#endif
                #else
				texture_candidate = 0;
				for (slot = 1; slot < GS_TEXTURE_CACHE_SLOTS; ++slot)
					if (texture_plan_used[slot] <
						texture_plan_used[texture_candidate])
						texture_candidate = slot;
                #endif
			}
			texture_plan_keys[texture_candidate] = surface->key;
            #ifdef PS2_GS_WIDE_TEXTURE_SLOT
            texture_plan_width[texture_candidate]=surface->texture_width;
            texture_plan_height[texture_candidate]=surface->texture_height;
            #endif
			texture_plan_used[texture_candidate] = texture_plan_serial;
			texture_stats.world_plan_texture_uploads++;
		}
		#else
		texture_stats.world_plan_texture_uploads = 1;
		#endif

		if (!surface->lightmap_samples && !surface->lightmap_surface)
		{
			/* NULL samples alone are legal and mean ambient-only lighting. A
			 * missing surface identity leaves no stable streaming/cache key. */
			texture_stats.world_preflight_reason = 3; /* missing lightmap source */
			texture_stats.world_preflight_width = surface->lightmap_width;
			texture_stats.world_preflight_height = surface->lightmap_height;
			return 0;
		}
		if (surface->lightmap_width <= 0 || surface->lightmap_height <= 0 ||
			surface->lightmap_width > 32 || surface->lightmap_height > 32)
		{
			texture_stats.world_preflight_reason = 4; /* dimensions */
			texture_stats.world_preflight_width = surface->lightmap_width;
			texture_stats.world_preflight_height = surface->lightmap_height;
			return 0;
		}
		#ifdef PS2_GS_DYNAMIC_LIGHTMAPS
		if (surface->lightmap_dynamic && !surface->lightmap_surface)
		#else
		if (surface->lightmap_dynamic)
		#endif
		{
			texture_stats.world_preflight_reason = 5; /* dynamic source */
			texture_stats.world_preflight_width = surface->lightmap_width;
			texture_stats.world_preflight_height = surface->lightmap_height;
			return 0;
		}
		#ifdef PS2_GS_LIGHTMAP_ALIGNED_STAGE
		/* draw_texture_transfer emits a GIF DMA REF to this payload. Each
		 * surface must therefore begin on a qword boundary; tightly packing an
		 * odd-sized lightmap (for example 7x7 RGBA) makes every later REF read
		 * from the wrong address even though the EE-side replay is complete. */
		lightmap_stage_cursor = (lightmap_stage_cursor + 3) & ~3;
		#endif
		if (lightmap_stage_cursor +
			surface->lightmap_width * surface->lightmap_height >
			GS_WORLD_LIGHTMAP_STAGE_TEXELS)
		{
			texture_stats.world_preflight_reason = 6; /* EE stage full */
			texture_stats.world_preflight_width = surface->lightmap_width;
			texture_stats.world_preflight_height = surface->lightmap_height;
			return 0;
		}

		/* Materialize every future lightmap payload while failure can still
		 * select the complete Software fallback. The bounded EE pool avoids
		 * consuming scarce GS VRAM and remains valid for the later DMA stream. */
		#ifdef PS2_GS_ATLAS_SKIP_LIGHTMAPS
		/* The base-only atlas already contains lit Software cache pixels.
		 * Keep source/dimension/capacity gates, but do not build an unused pass. */
		surface->lightmap_staged = NULL;
		lightmap_stage_cursor += surface->lightmap_width * surface->lightmap_height;
		texture_stats.world_preflight_lightmaps++;
		continue;
		#endif
#ifdef PS2_SCENE_BENCH
        unsigned lm_build_start = PS2_ScenePrepStart();
        int cache_hit;
        const uint32 *lm_pixels = scene_lightmap_payload(surface, &cache_hit);
        PS2_SceneBenchCacheSample(cache_hit);
        PS2_ScenePrepEnd(SCENE_LM_BUILD, lm_build_start);
        unsigned lm_copy_start = PS2_ScenePrepStart();
#else
        build_lightmap_probe(surface);
        const uint32 *lm_pixels = lightmap_rgba;
#endif
		surface->lightmap_staged =
			&world_lightmap_stage[lightmap_stage_cursor];
		memcpy((void *)surface->lightmap_staged, lm_pixels,
			surface->lightmap_width * surface->lightmap_height *
				sizeof(lightmap_rgba[0]));
#ifdef PS2_SCENE_BENCH
        PS2_ScenePrepEnd(SCENE_LM_COPY, lm_copy_start);
        if (ps2_scene_prep_active)
            PS2_SceneBenchLightmap(surface->lightmap_surface, surface->lightmap_samples,
                surface->lightmap_width, surface->lightmap_height, surface->ambient_light,
                surface->lightmap_dynamic, PS2_GS_WorldFullbright(),
                surface->lightmap_styles, surface->lightmap_scales);
#endif
		lightmap_stage_cursor +=
			surface->lightmap_width * surface->lightmap_height;
		texture_stats.world_stage_lightmap_texels = lightmap_stage_cursor;

		/* Lightmaps cannot all remain resident in the eight-slot cache on a
		 * normal Quake scene. Simulate its LRU and state matching now, so every
		 * upload needed by a future atomic colour pass is known before drawing. */
		lightmap_key = lightmap_surface_key(surface);
		lightmap_plan_serial++;
		for (slot = 0; slot < lightmap_plan_slots; ++slot)
		{
			gs_lightmap_plan_slot_t *planned = &lightmap_plan[slot];
#ifdef PS2_A321R
            if (planned->last_used < lightmap_plan[lightmap_lru].last_used)
                lightmap_lru = slot;
#endif
			if (planned->key == lightmap_key)
			{
				if (!surface->lightmap_dynamic &&
					planned->width == surface->lightmap_width &&
					planned->height == surface->lightmap_height &&
					planned->ambient_light == surface->ambient_light &&
					!memcmp(planned->scales, surface->lightmap_scales,
						sizeof(planned->scales)))
				{
					planned->last_used = lightmap_plan_serial;
					break;
				}
				if (lightmap_candidate < 0)
					lightmap_candidate = slot;
				continue;
			}
			if (!planned->key && lightmap_candidate < 0)
				lightmap_candidate = slot;
		}
		if (slot == lightmap_plan_slots)
		{
			if (lightmap_candidate < 0)
			{
				#ifdef PS2_A321R
                lightmap_candidate = lightmap_lru;
#else
                lightmap_candidate = 0;
                for (slot = 1; slot < lightmap_plan_slots; ++slot)
					if (lightmap_plan[slot].last_used <
						lightmap_plan[lightmap_candidate].last_used)
						lightmap_candidate = slot;
#endif
			}
			gs_lightmap_plan_slot_t *planned =
				&lightmap_plan[lightmap_candidate];
			planned->key = lightmap_key;
			planned->last_used = lightmap_plan_serial;
			planned->width = surface->lightmap_width;
			planned->height = surface->lightmap_height;
			memcpy(planned->scales, surface->lightmap_scales,
				sizeof(planned->scales));
			planned->ambient_light = surface->ambient_light;
			texture_stats.world_plan_lightmap_uploads++;
			texture_stats.world_plan_lightmap_texels +=
				surface->lightmap_width * surface->lightmap_height;
		}
		texture_stats.world_preflight_lightmaps++;
	}

	texture_stats.world_preflight_textures = unique_textures;
	/* Dry-replay the exact staged sequence before declaring the layer ready.
	 * Reading every texel catches stale, discontinuous, or truncated payloads
	 * while Software can still retain complete colour ownership. */
	#ifndef PS2_GS_ATLAS_SKIP_LIGHTMAPS
	{
		int replay_cursor = 0;
		uint32 checksum = 2166136261u;
		for (i = 0; i < world_batch_count; ++i)
		{
			gs_world_batch_surface_t *surface = &world_batch[i];
			int texels = surface->lightmap_width * surface->lightmap_height;
			int texel;
			#ifdef PS2_GS_LIGHTMAP_ALIGNED_STAGE
			replay_cursor = (replay_cursor + 3) & ~3;
			#endif
			if (surface->lightmap_staged !=
				&world_lightmap_stage[replay_cursor] || texels <= 0 ||
				replay_cursor + texels > lightmap_stage_cursor)
			{
				texture_stats.world_preflight_reason = 7; /* replay mismatch */
				texture_stats.world_preflight_width = surface->lightmap_width;
				texture_stats.world_preflight_height = surface->lightmap_height;
				return 0;
			}
			for (texel = 0; texel < texels; ++texel)
			{
				checksum ^= surface->lightmap_staged[texel];
				checksum *= 16777619u;
			}
			replay_cursor += texels;
			texture_stats.world_replay_lightmap_uploads++;
		}
		if (replay_cursor != lightmap_stage_cursor)
		{
			texture_stats.world_preflight_reason = 7; /* replay mismatch */
			return 0;
		}
		texture_stats.world_replay_lightmap_texels = replay_cursor;
		texture_stats.world_replay_lightmap_checksum = checksum;
	}
	#endif
	texture_stats.world_preflight_reason = 0;
	return 1;
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_WorldResourcePreflight
static int PS2_GS_WorldResourcePreflight(void)
{
    PS2_WABegin(WA_PREFLIGHT);
    int result = PS2_GS_WorldResourcePreflight_wa_raw();
    PS2_WAEnd();
    return result;
}
#endif


#ifdef PS2_GS_LIGHTMAP_UPLOAD_ONCE
static int world_lightmap_stream_ready(void)
{
    int cursor=0, i;
    if (!lightmap_cache_ready || lightmap_cache_slot_count<=0 ||
        !lightmap_cache[0].address ||
        texture_stats.world_replay_lightmap_uploads!=world_batch_count)
        goto rejected;
    for(i=0;i<world_batch_count;i++) {
        const gs_world_batch_surface_t *surface=&world_batch[i];
        int texels;
        if(!lightmap_surface_eligible(surface)) goto rejected;
        texels=surface->lightmap_width*surface->lightmap_height;
        cursor=(cursor+3)&~3;
        if(cursor+texels>GS_WORLD_LIGHTMAP_STAGE_TEXELS ||
            surface->lightmap_staged!=&world_lightmap_stage[cursor]) goto rejected;
        cursor+=texels;
    }
    if(cursor!=texture_stats.world_stage_lightmap_texels ||
        cursor!=texture_stats.world_replay_lightmap_texels) goto rejected;
    return 1;
rejected:
    texture_stats.world_preflight_reason=8;
    return 0;
}
#endif

#ifdef PS2_WORLD_STAGE_AUDIT
#define PS2_GS_WorldResourceResidency PS2_GS_WorldResourceResidency_wa_raw
#endif
static int PS2_GS_WorldResourceResidency(void)
{
	int i;

	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	if (!world_surface_atlas_ready || world_surface_atlas_used_height <= 0 ||
		world_surface_atlas_used_height > GS_WORLD_SURFACE_ATLAS_HEIGHT)
	{
		texture_stats.world_preflight_reason = 8;
		return 0;
	}
	texture_stats.world_resident_textures = 1;
	#elif defined(PS2_GS_WORLD_SURFACE_CACHE)
	/* Surface-cache entries are unique per visible face and can exceed the
	 * 24-slot cache. Execute the preflighted stream now instead of requiring
	 * impossible simultaneous residency; every later draw touch has the same
	 * bounded inputs and cannot fail after the atomic colour decision. */
	#ifdef PS2_A321R
    for (i = 0; i < world_group_count; ++i)
#else
    for (i = 0; i < world_batch_count; ++i)
#endif
    {
#ifdef PS2_A321R
        gs_world_batch_surface_t *surface = &world_batch[world_group_roots[i]];
#else
        gs_world_batch_surface_t *surface = &world_batch[i];
        int previous;
		for (previous = 0; previous < i; ++previous)
			if (world_batch[previous].key == surface->key)
				break;
		if (previous != i)
            continue;
#endif
		#ifdef PS2_GS_WORLD_SURFACE_DEFER
		if (!surface->key || !surface->texture_pixels ||
			surface->texture_width <= 0 || surface->texture_height <= 0 ||
			#ifdef PS2_GS_WIDE_TEXTURE_SLOT
            !texture_dimensions_supported(surface->texture_width,surface->texture_height)
            #else
            surface->texture_width > GS_TEXTURE_SLOT_WIDTH ||
            surface->texture_height > GS_TEXTURE_SLOT_HEIGHT
            #endif
            )
		#else
		if (PS2_GS_TextureCacheTouch(surface->key,
			surface->texture_width, surface->texture_height,
			surface->texture_pixels) < 0)
		#endif
		{
			texture_stats.world_preflight_reason = 8;
			texture_stats.world_preflight_width = surface->texture_width;
			texture_stats.world_preflight_height = surface->texture_height;
			return 0;
		}
		texture_stats.world_resident_textures++;
	}
	#else
	/* Software's surface pass has already touched every base texture. Require
	 * complete simultaneous residency before a later whole-layer colour switch;
	 * do not add a second base-texture upload pass here. */
	for (i = 0; i < world_batch_count; ++i)
	{
		gs_world_batch_surface_t *surface = &world_batch[i];
		int previous;
		int slot;
		for (previous = 0; previous < i; ++previous)
			if (world_batch[previous].key == surface->key)
				break;
		if (previous != i)
			continue;
		for (slot = 0; slot < GS_TEXTURE_CACHE_SLOTS; ++slot)
			if (texture_cache[slot].key == surface->key &&
				texture_cache[slot].width == surface->texture_width &&
				texture_cache[slot].height == surface->texture_height)
				break;
		if (slot == GS_TEXTURE_CACHE_SLOTS)
		{
			texture_stats.world_preflight_reason = 8; /* residency mismatch */
			texture_stats.world_preflight_width = surface->texture_width;
			texture_stats.world_preflight_height = surface->texture_height;
			return 0;
		}
		texture_stats.world_resident_textures++;
	}
	if (texture_stats.world_resident_textures !=
		texture_stats.world_preflight_textures)
	{
		texture_stats.world_preflight_reason = 8; /* residency mismatch */
		return 0;
	}
	#endif

	#ifdef PS2_GS_LIGHTMAP_CACHE
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	/* Exact surface-cache pixels already contain Software lighting and the
	 * separate GS lightmap layer is disabled. Preflight built and replayed every
	 * payload; residency must not issue dozens of transfers that no draw uses. */
	for (i = 0; i < world_batch_count; ++i)
	{
		if (!lightmap_surface_eligible(&world_batch[i]) ||
			#ifdef PS2_GS_ATLAS_SKIP_LIGHTMAPS
			world_batch[i].lightmap_staged != NULL)
			#else
			!world_batch[i].lightmap_staged)
			#endif
		{
			texture_stats.world_preflight_reason = 8;
			texture_stats.world_preflight_width =
				world_batch[i].lightmap_width;
			texture_stats.world_preflight_height =
				world_batch[i].lightmap_height;
			return 0;
		}
	}
    #elif defined(PS2_GS_LIGHTMAP_UPLOAD_ONCE)
    /* The draw stream overwrites slot zero immediately before every use.
     * Dry replay plus fixed destination validation suffice; uploading the
     * entire stream here cannot provide residency for the later draw. */
    if(!world_lightmap_stream_ready()) return 0;
	#else
	/* Start from the same empty LRU state used by the dry schedule, then execute
	 * every staged upload into the already allocated eight-slot GS cache. No
	 * framebuffer register or colour primitive is submitted by this pass. */
	for (i = 0; i < lightmap_cache_slot_count; ++i)
	{
		lightmap_cache[i].key = NULL;
		lightmap_cache[i].last_used = 0;
	}
	lightmap_use_serial = 0;
	for (i = 0; i < world_batch_count; ++i)
	{
		if (!lightmap_surface_eligible(&world_batch[i]) ||
			!lightmap_cache_touch(&world_batch[i]))
		{
			texture_stats.world_preflight_reason = 8; /* residency mismatch */
			texture_stats.world_preflight_width = world_batch[i].lightmap_width;
			texture_stats.world_preflight_height = world_batch[i].lightmap_height;
			return 0;
		}
	}
	if (texture_stats.world_upload_lightmap_uploads !=
			texture_stats.world_plan_lightmap_uploads ||
		texture_stats.world_upload_lightmap_texels !=
			texture_stats.world_plan_lightmap_texels)
	{
		texture_stats.world_preflight_reason = 8; /* residency mismatch */
		return 0;
	}
	#endif
	#endif
	return 1;
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef PS2_GS_WorldResourceResidency
static int PS2_GS_WorldResourceResidency(void)
{
    PS2_WABegin(WA_RESIDENCY);
    int result = PS2_GS_WorldResourceResidency_wa_raw();
    PS2_WAEnd();
    return result;
}
#endif


#ifdef PS2_GS_NATIVE_SKY
static int PS2_GS_SkyPreflight(void)
{
 sky_frame_prepared=0;
 if(!sky_triangle_count)return 1;
 if(!sky_texture_ready)return 0;
 R_GenSkyTile(sky_tile);
 #ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(2,
 #else
 upload_image(
 #endif
 sky_texture,128,GS_PSM_8,128,128,sky_tile,sizeof(sky_tile));
 sky_frame_prepared=1;
 return 1;
}
#endif

void PS2_GS_WorldFrameFinalize(void)
{
	/* A56 validates ordinary BSP and visible brush-model surfaces as one atomic
	 * colour layer. Other scene classes retain separate promotion gates. */
	texture_stats.world_frame_ready = 0;
	#ifdef PS2_GS_GLQUAKE_DEBUG
	if (PS2_GS_WorldDebugMode() == 1)
	{
		texture_stats.world_frame_reason = 7; /* requested Software reference */
		return;
	}
	#endif
	if (texture_stats.world_candidates <= 0)
	{
		texture_stats.world_frame_reason = 1; /* empty */
		return;
	}
	if (texture_stats.world_dropped > 0)
	{
		texture_stats.world_frame_reason = 3; /* capacity */
		return;
	}
	if (texture_stats.world_rejected > 0
		#ifdef PS2_GS_BRUSH_COLOR_COMPARE
		|| texture_stats.brush_capture_rejected > 0
		#endif
		)
	{
		texture_stats.world_frame_reason = 2; /* unsupported */
#ifdef PS2_SCENE_BENCH
        ps2_hall_audit.scene_reject = 1;
#endif
		return;
	}
	if (texture_stats.world_queued != texture_stats.world_candidates)
	{
		texture_stats.world_frame_reason = 4; /* accounting mismatch */
		return;
	}
	#ifdef PS2_GS_DIRECT_POLY_WORLD
	if (alias_probe_frame_failed)
	{
		/* Direct world frames have no authoritative Software Z buffer. Never
		 * present one unless every visible alias triangle obtained a GS owner. */
		texture_stats.world_frame_reason = 2; /* unsupported entity */
#ifdef PS2_A305P
		ap_row[AP_ALIAS_FAIL] = 1;
#endif
#ifdef PS2_SCENE_BENCH
        ps2_hall_audit.scene_reject = 2;
#endif
		return;
	}
	#endif
	/* A89D: complete colour used to draw every queued polygon even though the
	 * existing span/clip audit marked many of them unsafe for the shared depth
	 * bridge. Those full polygons are the close-up brown canvases. Until exact
	 * GS coverage exists, one unsafe ordinary BSP face invalidates GC1. */
	if (texture_stats.world_depth_skipped > 0 ||
		texture_stats.world_depth_queued != texture_stats.world_queued)
	{
		texture_stats.world_frame_reason = 2; /* unsafe coverage */
#ifdef PS2_SCENE_BENCH
        ps2_hall_audit.scene_reject = 3;
#endif
		return;
	}
	#ifdef PS2_GS_BRUSH_COLOR_COMPARE
	if (texture_stats.brush_capture_ready !=
		texture_stats.brush_capture_candidates ||
		world_batch_count
		#ifdef PS2_GS_TURBULENT_DEPTH_FIX
			+ turbulent_surface_count
		#endif
			!= texture_stats.world_queued +
			texture_stats.brush_capture_ready)
	{
		texture_stats.world_frame_reason = 4; /* accounting mismatch */
		return;
	}
	#endif
	if (!PS2_GS_WorldResourcePreflight())
	{
		texture_stats.world_frame_reason = 5; /* resource preflight */
		return;
	}
    #ifdef PS2_GS_NATIVE_SKY
    if (!PS2_GS_SkyPreflight())
    {
        PS2_WORLD_FORCE(WFR_SKY);
        texture_stats.world_frame_reason=5;
        return;
    }
    #endif
	if (!PS2_GS_WorldResourceResidency())
	{
		texture_stats.world_frame_reason = 6; /* resource residency */
		return;
	}
	texture_stats.world_frame_ready = 1;
	texture_stats.world_frame_reason = 0;
}

#ifdef PS2_WORLD_COST_PROFILE
int PS2_GS_WorldFailureClass(void)
{
	/* Preserve finalize's primary reason, rather than counting overlapping
	 * blockers. ForceSoftware shares the dropped counter with capacity. */
	switch (texture_stats.world_frame_reason)
	{
	case 3: return 0; /* dropped or explicitly forced software */
	case 2:
		if (texture_stats.world_rejected) return 1;
		if (texture_stats.brush_capture_rejected) return 2;
		if (alias_probe_frame_failed) return 3;
		if (texture_stats.world_depth_skipped ||
			texture_stats.world_depth_queued != texture_stats.world_queued) return 4;
		return 8;
	case 4: return 5;
	case 5: return 6;
	case 6: return 7;
	default: return 8;
	}
}
#endif
int PS2_GS_WorldFrameColourReady(void)
{
	#ifdef PS2_GS_GLQUAKE_DEBUG
	/* Reject the direct scene as a whole, so lazy/deferred Software colour is
	 * resolved before upload and native passes cannot paint over the reference. */
	if (PS2_GS_WorldDebugMode() == 1)
		return 0;
	#endif
	return texture_stats.world_frame_ready &&
		texture_stats.world_frame_reason == 0 &&
		texture_stats.world_preflight_reason == 0;
}

int PS2_GS_WorldColourOwnershipAllowed(void)
{
	#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
	#ifdef PS2_GS_WORLD_SOFTWARE_UNDERLAY
	/* The CPU is already walking exact visible spans to produce authoritative
	 * alias depth. Keep their colour as a matching underlay, so GS T-junction
	 * coverage cannot expose an uninitialised pixel between BSP polygons. */
	if (software_depth_required)
		return 0;
	#endif
	return world_colour_ownership_allowed;
	#else
	return 0;
	#endif
}

void PS2_GS_WorldColourOwnershipUsed(void)
{
	#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
	world_colour_ownership_used = 1;
	#endif
}

int PS2_GS_WorldColourOwnershipPresentable(int direct_scene)
{
	#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
	return !world_colour_ownership_used ||
		(direct_scene && PS2_GS_WorldFrameColourReady());
	#else
	(void)direct_scene;
	return 1;
	#endif
}

void PS2_GS_WorldFrameForceSoftware(void)
{
	#ifdef PS2_WORLD_FORCE_PROFILE
	world_failure_note(WFR_GENERIC, 2);
	#endif
	texture_stats.world_dropped++;
	texture_stats.world_frame_ready = 0;
	texture_stats.world_frame_reason = 3;
}

const unsigned char *PS2_GS_WorldBatchLastStagedPixels(
	int *width, int *height)
{
	gs_world_batch_surface_t *surface;
	if (world_batch_count <= 0)
		return NULL;
	surface = &world_batch[world_batch_count - 1];
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	if (width)
		*width = surface->atlas_source_width;
	if (height)
		*height = surface->atlas_source_height;
	#else
	if (width)
		*width = surface->texture_width;
	if (height)
		*height = surface->texture_height;
	#endif
	return surface->texture_pixels;
}
#else
int PS2_GS_WorldBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe)
{
	(void)texture_slot; (void)texture_key; (void)texture_width;
	(void)texture_height; (void)texture_pixels; (void)vertices;
	(void)lightmap_width; (void)lightmap_height; (void)lightmap_samples;
	(void)lightmap_styles; (void)lightmap_scales; (void)ambient_light;
	(void)lightmap_dynamic;
	(void)lightmap_surface;
	(void)vertex_count;
	(void)clipped;
	(void)depth_safe;
	return 0;
}
int PS2_GS_BrushBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe)
{
	(void)texture_slot; (void)texture_key; (void)texture_width;
	(void)texture_height; (void)texture_pixels; (void)vertices;
	(void)lightmap_width; (void)lightmap_height; (void)lightmap_samples;
	(void)lightmap_styles; (void)lightmap_scales; (void)ambient_light;
	(void)lightmap_dynamic; (void)lightmap_surface; (void)vertex_count;
	(void)clipped; (void)depth_safe;
	return 0;
}
int PS2_GS_BrushSpanBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	const struct espan_s *spans, int mip_level,
	float s_offset, float t_offset,
	float sdivz_step_u, float sdivz_step_v, float sdivz_origin,
	float tdivz_step_u, float tdivz_step_v, float tdivz_origin,
	float zi_step_u, float zi_step_v, float zi_origin,
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t)
{
	(void)texture_slot; (void)texture_key; (void)texture_width;
	(void)texture_height; (void)texture_pixels; (void)lightmap_width;
	(void)lightmap_height; (void)lightmap_samples; (void)lightmap_styles;
	(void)lightmap_scales; (void)ambient_light; (void)lightmap_dynamic;
	(void)lightmap_surface; (void)vertices; (void)vertex_count;
	(void)clipped; (void)spans; (void)mip_level;
	(void)s_offset; (void)t_offset;
	(void)sdivz_step_u; (void)sdivz_step_v; (void)sdivz_origin;
	(void)tdivz_step_u; (void)tdivz_step_v; (void)tdivz_origin;
	(void)zi_step_u; (void)zi_step_v; (void)zi_origin;
	(void)s_adjust; (void)t_adjust; (void)texture_min_s; (void)texture_min_t;
	return 0;
}
int PS2_GS_WorldSpanBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	const struct espan_s *spans, int mip_level,
	float s_offset, float t_offset,
	float sdivz_step_u, float sdivz_step_v, float sdivz_origin,
	float tdivz_step_u, float tdivz_step_v, float tdivz_origin,
	float zi_step_u, float zi_step_v, float zi_origin,
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t)
{
	(void)texture_slot; (void)texture_key; (void)texture_width;
	(void)texture_height; (void)texture_pixels; (void)lightmap_width;
	(void)lightmap_height; (void)lightmap_samples; (void)lightmap_styles;
	(void)lightmap_scales; (void)ambient_light; (void)lightmap_dynamic;
	(void)lightmap_surface; (void)vertices; (void)vertex_count;
	(void)clipped; (void)spans; (void)mip_level;
	(void)s_offset; (void)t_offset;
	(void)sdivz_step_u; (void)sdivz_step_v; (void)sdivz_origin;
	(void)tdivz_step_u; (void)tdivz_step_v; (void)tdivz_origin;
	(void)zi_step_u; (void)zi_step_v; (void)zi_origin;
	(void)s_adjust; (void)t_adjust; (void)texture_min_s; (void)texture_min_t;
	return 0;
}
void PS2_GS_WorldBatchCandidate(void) {}
void PS2_GS_WorldBatchReject(void) {}
void PS2_GS_WorldBatchClipReject(void) {}
void PS2_GS_WorldBatchNearReject(void) {}
void PS2_GS_WorldBatchRangeReject(void) {}
void PS2_GS_WorldBatchUVReject(void) {}
void PS2_GS_WorldFrameFinalize(void) {}
int PS2_GS_WorldFrameColourReady(void) { return 0; }
int PS2_GS_WorldColourOwnershipAllowed(void) { return 0; }
void PS2_GS_WorldColourOwnershipUsed(void) {}
int PS2_GS_WorldColourOwnershipPresentable(int direct_scene)
{
	(void)direct_scene;
	return 1;
}
void PS2_GS_WorldFrameForceSoftware(void) {}
const unsigned char *PS2_GS_WorldBatchLastStagedPixels(
	int *width, int *height)
{
	if (width) *width = 0;
	if (height) *height = 0;
	return NULL;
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
		GS_SET_TEX0(slot->address >> 6,
            #ifdef PS2_GS_WIDE_TEXTURE_SLOT
            texture_slot_width((int)(slot-texture_cache)) / 64,
            #else
            GS_TEXTURE_SLOT_WIDTH / 64,
            #endif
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
#ifdef PS2_SCENE_BENCH
    PS2_SceneLightmapCacheReset();
    PS2_SceneTextureCacheReset();
#endif
#ifdef PS2_GS_WORLD_CACHE_PROTECT
    end_world_cache_policy();
    world_cache_hits = world_cache_misses = world_cache_avoids = 0;
    world_cache_last_hits = world_cache_last_misses = world_cache_last_avoids = 0;
#endif
#ifdef PS2_GS_REFRESH_UPLOAD_ONCE
    refresh_upload_skips = refresh_upload_last_skips = 0;
#endif
#ifdef PS2_GS_LIGHTMAP_PAGES
    world_lm_pages_ready = 0; world_lm_page_resident = -1;
#endif
	int i;

	for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
	{
		texture_cache[i].key = NULL;
		texture_cache[i].last_used = 0;
	}
	memset(&texture_stats, 0, sizeof(texture_stats));
	#ifdef PS2_WORLD_FORCE_PROFILE
	world_failure_detail = world_failure_mask = 0;
#ifdef PS2_WORLD_SURFACE_PROFILE
 world_surface_failure = 0;
#endif
	#endif
	#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
	world_colour_ownership_allowed = 0;
	world_colour_ownership_used = 0;
	#endif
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
#ifdef PS2_GS_WORLD_CACHE_PROTECT
    end_world_cache_policy();
#endif
#ifdef PS2_GS_LIGHTMAP_PAGES
    world_lm_pages_ready = 0; world_lm_page_resident = -1;
#endif
    #ifdef PS2_GS_NATIVE_SKY
    sky_triangle_count=sky_frame_prepared=0;
    #endif
	#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
	/* A92O uses the last fully validated frame as a prediction for the next
	 * one. If that prediction fails, presentation keeps the previous front
	 * buffer and the following frame automatically returns to full Software. */
	world_colour_ownership_allowed = PS2_GS_WorldFrameColourReady();
	world_colour_ownership_used = 0;
	#endif
	#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	int brush_entities = texture_stats.brush_entities;
	int brush_entities_visible = texture_stats.brush_entities_visible;
	int brush_surfaces = texture_stats.brush_surfaces;
	int brush_capture_candidates = texture_stats.brush_capture_candidates;
	int brush_capture_ready = texture_stats.brush_capture_ready;
	int brush_capture_rejected = texture_stats.brush_capture_rejected;
	int brush_capture_vertices = texture_stats.brush_capture_vertices;
	unsigned int brush_capture_checksum = texture_stats.brush_capture_checksum;
	int brush_span_surfaces = texture_stats.brush_span_surfaces;
	int brush_span_fragments = texture_stats.brush_span_fragments;
	#endif
	#ifdef PS2_GS_LIGHTMAP_CACHE
	lightmap_cache_frame_hits = 0;
	lightmap_cache_frame_uploads = 0;
	#endif
	memset(&texture_stats, 0, sizeof(texture_stats));
    #ifdef PS2_GS_UPLOAD_AUDIT
    PS2_GS_UploadAuditBeginSegment();
    #endif
	#ifdef PS2_WORLD_FORCE_PROFILE
	world_failure_detail = world_failure_mask = 0;
#ifdef PS2_WORLD_SURFACE_PROFILE
 world_surface_failure = 0;
#endif
	#endif
	#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	/* D_DrawSurfaces can begin one or more GS texture-cache segments after
	 * R_DrawBEntitiesOnList has already inventoried the frame's brush models.
	 * Keep the diagnostics lifetime tied to the Quake frame, not to a segment. */
	texture_stats.brush_entities = brush_entities;
	texture_stats.brush_entities_visible = brush_entities_visible;
	texture_stats.brush_surfaces = brush_surfaces;
	texture_stats.brush_capture_candidates = brush_capture_candidates;
	texture_stats.brush_capture_ready = brush_capture_ready;
	texture_stats.brush_capture_rejected = brush_capture_rejected;
	texture_stats.brush_capture_vertices = brush_capture_vertices;
	texture_stats.brush_capture_checksum = brush_capture_checksum;
	texture_stats.brush_span_surfaces = brush_span_surfaces;
	texture_stats.brush_span_fragments = brush_span_fragments;
	#endif
#ifdef PS2_GS_WORLD_COLOR_COMPARE
	/* Direct BSP colour is submitted later in VID_Update, after diagnostics.
	 * Publish the last completed pass so the overlay audits actual GIF output
	 * instead of only the current frame's preflight plan. */
	texture_stats.world_colour_active = world_colour_last_active;
	texture_stats.world_colour_surfaces = world_colour_last_surfaces;
	texture_stats.world_colour_surfaces_expected =
		world_colour_last_surfaces_expected;
	texture_stats.world_colour_lightmaps = world_colour_last_lightmaps;
	texture_stats.world_colour_lightmaps_expected =
		world_colour_last_lightmaps_expected;
#endif
#ifdef PS2_GS_ALIAS_PROBE
	alias_probe_triangle_count = 0;
	#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
	viewmodel_capture_complete = 0;
	viewmodel_gs_colour_owner = 0;
	#endif
	alias_probe_model_count = 0;
	alias_probe_current_model = -1;
	alias_probe_frame_failed = 0;
#endif
#ifdef PS2_GS_SPRITE_DIRECT
	sprite_model_count = 0;
	sprite_vertex_count = 0;
#endif
#ifdef PS2_GS_PARTICLE_DIRECT
	particle_count = 0;
#endif
#ifdef PS2_GS_TURBULENT_DIRECT
	turbulent_surface_count = 0;
#ifdef PS2_GS_TURBULENT_SPANS
	turbulent_span_count = 0;
#endif
#endif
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
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	world_surface_atlas_x = 0;
	world_surface_atlas_y = 0;
	world_surface_atlas_row_height = 0;
	world_surface_atlas_used_height = 0;
	#endif
	#ifdef PS2_GS_WORLD_SURFACE_CACHE
	world_surface_stage_cursor = 0;
	#endif
	#ifdef PS2_GS_BRUSH_SPAN_CLIP
	brush_span_fragment_count = 0;
	#endif
#endif
#ifdef PS2_GS_WORLD_PROBE
	memset(&world_probe, 0, sizeof(world_probe));
	world_probe.slot = -1;
#endif
}

#ifdef PS2_GS_SPRITE_DIRECT
static int alias_texture_extent(int size, int minimum);

int PS2_GS_SpriteCapture(const void *pixels, int width, int height,
	const ps2_gs_sprite_vertex_t *vertices, int vertex_count)
{
	gs_sprite_model_t *sprite;
	texture_stats.sprite_models++;
	if (!pixels || !vertices || width <= 0 || height <= 0 ||
		width > GS_ALIAS_TEXTURE_WIDTH || height > GS_ALIAS_TEXTURE_HEIGHT ||
		vertex_count < 3 || vertex_count > 255 ||
		sprite_model_count >= GS_SPRITE_MAX_MODELS ||
		sprite_vertex_count + vertex_count > GS_SPRITE_MAX_VERTICES
		#ifdef PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX
		|| !alias_texture_ready
		#endif
		)
	{
		texture_stats.sprite_dropped++;
		#ifdef PS2_GS_DIRECT_POLY_WORLD
		/* A direct-world frame has no complete Software entity fallback.  Hold
		 * the frame if a visible sprite could not obtain a bounded GS owner. */
		alias_probe_frame_failed = 1;
#ifdef PS2_SCENE_BENCH
        if (sprite_model_count >= GS_SPRITE_MAX_MODELS)
            scene_entity_failure(ENTITY_FAIL_SPRITE_MODELS, sprite_model_count, GS_SPRITE_MAX_MODELS);
        else if (vertex_count > 0 && sprite_vertex_count + vertex_count > GS_SPRITE_MAX_VERTICES)
            scene_entity_failure(ENTITY_FAIL_SPRITE_VERTICES, sprite_vertex_count, GS_SPRITE_MAX_VERTICES);
#ifdef PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX
        else if (!alias_texture_ready)
            scene_entity_failure(ENTITY_FAIL_SPRITE_TEXTURE, 0, 0);
#endif
        else
            scene_entity_failure(ENTITY_FAIL_SPRITE_INPUT, sprite_vertex_count, GS_SPRITE_MAX_VERTICES);
#endif
		#endif
		return 0;
	}
	sprite = &sprite_models[sprite_model_count++];
	sprite->pixels = pixels;
	sprite->width = width;
	sprite->height = height;
	sprite->first_vertex = sprite_vertex_count;
	sprite->vertex_count = vertex_count;
	memcpy(&sprite_vertices[sprite_vertex_count], vertices,
		vertex_count * sizeof(vertices[0]));
	sprite_vertex_count += vertex_count;
	texture_stats.sprite_triangles += vertex_count - 2;
	return 1;
}

#ifdef PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX
void PS2_GS_SpriteFrameFinalize(int software_overlay_active)
{
	#ifdef PS2_GS_DIRECT_POLY_WORLD
	#ifndef PS2_GS_ALIAS_VISIBILITY_MASK
	if (software_overlay_active && sprite_model_count > 0)
	{
		/* Software-owned clipped alias fragments have colour but no matching GS
		 * depth.  Mixing them with a later direct sprite would make draw order,
		 * rather than scene depth, decide the overlap.  Hold this direct frame and
		 * let the established complete Software recovery frame own the mixture. */
		alias_probe_frame_failed = 1;
#ifdef PS2_SCENE_BENCH
        scene_entity_failure(ENTITY_FAIL_SPRITE_OVERLAY, sprite_model_count, GS_SPRITE_MAX_MODELS);
#endif
	}
	#endif
	#else
	(void)software_overlay_active;
	#endif
}
#endif

void PS2_GS_SpriteDirectDraw(void)
{
	int model_index;
	if (!sprite_model_count || !alias_texture_ready)
		return;

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 5, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, xyoffset_1,
		#ifdef PS2_GS_ALIAS_WORLD_XYOFFSET
		GS_XYOFFSET(2048 << 4, 2048 << 4));
		#else
		GS_XYOFFSET(0, 0));
		#endif
	GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(1, 6, 0, 0, 0, 0, 1, 2));
	SEND_GS_PACKET(gs_dma_buf);

	for (model_index = 0; model_index < sprite_model_count; ++model_index)
	{
		gs_sprite_model_t *sprite = &sprite_models[model_index];
		int texture_width = alias_texture_extent(sprite->width, 64);
		int texture_height = alias_texture_extent(sprite->height, 1);
		int triangle;
		memcpy(alias_texture_upload_data, sprite->pixels,
			sprite->width * sprite->height);
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(5,
 #else
 upload_image(
 #endif
 alias_texture, texture_width, GS_PSM_8,
			sprite->width, sprite->height, alias_texture_upload_data,
			sprite->width * sprite->height);

		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 7, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(alias_texture >> 6, texture_width / 64, GS_PSM_8,
				texture_log2(texture_width), texture_log2(texture_height),
				1, 1, alias_texture_clut >> 6, GS_PSM_32, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(2, 2, 0, sprite->width - 1, 0, sprite->height - 1));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 1, 1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
		SEND_GS_PACKET(gs_dma_buf);

		for (triangle = 1; triangle < sprite->vertex_count - 1; ++triangle)
		{
			int indices[3] = {0, triangle, triangle + 1};
			int corner;
			BEGIN_GS_PACKET(gs_dma_buf);
			GIF_TAG_AD(gs_dma_buf, 9, 1, 0, 0, 0);
			for (corner = 0; corner < 3; ++corner)
			{
				ps2_gs_sprite_vertex_t *vertex = &sprite_vertices[
					sprite->first_vertex + indices[corner]];
				float q = vertex->inverse_z;
				/* ST coordinates are normalized against the dimensions encoded in
				 * TEX0, not the smaller source frame.  Non-power-of-two explosion
				 * frames otherwise sample the padded part of the shared texture. */
				GIF_DATA_AD(gs_dma_buf, st, pack_st(
					vertex->s / texture_width * q,
					vertex->t / texture_height * q));
				GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(q));
				GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(
					(uint16)(vertex->x * 16.0f),
					(uint16)(vertex->y * 16.0f), world_depth(q)));
			}
			SEND_GS_PACKET(gs_dma_buf);
		}
	}
}
#endif

#ifdef PS2_GS_PARTICLE_DIRECT
int PS2_GS_ParticleCapture(int x, int y, int width, int height,
	float inverse_z, int color)
{
	gs_particle_t *particle;
	if (x < 0 || y < 0 || width <= 0 || height <= 0 ||
		x + width > (int)frame_width || y + height > (int)max_y + 1 ||
		inverse_z <= 0.0f || color < 0 || color > 255 ||
		particle_count >= GS_PARTICLE_MAX)
	{
		texture_stats.particles_dropped++;
		#ifdef PS2_GS_PARTICLE_DIRECT_FRAME_FIX
		#ifdef PS2_GS_DIRECT_POLY_WORLD
		/* A direct-world frame has no complete Software particle fallback.
		 * Reject the whole frame if a visible particle cannot obtain GS ownership. */
		alias_probe_frame_failed = 1;
#ifdef PS2_SCENE_BENCH
        scene_entity_failure(particle_count >= GS_PARTICLE_MAX ? ENTITY_FAIL_PARTICLE_QUEUE : ENTITY_FAIL_PARTICLE_INPUT,
            particle_count, GS_PARTICLE_MAX);
#endif
		#endif
		#endif
		return 0;
	}
	particle = &particles[particle_count++];
	particle->x = x;
	particle->y = y;
	particle->width = width;
	particle->height = height;
	particle->color = color;
	particle->inverse_z = inverse_z;
	texture_stats.particles++;
	return 1;
}

void PS2_GS_ParticleDirectDraw(void)
{
	int first;
	if (!particle_count)
		return;
	for (first = 0; first < particle_count; first += 48)
	{
		int count = particle_count - first;
		int i;
		if (count > 48)
			count = 48;
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 6 + count * 3, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, frame_1,
			GS_FRAME(frame_buffer[draw_buffer] >> 11,
				frame_width / 64, frame_psm, 0));
		GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
		GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
		GIF_DATA_AD(gs_dma_buf, zbuf_1,
			GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0));
		GIF_DATA_AD(gs_dma_buf, test_1,
			GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0));
		for (i = 0; i < count; ++i)
		{
			gs_particle_t *particle = &particles[first + i];
			uint32 z = world_depth(particle->inverse_z);
			uint32 color = alias_texture_clut_data[
				(particle->color & ~0x18) |
				((particle->color & 0x08) << 1) |
				((particle->color & 0x10) >> 1)];
			GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(
				color & 255, (color >> 8) & 255,
				(color >> 16) & 255, 128, 0));
			GIF_DATA_AD(gs_dma_buf, xyz2,
				GS_XYZ2(particle->x << 4, particle->y << 4, z));
			GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(
				(particle->x + particle->width) << 4,
				(particle->y + particle->height) << 4, z));
		}
		SEND_GS_PACKET(gs_dma_buf);
	}
}
#endif

#ifdef PS2_GS_TURBULENT_DIRECT
#ifdef PS2_GS_TURBULENT_SPANS
int PS2_GS_TurbulentSpanBegin(const unsigned char *pixels, const float *planes)
{
	gs_turbulent_surface_t *surface;
	int i;
	PS2_GS_WorldBatchCandidate();
	for (i = 0; i < 9; ++i)
		if (!isfinite(planes[i]))
		{
			PS2_WATER_FAILURE(WATER_FAIL_STQ);
			PS2_WORLD_FORCE(WFR_WATER);
			return 0;
		}
	if (!pixels || !turbulent_texture_ready ||
		turbulent_surface_count >= GS_TURBULENT_LIMIT())
	{
		texture_stats.turbulent_dropped++;
		PS2_WATER_FAILURE(!pixels ? WATER_FAIL_INPUT :
			!turbulent_texture_ready ? WATER_FAIL_TEXTURE : WATER_FAIL_SURFACES);
		PS2_WORLD_FORCE(WFR_WATER);
		return 0;
	}
	surface = &turbulent_surfaces[turbulent_surface_count++];
#ifdef PS2_WATER_QUEUE_AB
    if ((unsigned)turbulent_surface_count > ps2_demo_water_peak) ps2_demo_water_peak = turbulent_surface_count;
#endif
	surface->base_pixels = pixels;
	surface->vertex_count = 0;
	surface->span_first = turbulent_span_count;
	surface->span_count = 0;
	memcpy(surface->planes, planes, sizeof(surface->planes));
	texture_stats.turbulent_surfaces++;
	texture_stats.world_queued++;
	texture_stats.world_depth_queued++;
	return 1;
}

void PS2_GS_TurbulentSpanAdd(int x, int y, int count)
{
	int i;
	const float *p;
	if (turbulent_span_count >= GS_TURBULENT_MAX_SPANS ||
		turbulent_surface_count <= 0 || x < 0 || y < 0 || count <= 0 ||
		x > frame_width || count > frame_width - x || y > max_y)
	{
		texture_stats.turbulent_dropped++;
		PS2_WATER_FAILURE(turbulent_span_count >= GS_TURBULENT_MAX_SPANS ?
			WATER_FAIL_SPANS : WATER_FAIL_SPAN_BOUNDS);
		PS2_WORLD_FORCE(WFR_WATER);
		return;
	}
	p = turbulent_surfaces[turbulent_surface_count - 1].planes;
	/* A span can touch the horizon at its unsampled bottom/right edge.
	 * Do not send nonpositive perspective denominators to the GS. */
	for (i = 0; i < 4; ++i)
	{
		float q = p[0] + (x + ((i & 1) ? count : 0)) * p[1] +
			(y + ((i & 2) ? 1 : 0)) * p[2];
		if (!(q > 0.00000001f) || !isfinite(q))
		{
			texture_stats.turbulent_dropped++;
			PS2_WATER_FAILURE(WATER_FAIL_SPAN_Q);
			PS2_WORLD_FORCE(WFR_WATER);
			return;
		}
	}
	turbulent_spans[turbulent_span_count].x = x;
	turbulent_spans[turbulent_span_count].y = y;
	turbulent_spans[turbulent_span_count++].count = count;
	turbulent_surfaces[turbulent_surface_count - 1].span_count++;
	texture_stats.turbulent_triangles += 2;
}

static void turbulent_span_vertices(const float *p, int x, int y, int count,
	ps2_gs_screen_vertex_t *v)
{
	int i;
	float q = p[0] + x * p[1] + y * p[2];
	float so = floorf((p[3] + x * p[4] + y * p[5]) / q);
	float to = floorf((p[6] + x * p[7] + y * p[8]) / q);
	for (i = 0; i < 4; ++i)
	{
		int px = x + ((i == 1 || i == 2) ? count : 0);
		int py = y + (i >= 2);
		v[i].x = px * 16; v[i].y = py * 16;
		v[i].q = p[0] + px * p[1] + py * p[2];
		v[i].s = p[3] + px * p[4] + py * p[5] - so * v[i].q;
		v[i].t = p[6] + px * p[7] + py * p[8] - to * v[i].q;
	}
}
#endif
void PS2_GS_TurbulentCapture(const unsigned char *base_pixels,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count)
{
	gs_turbulent_surface_t *surface;
	if (!base_pixels || !vertices || vertex_count < 3 ||
		vertex_count > PS2_GS_WORLD_PROBE_MAX_VERTS ||
		turbulent_surface_count >= GS_TURBULENT_LIMIT())
	{
		texture_stats.turbulent_dropped++;
		return;
	}
	surface = &turbulent_surfaces[turbulent_surface_count++];
#ifdef PS2_WATER_QUEUE_AB
    if ((unsigned)turbulent_surface_count > ps2_demo_water_peak) ps2_demo_water_peak = turbulent_surface_count;
#endif
	surface->base_pixels = base_pixels;
	surface->vertex_count = vertex_count;
	#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
	surface->span_first = surface->span_count = 0;
	#endif
	memcpy(surface->vertices, vertices,
		vertex_count * sizeof(vertices[0]));
	texture_stats.turbulent_surfaces++;
	texture_stats.turbulent_triangles += vertex_count - 2;
}

#ifdef PS2_GS_TURBULENT_DEPTH_FIX
int PS2_GS_TurbulentDirectPolygonCapture(const unsigned char *base_pixels,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count)
{
	int before = turbulent_surface_count;
	#ifdef PS2_GS_TURBULENT_RGBA_TEXTURE
	if (!turbulent_texture_ready)
	{
		PS2_WATER_FAILURE(WATER_FAIL_TEXTURE);
		return 0;
	}
	#endif
#ifdef PS2_A306W
	/* Z saturates at q=1/5. Split across that line so saturation cannot
	 * tilt depth on the far side. STQ is affine in screen space. */
	int near_count = 0, far_count = 0;
	if (!vertices || !base_pixels || vertex_count < 3 ||
		vertex_count > PS2_GS_WORLD_PROBE_MAX_VERTS) return 0;
	for (int i = 0; i < vertex_count; ++i) {
		near_count += vertices[i].q > 0.2f;
		far_count += vertices[i].q < 0.2f;
	}
	if (near_count && far_count) {
		ps2_gs_screen_vertex_t parts[2][PS2_GS_WORLD_PROBE_MAX_VERTS];
		int n[2] = {0, 0};
		if (before + 2 > GS_TURBULENT_LIMIT()) {
			PS2_WATER_FAILURE(WATER_FAIL_SURFACES);
			return 0;
		}
		for (int i = 0; i < vertex_count; ++i) {
			const ps2_gs_screen_vertex_t *a = &vertices[i], *b = &vertices[(i+1)%vertex_count];
			float da = a->q - 0.2f, db = b->q - 0.2f;
			if (n[0] >= PS2_GS_WORLD_PROBE_MAX_VERTS || n[1] >= PS2_GS_WORLD_PROBE_MAX_VERTS) return 0;
			if (da <= 0) parts[0][n[0]++] = *a;
			if (da >= 0) parts[1][n[1]++] = *a;
			if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
				float f = da / (da - db);
				ps2_gs_screen_vertex_t v = *a;
				v.x = a->x + f * ((int)b->x - (int)a->x) + 0.5f;
				v.y = a->y + f * ((int)b->y - (int)a->y) + 0.5f;
				v.s += f * (b->s - a->s);
				v.t += f * (b->t - a->t);
				v.q = 0.2f;
				for (int k = 0; k < 2; ++k) {
					if (n[k] >= PS2_GS_WORLD_PROBE_MAX_VERTS) return 0;
					parts[k][n[k]++] = v;
				}
			}
		}
		if (n[0] < 3 || n[1] < 3) return 0;
		/* Admission counts physical polygons, including the second half. */
		PS2_GS_WorldBatchCandidate();
		texture_stats.world_queued++;
		texture_stats.world_depth_queued++;
		texture_stats.world_clipped++;
		for (int k = 0; k < 2; ++k)
			PS2_GS_TurbulentCapture(base_pixels, parts[k], n[k]);
	} else
#endif
		PS2_GS_TurbulentCapture(base_pixels, vertices, vertex_count);
	if (turbulent_surface_count == before)
	{
		PS2_WATER_FAILURE(before >= GS_TURBULENT_LIMIT() ?
			WATER_FAIL_SURFACES : WATER_FAIL_INPUT);
		return 0;
	}
	/* D_DrawPoly already registered this face as an atomic world candidate.
	 * The turbulent pass writes the same shared depth after opaque BSP colour. */
	texture_stats.world_queued++;
	texture_stats.world_depth_queued++;
	texture_stats.world_clipped++;
	return 1;
}
#endif

static void PS2_GS_TurbulentDirectDraw(void)
{
	int surface_index;
	#ifdef PS2_GS_TURBULENT_REUSE
	/* Frame-local keys also invalidate animation phase and palette changes. */
	turbulent_tile_cache_t cache = {{NULL, NULL}, 0, -1};
	#endif
	if (!turbulent_surface_count
		#ifdef PS2_GS_TURBULENT_RGBA_TEXTURE
		|| !turbulent_texture_ready
		#else
		|| !alias_texture_ready
		#endif
		)
		return;
	for (surface_index = 0; surface_index < turbulent_surface_count;
		++surface_index)
	{
		gs_turbulent_surface_t *surface =
			&turbulent_surfaces[surface_index];
		int triangle;
		#ifdef PS2_GS_TURBULENT_REUSE
		int generate, slot = turbulent_tile_slot(&cache, surface->base_pixels, &generate);
		uint32 *rgba = slot ? turbulent_rgba_spare : turbulent_rgba_tile;
		if (generate)
		{
		#endif
		GP_STAGE(GP_WATER_TILE);
		R_GenTurbTile((unsigned char *)surface->base_pixels, turbulent_tile);
		#ifdef PS2_GS_TURBULENT_RGBA_TEXTURE
		{
			int texel;
			for (texel = 0; texel < 128 * 128; ++texel)
			{
				int palette_index = turbulent_tile[texel];
				int csm1 = (palette_index & ~0x18) |
					((palette_index & 0x08) << 1) |
					((palette_index & 0x10) >> 1);
				#ifdef PS2_GS_TURBULENT_REUSE
				rgba[texel] = texture_clut_data[csm1];
				#else
				turbulent_rgba_tile[texel] = texture_clut_data[csm1];
				#endif
			}
		}
		#ifdef PS2_GS_TURBULENT_REUSE
		}
		if (cache.resident != slot)
		{
		#endif
		GP_STAGE(GP_WATER_UPLOAD);
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(7,
 #else
 upload_image(
 #endif
 turbulent_texture, 128, GS_PSM_32, 128, 128,
			#ifdef PS2_GS_TURBULENT_REUSE
			rgba, sizeof(turbulent_rgba_tile));
		cache.resident = slot;
		}
		#else
			turbulent_rgba_tile, sizeof(turbulent_rgba_tile));
		#endif
		#else
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(7,
 #else
 upload_image(
 #endif
 alias_texture, 128, GS_PSM_8, 128, 128,
			turbulent_tile, sizeof(turbulent_tile));
		#endif
		GP_STAGE(GP_WATER_DRAW);
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf,
			#ifdef PS2_GS_TURBULENT_PACKET_FIX
			12,
			#else
			11,
			#endif
			1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, frame_1,
			GS_FRAME(frame_buffer[draw_buffer] >> 11,
				frame_width / 64, frame_psm, 0));
		GIF_DATA_AD(gs_dma_buf, xyoffset_1,
			#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
			GS_XYOFFSET(2048 << 4, 2048 << 4));
			#else
			GS_XYOFFSET(0, 0));
			#endif
		GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
		GIF_DATA_AD(gs_dma_buf, zbuf_1,
			GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0));
		GIF_DATA_AD(gs_dma_buf, test_1,
			GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			#ifdef PS2_GS_TURBULENT_RGBA_TEXTURE
			GS_SET_TEX0(turbulent_texture >> 6, 2, GS_PSM_32, 7, 7,
				1, 1, 0, 0, 0, 0, 1));
			#else
			GS_SET_TEX0(alias_texture >> 6, 2, GS_PSM_8, 7, 7,
				1, 1, alias_texture_clut >> 6, GS_PSM_32, 0, 0, 1));
			#endif
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 0, 1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
		SEND_GS_PACKET(gs_dma_buf);
#if defined(PS2_GS_TURBULENT_SPANS) && !defined(PS2_GS_TURBULENT_FULL_POLYGONS)
		/* Software spans already settle world visibility. Write their exact
		 * colour coverage and depth, without a second approximate world Z test. */
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 1, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(0,0,0,0,0,0,1,1));
		SEND_GS_PACKET(gs_dma_buf);
		for (triangle = 0; triangle < surface->span_count; )
		{
			int batch, batch_count = 1;
			#ifdef PS2_GS_TURBULENT_BATCH
			/* 14 strips * 18 A+D writes = 252, within the 256-write buffer. */
			batch_count = surface->span_count - triangle;
			if (batch_count > GS_DMA_PACKET_ITEMS / 18)
				batch_count = GS_DMA_PACKET_ITEMS / 18;
			#endif
			BEGIN_GS_PACKET(gs_dma_buf);
			GIF_TAG_AD(gs_dma_buf, batch_count * 18, 1, 0, 0, 0);
			for (batch = 0; batch < batch_count; ++batch, ++triangle)
			{
			static const int corners[6] = {0,1,2,0,2,3};
			ps2_gs_screen_vertex_t v[4];
			int k, index = surface->span_first + triangle;
			turbulent_span_vertices(surface->planes, turbulent_spans[index].x,
				turbulent_spans[index].y, turbulent_spans[index].count, v);
			for (k = 0; k < 6; ++k)
			{
				ps2_gs_screen_vertex_t *vertex = &v[corners[k]];
				GIF_DATA_AD(gs_dma_buf, st, pack_st(vertex->s,vertex->t));
				GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(vertex->q));
				GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(vertex->x,vertex->y,world_depth(vertex->q)));
			}
			}
			SEND_GS_PACKET(gs_dma_buf);
		}
#else
		#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
		ps2_gs_screen_vertex_t center = world_polygon_center(surface->vertices, surface->vertex_count);
		for (triangle = 0; triangle < surface->vertex_count; ++triangle)
		#else
		for (triangle = 1; triangle < surface->vertex_count - 1; ++triangle)
		#endif
		{
			int indices[3] = {0, triangle, (triangle + 1) % surface->vertex_count};
			int corner;
			BEGIN_GS_PACKET(gs_dma_buf);
			GIF_TAG_AD(gs_dma_buf, 9, 1, 0, 0, 0);
			for (corner = 0; corner < 3; ++corner)
			{
				ps2_gs_screen_vertex_t *vertex =
					#ifdef PS2_GS_TURBULENT_FULL_POLYGONS
					corner == 0 ? &center :
					#endif
					&surface->vertices[indices[corner]];
				GIF_DATA_AD(gs_dma_buf, st, pack_st(vertex->s, vertex->t));
				GIF_DATA_AD(gs_dma_buf, rgbaq, pack_rgbaq(vertex->q));
				GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(vertex->x, vertex->y,
					world_depth(vertex->q)));
			}
			SEND_GS_PACKET(gs_dma_buf);
		}
#endif
	}
}
#endif

#ifdef PS2_GS_UPLOAD_AUDIT
void PS2_GS_UploadAuditFinishFrame(void)
{
    upload_audit.base_hits = texture_stats.hits;
    upload_audit.base_evictions = texture_stats.evictions;
    upload_audit.light_hits = lightmap_cache_frame_hits;
    upload_audit.light_slots = lightmap_cache_slot_count;
    upload_audit_last = upload_audit;
}
#endif

const ps2_gs_texture_stats_t *PS2_GS_GetTextureStats(void)
{
	return &texture_stats;
}

void PS2_GS_BrushDiagnosticsBeginFrame(void)
{
#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	texture_stats.brush_entities = 0;
	texture_stats.brush_entities_visible = 0;
	texture_stats.brush_surfaces = 0;
	texture_stats.brush_capture_candidates = 0;
	texture_stats.brush_capture_ready = 0;
	texture_stats.brush_capture_rejected = 0;
	texture_stats.brush_capture_vertices = 0;
	texture_stats.brush_capture_checksum = 2166136261u;
	texture_stats.brush_span_surfaces = 0;
	texture_stats.brush_span_fragments = 0;
#endif
}

void PS2_GS_BrushEntityCandidate(void)
{
#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	texture_stats.brush_entities++;
#endif
}

void PS2_GS_BrushEntityVisible(void)
{
#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	texture_stats.brush_entities_visible++;
#endif
}

void PS2_GS_BrushSurfaceDrawn(void)
{
#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	texture_stats.brush_surfaces++;
#endif
}

void PS2_GS_BrushCaptureCandidate(void)
{
#ifdef PS2_GS_BRUSH_CAPTURE
	texture_stats.brush_capture_candidates++;
#endif
}

void PS2_GS_BrushCaptureReject(void)
{
#ifdef PS2_GS_BRUSH_CAPTURE
	texture_stats.brush_capture_rejected++;
#endif
}

void PS2_GS_BrushCaptureReady(const ps2_gs_screen_vertex_t *vertices,
	int vertex_count, int texture_width, int texture_height)
{
#ifdef PS2_GS_BRUSH_CAPTURE
	unsigned int hash = texture_stats.brush_capture_checksum;
	int i;
	if (!vertices || vertex_count < 3)
	{
		texture_stats.brush_capture_rejected++;
		return;
	}
	texture_stats.brush_capture_ready++;
	texture_stats.brush_capture_vertices += vertex_count;
#define PS2_GS_BRUSH_HASH(value) \
	do { hash ^= (unsigned int)(value); hash *= 16777619u; } while (0)
	PS2_GS_BRUSH_HASH(texture_width);
	PS2_GS_BRUSH_HASH(texture_height);
	PS2_GS_BRUSH_HASH(vertex_count);
	for (i = 0; i < vertex_count; ++i)
	{
		union { float f; unsigned int u; } bits;
		PS2_GS_BRUSH_HASH(vertices[i].x);
		PS2_GS_BRUSH_HASH(vertices[i].y);
		bits.f = vertices[i].s;
		PS2_GS_BRUSH_HASH(bits.u);
		bits.f = vertices[i].t;
		PS2_GS_BRUSH_HASH(bits.u);
		bits.f = vertices[i].q;
		PS2_GS_BRUSH_HASH(bits.u);
	}
#undef PS2_GS_BRUSH_HASH
	texture_stats.brush_capture_checksum = hash;
#else
	(void)vertices;
	(void)vertex_count;
	(void)texture_width;
	(void)texture_height;
#endif
}

int PS2_GS_AliasProbeBeginModel(int is_viewmodel, const void *skin_pixels,
	int skin_width, int skin_height)
{
#ifdef PS2_GS_ALIAS_PROBE
	alias_probe_current_model = -1;
	if (!skin_pixels || skin_width <= 0 || skin_height <= 0 ||
		skin_width > GS_ALIAS_TEXTURE_WIDTH ||
		skin_height > GS_ALIAS_TEXTURE_HEIGHT ||
		alias_probe_model_count >= GS_ALIAS_PROBE_MAX_MODELS
		#ifdef PS2_GS_ALIAS_DIRECT
		|| !alias_texture_ready
		#endif
		)
	{
		#ifdef PS2_GS_DIRECT_POLY_WORLD
		alias_probe_frame_failed = 1;
#ifdef PS2_SCENE_BENCH
        if (alias_probe_model_count >= GS_ALIAS_PROBE_MAX_MODELS)
            scene_entity_failure(ENTITY_FAIL_ALIAS_MODELS, alias_probe_model_count, GS_ALIAS_PROBE_MAX_MODELS);
#ifdef PS2_GS_ALIAS_DIRECT
        else if (!alias_texture_ready)
            scene_entity_failure(ENTITY_FAIL_ALIAS_TEXTURE, 0, 0);
#endif
        else
            scene_entity_failure(ENTITY_FAIL_ALIAS_SKIN, alias_probe_model_count, GS_ALIAS_PROBE_MAX_MODELS);
#endif
		#endif
		return 0;
	}
	alias_probe_current_model = alias_probe_model_count++;
	alias_probe_models[alias_probe_current_model].skin_pixels = skin_pixels;
	alias_probe_models[alias_probe_current_model].skin_width = skin_width;
	alias_probe_models[alias_probe_current_model].skin_height = skin_height;
	alias_probe_models[alias_probe_current_model].first_triangle =
		alias_probe_triangle_count;
	alias_probe_models[alias_probe_current_model].is_viewmodel =
		is_viewmodel != 0;
	texture_stats.alias_models++;
	return 1;
#else
	(void)is_viewmodel; (void)skin_pixels; (void)skin_width; (void)skin_height;
	return 0;
#endif
}

int PS2_GS_AliasProbeTriangle(
	const ps2_gs_alias_probe_vertex_t vertices[3], int is_viewmodel)
{
#ifdef PS2_GS_ALIAS_PROBE
	int base;
	int i;

	if (!vertices || alias_probe_current_model < 0)
	{
		#ifdef PS2_GS_DIRECT_POLY_WORLD
		alias_probe_frame_failed = 1;
#ifdef PS2_SCENE_BENCH
        scene_entity_failure(ENTITY_FAIL_ALIAS_TARGET, alias_probe_triangle_count, GS_ALIAS_PROBE_MAX_TRIANGLES);
#endif
		#endif
		return 0;
	}
	if (alias_probe_triangle_count >= GS_ALIAS_PROBE_MAX_TRIANGLES)
	{
		texture_stats.alias_dropped++;
		#ifdef PS2_GS_DIRECT_POLY_WORLD
		alias_probe_frame_failed = 1;
#ifdef PS2_SCENE_BENCH
        scene_entity_failure(ENTITY_FAIL_ALIAS_TRIANGLES, alias_probe_triangle_count, GS_ALIAS_PROBE_MAX_TRIANGLES);
#endif
		#endif
		return 0;
	}

	base = alias_probe_triangle_count * 3;
	for (i = 0; i < 3; ++i)
		alias_probe_vertices[base + i] = vertices[i];
	alias_probe_viewmodel[alias_probe_triangle_count] = is_viewmodel != 0;
	alias_probe_model_index[alias_probe_triangle_count] =
		alias_probe_current_model;
	alias_probe_triangle_count++;
	texture_stats.alias_triangles++;
	if (is_viewmodel)
		texture_stats.alias_viewmodel_triangles++;
	return 1;
#else
	(void)vertices;
	(void)is_viewmodel;
	return 0;
#endif
}

void PS2_GS_AliasProbeAbortModel(void)
{
#ifdef PS2_GS_ALIAS_PROBE
	gs_alias_probe_model_t *model;
	int removed;

	if (alias_probe_current_model < 0 ||
		alias_probe_current_model != alias_probe_model_count - 1)
		return;
	model = &alias_probe_models[alias_probe_current_model];
	removed = alias_probe_triangle_count - model->first_triangle;
	if (removed < 0)
		removed = 0;
	alias_probe_triangle_count = model->first_triangle;
	texture_stats.alias_triangles -= removed;
	if (model->is_viewmodel)
		texture_stats.alias_viewmodel_triangles -= removed;
	if (texture_stats.alias_models > 0)
		texture_stats.alias_models--;
	alias_probe_model_count--;
	alias_probe_current_model = -1;
#endif
}

#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
void PS2_GS_ViewModelCaptureComplete(int success)
{
	viewmodel_capture_complete = success && !alias_probe_frame_failed &&
		alias_probe_model_count > 0 &&
		alias_probe_models[alias_probe_model_count - 1].is_viewmodel &&
		alias_probe_triangle_count >
			alias_probe_models[alias_probe_model_count - 1].first_triangle;
}

int PS2_GS_ViewModelResolveOwner(int eligible)
{
	viewmodel_gs_colour_owner = eligible && viewmodel_capture_complete &&
		PS2_GS_WorldFrameColourReady();
	return viewmodel_gs_colour_owner;
}

int PS2_GS_ViewModelGSColourOwner(void)
{
	return viewmodel_gs_colour_owner;
}
#endif

void PS2_GS_AliasProbeCommitModel(void)
{
#ifdef PS2_GS_ALIAS_PROBE
	if (alias_probe_current_model < 0 ||
		alias_probe_current_model >= alias_probe_model_count)
		return;
	if (alias_probe_triangle_count == alias_probe_models[alias_probe_current_model].first_triangle)
	{
		PS2_GS_AliasProbeAbortModel();
		return;
	}
#ifdef PS2_GS_ALIAS_ATOMIC_OWNERSHIP
	if (!alias_probe_models[alias_probe_current_model].is_viewmodel)
		texture_stats.alias_owned_models++;
#endif
	alias_probe_current_model = -1;
#endif
}

#ifdef PS2_GS_ALIAS_DIRECT
static int alias_texture_extent(int size, int minimum)
{
	int extent = minimum;
	while (extent < size)
		extent <<= 1;
	return extent;
}

static uint32 alias_depth(int inverse_z, int viewmodel)
{
	#if defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16) && \
		!defined(PS2_GS_NATIVE_WORLD_Z32)
	if (!viewmodel)
	{
		int native_z = inverse_z >> 16;
		if (native_z < 1)
			return 1;
		if (native_z > 65535)
			return 65535;
		return (uint32)native_z;
	}
	#endif
	/* finalvert inverse-Z is based on 2^31. Quake triples that scale for the
	 * software view model solely to force it to the foreground; the isolated
	 * GS view-model pass does not need that bias. */
	float scale = viewmodel ?
		(1.0f / (2147483648.0f * 3.0f)) :
		(1.0f / 2147483648.0f);
	return world_depth((float)inverse_z * scale);
}

static void PS2_GS_AliasDirectDrawPass(int viewmodel_pass)
{
	gs_alias_probe_model_t *model;
	int i;
	int model_index;
	int base;
	int corner;
	int z[3];
	int texture_width;
	int texture_height;
	#ifdef PS2_GS_ALIAS_MODEL_REUSE
	/* This texture is shared with other passes: residency never crosses a pass. */
	const unsigned char *resident_skin = NULL;
	int resident_width = 0, resident_height = 0;
	int triangle_end;
	#endif
	#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
	int packet_triangles = 0;
	#ifdef PS2_GS_ALIAS_PACKET_BATCH
	int batch_pass = 1;
	#else
	int batch_pass = viewmodel_pass;
	#endif
	#endif

	if (!alias_probe_triangle_count || !alias_texture_ready)
		return;
	if (viewmodel_pass)
		clear_world_depth();

	/* Upload the selected Quake skin for each captured model and preserve the
	 * software renderer's per-vertex light grades through GS Gouraud colour. */
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 5, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
	GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0));
	GIF_DATA_AD(gs_dma_buf, test_1,
		#if defined(PS2_GS_ALIAS_VISIBILITY_MASK)
		GS_SET_TEST(1, 6, 0, 0,
			#if defined(PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT)
			/* Native world-model visibility must not depend on CPU alpha masks.
			 * Preserve the independent weapon policy and shared GS GEQUAL Z. */
			#if defined(PS2_GS_VIEWMODEL_SINGLE_COLOR) || !defined(PS2_GS_VIEWMODEL_VISIBILITY_MASK)
			0, 0,
			#else
			viewmodel_pass ? 1 : 0, viewmodel_pass ? 1 : 0,
			#endif
			#elif defined(PS2_GS_VIEWMODEL_SINGLE_COLOR)
			viewmodel_pass ? 0 : 1, viewmodel_pass ? 0 : 1,
			#elif defined(PS2_GS_VIEWMODEL_VISIBILITY_MASK)
			1, 1,
			#else
			viewmodel_pass ? 0 : 1, viewmodel_pass ? 0 : 1,
			#endif
			1, 2));
		#else
		GS_SET_TEST(1, 6, 0, 0, 0, 0, 1, 2));
		#endif
	SEND_GS_PACKET(gs_dma_buf);

	for (model_index = 0; model_index < alias_probe_model_count; ++model_index)
	{
		model = &alias_probe_models[model_index];
		if ((model->is_viewmodel != 0) != (viewmodel_pass != 0))
			continue;
		texture_width = alias_texture_extent(model->skin_width, 64);
		texture_height = alias_texture_extent(model->skin_height, 1);
		/* draw_texture_transfer emits a DMA REF to the source pixels. MDL skin
		 * payloads are only 4-byte aligned inside the cached alias header, while
		 * GIF DMA requires a 16-byte-aligned source. Copy to a stable aligned
		 * staging area so the transfer cannot begin at preceding model bytes. */
		#ifdef PS2_GS_ALIAS_MODEL_REUSE
		if (resident_skin != model->skin_pixels ||
			resident_width != model->skin_width || resident_height != model->skin_height)
		{
		#endif
		memcpy(alias_texture_upload_data, model->skin_pixels,
			model->skin_width * model->skin_height);
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(5,
 #else
 upload_image(
 #endif
 alias_texture, texture_width, GS_PSM_8,
			model->skin_width, model->skin_height,
			alias_texture_upload_data,
			model->skin_width * model->skin_height);
		#ifdef PS2_GS_ALIAS_MODEL_REUSE
		resident_skin = model->skin_pixels;
		resident_width = model->skin_width;
		resident_height = model->skin_height;
		}
		#endif

		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 7, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
		GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex1_1,
			GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(alias_texture >> 6,
				texture_width / 64, GS_PSM_8,
				texture_log2(texture_width), texture_log2(texture_height),
				1,
				#ifdef PS2_GS_ALIAS_LIGHTING_FIX
				0,
				#else
				1,
				#endif
				(viewmodel_pass ? texture_clut :
					alias_texture_clut) >> 6,
				GS_PSM_32, 0, 0, 1));
		GIF_DATA_AD(gs_dma_buf, clamp_1,
			GS_SET_CLAMP(2, 2, 0, model->skin_width - 1,
				0, model->skin_height - 1));
		GIF_DATA_AD(gs_dma_buf, prim,
			GS_PRIM(PRIM_TRI, 1, 1, 0, 0, 0, 1, 0, 0));
		GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
		SEND_GS_PACKET(gs_dma_buf);

		#ifdef PS2_GS_ALIAS_MODEL_REUSE
		/* Capture appends models in order; abort only rolls back the last model. */
		triangle_end = model_index + 1 < alias_probe_model_count ?
			alias_probe_models[model_index + 1].first_triangle : alias_probe_triangle_count;
		for (i = model->first_triangle; i < triangle_end; ++i)
		#else
		for (i = 0; i < alias_probe_triangle_count; ++i)
		#endif
		{
		if ((alias_probe_viewmodel[i] != 0) != (viewmodel_pass != 0) ||
			alias_probe_model_index[i] != model_index)
			continue;
		base = i * 3;
		/* Convert the software renderer's fixed-point inverse-Z back to the
		 * common GS scale. Depth writes let nearer limbs and model triangles
		 * occlude farther ones regardless of submission order. */
		z[0] = alias_depth(alias_probe_vertices[base + 0].inverse_z,
			viewmodel_pass);
		z[1] = alias_depth(alias_probe_vertices[base + 1].inverse_z,
			viewmodel_pass);
		z[2] = alias_depth(alias_probe_vertices[base + 2].inverse_z,
			viewmodel_pass);
		/* Use AD mode here.  The legacy GIF_TAG helper calculates DMA size
		 * in whole qwords per loop, which is correct for AD packets but not
		 * for a packed single-register stream with an odd vertex count.  The
		 * latter sent stale trailing words on real hardware and desynchronised
		 * subsequent GIF commands. */
		#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
		if (batch_pass)
		{
			if (!packet_triangles)
			{
				BEGIN_GS_PACKET(gs_dma_buf);
				GIF_TAG_AD(gs_dma_buf, 0, 1, 0, 0, 0);
			}
		}
		else
		#endif
		{
			BEGIN_GS_PACKET(gs_dma_buf);
			GIF_TAG_AD(gs_dma_buf, 9, 1, 0, 0, 0);
		}
		for (corner = 0; corner < 3; ++corner)
		{
			#ifdef PS2_GS_ALIAS_LIGHTING_FIX
			/* finalvert light is a fixed-point offset into Quake's 64-row
			 * colormap: grade zero is full brightness and grade 63 is almost
			 * black.  GS MODULATE treats 128, not 255, as the neutral colour,
			 * so map those grades onto 128..2 before Gouraud interpolation. */
			int shade = 128 -
				2 * ((alias_probe_vertices[base + corner].light >> 8) & 63);
			#else
			int shade = 255 -
				((alias_probe_vertices[base + corner].light >> 8) & 255);
			#endif
			int s = (int)(alias_probe_vertices[base + corner].s /
				4096.0f);
			int t = (int)(alias_probe_vertices[base + corner].t /
				4096.0f);
			#ifdef PS2_GS_ALIAS_TEXEL_CENTER
			/* MDL UVs name texels. Centre their GS 12.4 coordinates, as
			 * GLQuake does, so edge interpolation avoids the skin backdrop. */
			s += 8;
			t += 8;
			#endif
			#ifdef PS2_GS_ALIAS_LIGHTING_FIX
			if (shade < 2) shade = 2;
			#else
			if (shade < 8) shade = 8;
			#endif
			if (shade > 255) shade = 255;
			GIF_DATA_AD(gs_dma_buf, uv, GS_SET_UV(s, t));
			GIF_DATA_AD(gs_dma_buf, rgbaq,
				GS_RGBAQ(shade, shade, shade, 128, 0));
			GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(
				(uint16)((alias_probe_vertices[base + corner].x
					#ifdef PS2_GS_ALIAS_WORLD_XYOFFSET
					+ 2048.0f
					#endif
					) * 16),
				(uint16)((alias_probe_vertices[base + corner].y
					#ifdef PS2_GS_ALIAS_WORLD_XYOFFSET
					+ 2048.0f
					#endif
					) * 16),
				(uint32)z[corner]));
		}
		#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
		if (batch_pass)
		{
			if (++packet_triangles == GS_VIEWMODEL_PACKET_TRIANGLES)
			{
				flush_alias_triangle_packet(packet_triangles, viewmodel_pass);
				packet_triangles = 0;
			}
		}
		else
		#endif
		{
			SEND_GS_PACKET(gs_dma_buf);
		}
		}
		#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
		/* Flush before the next model uploads its skin or changes GS state. */
		if (packet_triangles)
		{
			flush_alias_triangle_packet(packet_triangles, viewmodel_pass);
			packet_triangles = 0;
		}
		#endif
	}
}

void PS2_GS_AliasDirectDraw(void)
{
	PS2_GS_AliasDirectDrawPass(0);
}

static void draw_alias_scene_layer(int direct_scene)
{
	/* Keep this layer atomic with the accepted world/depth resources. */
	if (!direct_scene || !PS2_GS_WorldFrameColourReady())
		return;
	#ifdef PS2_GS_ALIAS_VISIBILITY_MASK
	#ifndef PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT
	/* Baseline exact CPU colour covers GS triangle boundaries, then its alpha
	 * mask constrains native colour. The audit exposes native depth/coverage. */
	draw_entity_overlay();
	prepare_entity_visibility_mask();
	#endif
	#endif
	PS2_GS_AliasDirectDraw();
}

#ifdef PS2_GS_VIEWMODEL_DIRECT
void PS2_GS_AliasViewModelDirectDraw(void)
{
	/* The weapon is the final 3D pass.  Clearing shared depth here detaches it
	 * from the world while retaining depth writes between its own triangles. */
	PS2_GS_AliasDirectDrawPass(1);
}
#endif
#endif

int PS2_GS_TextureCacheTouch(const void *key, int width, int height,
	const unsigned char *pixels)
{
	int candidate = -1;
	#ifdef PS2_GS_NPOT_RESAMPLE
	int upload_width;
	int upload_height;
	const unsigned char *upload_pixels;
	#endif
	int i;

    #ifdef PS2_SCENE_BENCH
    unsigned lookup_start = scene_tex_active ? PS2_SceneBenchReadCount() : 0;
    #endif
	texture_stats.touches++;
    #ifdef PS2_GS_CACHE_PREP_AUDIT
    PS2_PACacheCount(PC_TOUCH,1);
    #endif
	if (!texture_cache_ready || !key || !pixels || width <= 0 || height <= 0 ||
		#ifdef PS2_GS_WIDE_TEXTURE_SLOT
        !texture_dimensions_supported(width,height)
        #else
        width > GS_TEXTURE_SLOT_WIDTH || height > GS_TEXTURE_SLOT_HEIGHT
        #endif
        )
	{
		texture_stats.rejected++;
        #ifdef PS2_GS_CACHE_PREP_AUDIT
        PS2_PACacheCount(PC_INVALID,1);
        #endif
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
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        if(texture_cache[i].key==key && (texture_cache[i].width!=width || texture_cache[i].height!=height)) texture_cache[i].key=NULL;
        if(!texture_slot_fits(i,width,height)) continue;
        #endif
		if (texture_cache[i].key == key)
		{
			texture_cache[i].last_used = texture_use_serial;
			texture_stats.hits++;
            #ifdef PS2_SCENE_BENCH
            if (scene_tex_active) scene_tex_lookup(lookup_start, SCENE_TEX_HIT);
            #endif
            #ifdef PS2_GS_WORLD_CACHE_PROTECT
            if (world_cache_policy_active) world_cache_hits++;
            #endif
            #ifdef PS2_GS_CACHE_PREP_AUDIT
            PS2_PACacheCount(PC_HIT,1);
            #endif
#ifdef PS2_GS_TEXTURE_PROBE
			if (texture_probe_slot < 0)
				texture_probe_slot = i;
#endif
			return i;
		}
		if (!texture_cache[i].key && candidate < 0)
			candidate = i;
	}

    #ifdef PS2_GS_WORLD_CACHE_PROTECT
    if (world_cache_policy_active) world_cache_misses++;
    #endif
	if (candidate < 0)
	{
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        for(i=0;i<GS_TEXTURE_CACHE_SLOTS;i++)
            if(texture_slot_fits(i,width,height) &&
               (candidate<0 || texture_cache[i].last_used<texture_cache[candidate].last_used)) candidate=i;
        #else
		candidate = 0;
		for (i = 1; i < GS_TEXTURE_CACHE_SLOTS; ++i)
		{
			if (texture_cache[i].last_used <
				texture_cache[candidate].last_used)
				candidate = i;
		}
        #endif
        #ifdef PS2_GS_WORLD_CACHE_PROTECT
        if (world_cache_policy_active) {
            int replacement = -1;
            for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
                if (texture_slot_fits(i, width, height) && !world_cache_protected[i] &&
                    (replacement < 0 || texture_cache[i].last_used < texture_cache[replacement].last_used))
                    replacement = i;
            if (replacement >= 0) {
                if (world_cache_protected[candidate] && replacement != candidate) world_cache_avoids++;
                candidate = replacement;
            }
        }
        #endif
	}
    #ifdef PS2_GS_WORLD_CACHE_PROTECT
    /* Even an all-protected fallback replaces a future key with this consumed
     * group. The new contents must not inherit the evicted key's protection. */
    if (world_cache_policy_active) world_cache_protected[candidate] = 0;
    #endif
    #ifdef PS2_GS_CACHE_PREP_AUDIT
    PS2_PACacheCount(PC_MISS,1);
    if (texture_cache[candidate].key) PS2_PACacheCount(PC_EVICT,1);
    #endif
	if (texture_cache[candidate].key)
		texture_stats.evictions++;

    #ifdef PS2_SCENE_BENCH
    if (scene_tex_active) scene_tex_lookup(lookup_start, SCENE_TEX_MISS);
    #endif
	#ifdef PS2_GS_NPOT_RESAMPLE
    #if defined(PS2_SCENE_BENCH) && !defined(PS2_WATER_QUEUE_AB)
    upload_pixels = scene_npot_upload_pixels(key, pixels, width, height, &upload_width, &upload_height);
    #else
	upload_pixels = texture_upload_pixels(pixels, width, height,
		&upload_width, &upload_height);
    #endif
	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(0,
 #else
 upload_image(
 #endif
 texture_cache[candidate].address,
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        texture_slot_width(candidate),
        #else
        GS_TEXTURE_SLOT_WIDTH,
        #endif
		GS_PSM_8, upload_width, upload_height, (void *)upload_pixels,
		upload_width * upload_height);
	#else
	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(0,
 #else
 upload_image(
 #endif
 texture_cache[candidate].address,
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        texture_slot_width(candidate),
        #else
        GS_TEXTURE_SLOT_WIDTH,
        #endif
		GS_PSM_8, width, height, (void *)pixels, width * height);
	#endif
	texture_cache[candidate].key = key;
	texture_cache[candidate].last_used = texture_use_serial;
	texture_cache[candidate].width = width;
	texture_cache[candidate].height = height;
	texture_stats.uploads++;
    #ifdef PS2_GS_CACHE_PREP_AUDIT
    PS2_PACacheCount(PC_BASE_UPLOAD,1);
    #endif

#ifdef PS2_GS_TEXTURE_PROBE
	if (texture_probe_slot < 0)
		texture_probe_slot = candidate;
#endif
	return candidate;
}

int PS2_GS_TextureCacheRefresh(const void *key, int width, int height,
	const unsigned char *pixels)
{
    #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
    int uploads_before = texture_stats.uploads;
    #endif
	int slot = PS2_GS_TextureCacheTouch(key, width, height, pixels);
	if (slot < 0)
		return slot;

    #ifdef PS2_GS_CACHE_PREP_AUDIT
    PS2_PACacheCount(PC_REFRESH,1);
    #endif
    #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
    /* Touch miss already synchronously converted/uploaded these exact pixels.
     * The always-updated upload count changes only after that transfer returns.
     * A hit leaves it unchanged and MUST still refresh mutable source content. */
    if (texture_stats.uploads != uploads_before) {
        refresh_upload_skips++;
        return slot;
    }
    #endif
	/* A Software surface cache retains its allocation while animation,
	 * lightstyles, or dynamic lights replace the pixels in place. Its pointer
	 * is therefore an identity, not a content version: refresh the resident GS
	 * payload even on a key hit. Legacy profiles also repeat a first-touch
	 * upload; A272F returns above only after Touch has completed that upload. */
    #ifdef PS2_SCENE_BENCH
    if (scene_tex_active) {
        ++ps2_scene_tex_events[SCENE_TEX_REFRESH];
        scene_tex_refresh = 1;
    }
    #endif
	#ifdef PS2_GS_NPOT_RESAMPLE
	{
		int upload_width;
		int upload_height;
		const unsigned char *upload_pixels = texture_upload_pixels(pixels,
			width, height, &upload_width, &upload_height);
		#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(0,
 #else
 upload_image(
 #endif
 texture_cache[slot].address,
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        texture_slot_width(slot),
        #else
        GS_TEXTURE_SLOT_WIDTH,
        #endif
			GS_PSM_8, upload_width, upload_height, (void *)upload_pixels,
			upload_width * upload_height);
	}
	#else
	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(0,
 #else
 upload_image(
 #endif
 texture_cache[slot].address,
        #ifdef PS2_GS_WIDE_TEXTURE_SLOT
        texture_slot_width(slot),
        #else
        GS_TEXTURE_SLOT_WIDTH,
        #endif
		GS_PSM_8, width, height, (void *)pixels, width * height);
	#endif
    #ifdef PS2_SCENE_BENCH
    scene_tex_refresh = 0;
    #endif
	texture_stats.uploads++;
	#ifdef PS2_GS_CACHE_PREP_AUDIT
    PS2_PACacheCount(PC_BASE_UPLOAD,1);
    #endif
	return slot;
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
    #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
    memset(world_lm_base_ranges, 0, sizeof(world_lm_base_ranges));
    memset(&world_lm_page_range, 0, sizeof(world_lm_page_range));
    #endif
	graph_vram_clear();
	frame_buffer[0] = graph_vram_allocate(mode.width, mode.height,
		GS_PSM_32, GRAPH_ALIGN_PAGE);
	frame_buffer[1] = graph_vram_allocate(mode.width, mode.height,
		GS_PSM_32, GRAPH_ALIGN_PAGE);
	#ifdef PS2_GS_WORLD_BATCH
	{
		int depth_height = mode.height;
		#if defined(PS2_GS_SOFTWARE_DEPTH_NATIVE_Z16) && \
			!defined(PS2_GS_NATIVE_WORLD_Z32)
		/* PSMZ16 pages are 64 lines high. graph_vram_size() rounds the
		 * total word count but not this dimension, so 224 lines would reserve
		 * only 35 pages while GS addressing reaches the 40-page 640x256
		 * footprint and overwrites the following textures. */
		depth_height = (depth_height + 63) & ~63;
		#endif
		int address = graph_vram_allocate(mode.width, depth_height,
			GS_WORLD_DEPTH_PSM, GRAPH_ALIGN_PAGE);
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
	#ifdef PS2_GS_ALIAS_DIRECT
	{
		int address = graph_vram_allocate(GS_ALIAS_TEXTURE_WIDTH,
			GS_ALIAS_TEXTURE_HEIGHT, GS_PSM_8, GRAPH_ALIGN_PAGE);
		alias_texture_ready = address >= 0;
		alias_texture = alias_texture_ready ? (uint32)address : 0;
	}
	{
		int address = graph_vram_allocate(16, 16, GS_PSM_32,
			GRAPH_ALIGN_BLOCK);
		alias_texture_clut_ready = address >= 0;
		alias_texture_clut = alias_texture_clut_ready
			? (uint32)address : 0;
		alias_texture_ready = alias_texture_ready &&
			alias_texture_clut_ready;
	}
	#endif
	#ifdef PS2_GS_TURBULENT_RGBA_TEXTURE
	{
		int address = graph_vram_allocate(128, 128, GS_PSM_32,
			GRAPH_ALIGN_PAGE);
		turbulent_texture_ready = address >= 0;
		turbulent_texture = turbulent_texture_ready ? (uint32)address : 0;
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
#ifdef PS2_GS_WARP
	/* Use the padding before the next page-aligned texture. */
	warp_clut = graph_vram_allocate(16, 16, GS_PSM_32, GRAPH_ALIGN_BLOCK);
#endif
	#ifdef PS2_GS_WORLD_SURFACE_ATLAS
	{
		int address = graph_vram_allocate(GS_WORLD_SURFACE_ATLAS_WIDTH,
			GS_WORLD_SURFACE_ATLAS_HEIGHT,
			#ifdef PS2_GS_WORLD_CACHE_HIGHCOLOR
			GS_PSM_32,
			#elif defined(PS2_GS_SURFACE_TRUECOLOR_ATLAS)
			GS_PSM_16,
			#else
			GS_PSM_8,
			#endif
			GRAPH_ALIGN_PAGE);
		world_surface_atlas_ready = address >= 0;
		world_surface_atlas_texture = world_surface_atlas_ready ?
			(uint32)address : 0;
		texture_cache_ready = world_surface_atlas_ready;
	}
	#else
	texture_cache_ready = 1;
	for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)
	{
		int address = graph_vram_allocate(
            #ifdef PS2_GS_WIDE_TEXTURE_SLOT
            texture_slot_width(i),texture_slot_height(i),
            #else
            GS_TEXTURE_SLOT_WIDTH,GS_TEXTURE_SLOT_HEIGHT,
            #endif
            GS_PSM_8, GRAPH_ALIGN_PAGE);
		if (address < 0)
		{
			texture_cache_ready = 0;
			break;
		}
		texture_cache[i].address = address;
        #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
        record_world_lm_base_range(i, address,
            graph_vram_size(texture_slot_width(i), texture_slot_height(i), GS_PSM_8, GRAPH_ALIGN_PAGE),
            texture_slot_width(i), texture_slot_height(i));
        #endif
	}
	#endif
    #ifdef PS2_GS_NATIVE_SKY
    {
        int address=graph_vram_allocate(128,128,GS_PSM_8,GRAPH_ALIGN_PAGE);
        sky_texture_ready=address>=0;
        sky_texture=sky_texture_ready?(uint32)address:0;
    }
    #endif
	#ifdef PS2_GS_LIGHTMAP_CACHE
	/* The indexed presenter and base-texture cache have priority. Legacy uses
     * up to eight64x32 slots; streamed pages use one128x128 slot, the same
     * maximum64KiB. Allocation failure keeps the existing Software gate. */
	lightmap_cache_slot_count = 0;
	for (i = 0; i <
        #ifdef PS2_GS_LIGHTMAP_PAGES
        1
        #else
        GS_LIGHTMAP_CACHE_SLOTS
        #endif
        ; ++i)
	{
		int address = graph_vram_allocate(
            #ifdef PS2_GS_LIGHTMAP_PAGES
            128, 128,
            #else
            64, 32,
            #endif
            GS_PSM_32,
			GRAPH_ALIGN_PAGE);
		if (address < 0)
			break;
		lightmap_cache[i].address = address;
        #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
        if (i == 0) record_world_lm_page_range(address,
            graph_vram_size(128, 128, GS_PSM_32, GRAPH_ALIGN_PAGE));
        #endif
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

#ifdef PS2_WORLD_STAGE_AUDIT
#define GS_WaitForPresent GS_WaitForPresent_wa_raw
#endif
static void GS_WaitForPresent(void)
{
    #ifdef PS2_GS_PAGE_AUDIT
    double page_vsync_started = PS2_PANow();
    #endif
    #ifdef PS2_PACING_AUDIT
    double pacing_wait_start = Sys_FloatTime();
    #endif
    #if defined(PS2_BENCHMARK_NO_VSYNC) || defined(PS2_SCENE_BENCH)
    if (0
#ifdef PS2_BENCHMARK_NO_VSYNC
        || CL_PS2_TimedemoUncapped()
#endif
#ifdef PS2_SCENE_BENCH
        || PS2_SceneBenchActive()
#endif
        )
	{
		/* DMA completion only releases the EE packet storage. FINISH ensures
		 * all GS writes complete before displaying/reusing a frame without
		 * the normal VSync pacing. Clear any old FINISH before the new marker. */
		*CSR = (uint64)2;
		BEGIN_GS_PACKET(gs_dma_buf);
		GIF_TAG_AD(gs_dma_buf, 1, 1, 0, 0, 0);
		GIF_DATA_AD(gs_dma_buf, finish, 0);
		SEND_GS_PACKET(gs_dma_buf);
#ifdef PS2_SCENE_BENCH
        float scene_finish_start = PS2_SceneBenchPhaseStart();
#endif
		draw_wait_finish();
#ifdef PS2_SCENE_BENCH
        PS2_SceneBenchPhaseEnd(SCENE_FINISH, scene_finish_start);
#endif
        #ifdef PS2_PACING_AUDIT
        PS2_PacingWait(Sys_FloatTime() - pacing_wait_start, 1);
        #endif
		return;
	}
	#endif
	graph_wait_vsync();
    #ifdef PS2_GS_PAGE_AUDIT
    PS2_PAMark(PA_VSYNC, page_vsync_started);
    #endif
    #ifdef PS2_PACING_AUDIT
    PS2_PacingWait(Sys_FloatTime() - pacing_wait_start, 0);
    #endif
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef GS_WaitForPresent
static void GS_WaitForPresent(void)
{
 PS2_WABegin(WA_PRESENT);
 GS_WaitForPresent_wa_raw();
 PS2_WAEnd();
}
#endif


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
	GS_WaitForPresent();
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
#ifdef PS2_GS_ALIAS_DIRECT
		alias_texture_clut_data[csm1] =
			((uint32)palette[i * 3] << 0) |
			((uint32)palette[i * 3 + 1] << 8) |
			((uint32)palette[i * 3 + 2] << 16) |
			((uint32)(i == 255 ? 0x00 : 0x80) << 24);
#endif
	}

	upload_image(texture_clut, 64, GS_PSM_32, 16, 16,
		texture_clut_data, sizeof(texture_clut_data));
#ifdef PS2_GS_ALIAS_DIRECT
	if (alias_texture_clut_ready)
		upload_image(alias_texture_clut, 64, GS_PSM_32, 16, 16,
			alias_texture_clut_data, sizeof(alias_texture_clut_data));
#endif
}

#ifdef PS2_GS_WORLD_BATCH
#ifdef PS2_GS_LIGHTMAP_COVERAGE_PROBE
static void draw_coverage_background(int width, int height
#ifdef PS2_GS_WARP_NATIVE
 , int underwater
#endif
 )
{
 #ifndef PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT
 if (PS2_GS_WorldDebugMode() != 2 && PS2_GS_WorldDebugMode() != 3
#ifdef PS2_GS_WARP_NATIVE
     && !underwater
#endif
     ) return;
 #endif
 /* The native-depth audit must not reveal old CPU model pixels through gaps
  * in the GS world. Magenta marks uncovered scene pixels in every audit mode. */
 if (width <= 0 || height <= 0) return;
 BEGIN_GS_PACKET(gs_dma_buf);
 GIF_TAG_AD(gs_dma_buf, 7, 1, 0, 0, 0);
 GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
 GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
 GIF_DATA_AD(gs_dma_buf, zbuf_1, GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
 GIF_DATA_AD(gs_dma_buf, prim, GS_PRIM(PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0));
#ifdef PS2_GS_WARP_NATIVE
 if (underwater) {
  GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(0, 0, 0, 128, 0));
 } else {
#endif
 GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(255, 0, 255, 128, 0));
#ifdef PS2_GS_WARP_NATIVE
 }
#endif
 GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(0, 0, 0));
 GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(width * 16, height * 16, 0));
 SEND_GS_PACKET(gs_dma_buf);
}
#endif

static void draw_hud_sprite(uint16 source_left, uint16 source_right,
	uint16 w, uint16 h, uint16 hud_top)
{
	/* The uploaded texture also contains a changing scene above the HUD.
	 * Keep even filtered edge samples inside the completed status bar. */
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(2, 2, source_left, source_right - 1, hud_top, h - 1));
	GIF_DATA_AD(gs_dma_buf, uv,
		GS_SET_UV((source_left << 4) + 8, (hud_top << 4) + 8));
	GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(0, hud_top << 4, 0));
	GIF_DATA_AD(gs_dma_buf, uv,
		GS_SET_UV((source_right << 4) + 8, (h << 4) + 8));
	GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(w << 4, h << 4, 0));
}

static void draw_hud_overlay(uint16 w, uint16 h, int hud_top,
	int hud_source_x)
{
	int source_left;
	int source_right;

	if (hud_top < 0 || hud_top >= h)
		return;

	/* Quake draws the single-player status bar into a centered 320-pixel
	 * software region at 640-wide modes. Reapply that completed region after
	 * every direct 3D pass so world/entity geometry cannot cover the HUD. */
	if (w == 640)
	{
		source_left = hud_source_x;
		source_right = hud_source_x + 320;
	}
	else
	{
		source_left = 0;
		source_right = w;
	}

	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, 16, 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, scissor_1,
		GS_SCISSOR(0, max_x, 0, max_y));
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
	GIF_DATA_AD(gs_dma_buf, test_1,
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex1_1,
		GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex0_1,
		GS_SET_TEX0(indexed_texture[draw_buffer] >> 6,
			indexed_texture_stride / 64, GS_PSM_8,
			texture_log2(w), texture_log2(h), 1, 1,
			texture_clut >> 6, GS_PSM_32, 0, 0, 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
	draw_hud_sprite(source_left, source_right, w, h, hud_top);
	SEND_GS_PACKET(gs_dma_buf);
}
#endif

#ifdef PS2_GS_WARP
void PS2_GS_WarpPalette(const unsigned char *pal)
{
    static uint32 colors[256] __attribute__((aligned(64)));
    if (warp_clut < 0 || !indexed_presenter_ready) return;
    for (int i = 0; i < 256; ++i) {
        int j = (i & ~24) | ((i & 8) << 1) | ((i & 16) >> 1);
        colors[j] = pal[3*i] | (pal[3*i+1] << 8) | (pal[3*i+2] << 16) | 0x80000000u;
    }
    upload_image(warp_clut, 64, GS_PSM_32, 16, 16, colors, sizeof(colors));
}

/* The underwater frame uses neither alias rendering nor its upload scratch.
 * The buffer lives through VID_Update, unlike R_RenderView's stack buffer. */
static int gs_warp_enabled, gs_warp_pending;
#ifdef PS2_GS_WARP_NATIVE
static int gs_warp_native_scene;
static uint64 gs_warp_tint;

void PS2_GS_WarpTint(const int rgb[3], int percent)
{
    /* GS source alpha uses 128 for unity, Quake uses 256. */
    gs_warp_tint = percent > 0 ? GS_RGBAQ(rgb[0], rgb[1], rgb[2],
        percent >= 256 ? 128 : (percent + 1) / 2, 0) : 0;
}

int PS2_GS_WarpCanRenderScene(void)
{
    return gs_warp_enabled && frame_width == 640 && max_y == 223 && frame_psm == GS_PSM_32;
}

void PS2_GS_WarpUseNativeScene(void)
{
    gs_warp_native_scene = 1;
}

int PS2_GS_WarpNativeScene(void)
{
    return gs_warp_pending && gs_warp_native_scene;
}
#endif
static struct {
    int x, y, w, h, sx, sy, sw, sh, amplitude;
    const int *sine;
} gs_warp;

void PS2_GS_WarpBegin(int enabled)
{
    gs_warp_enabled = enabled && warp_clut >= 0 && indexed_presenter_ready && alias_texture_clut_ready &&
        depth_buffer_ready;
    gs_warp_pending = 0;
#ifdef PS2_GS_WARP_NATIVE
    gs_warp_native_scene = 0;
    gs_warp_tint = 0;
#endif
}

unsigned char *PS2_GS_WarpBuffer(void)
{
    return gs_warp_enabled ? alias_texture_upload_data : NULL;
}

int PS2_GS_WarpQueued(void)
{
    return gs_warp_pending;
}

int PS2_GS_WarpQueue(int x, int y, int w, int h, int sx, int sy, int sw, int sh,
    const int *sine, int amplitude)
{
    if (!gs_warp_enabled || w <= 0 || h <= 0 || sx < 0 || sy < 0 ||
        sw <= 0 || sh <= 0 || sx + sw > GS_WARP_WIDTH || sy + sh > GS_WARP_HEIGHT)
        return 0;
    gs_warp.x = x; gs_warp.y = y; gs_warp.w = w; gs_warp.h = h;
    gs_warp.sx = sx; gs_warp.sy = sy; gs_warp.sw = sw; gs_warp.sh = sh;
    gs_warp.sine = sine; gs_warp.amplitude = amplitude;
    gs_warp_pending = 1;
    return 1;
}

/* Each axis is linear over runs of equal sine offsets on the other axis. */
static int warp_run_end(const int *sine, int first, int limit)
{
    int end = first + 1;
    while (end < limit && sine[end] == sine[first]) ++end;
    return end;
}

static void send_warp_sprites(int sprites)
{
    /* REGLIST packs UV/XYZ2 for both vertices in two qwords per sprite. */
    gs_dma_buf[0] |= (uint64)sprites;
    gs_dma_buf_dma_size = 1 + sprites * 2;
    SEND_GS_PACKET(gs_dma_buf);
}

static void draw_warp_pass(void)
{
    const int *sine = gs_warp.sine;
    const float u_scale = 16.0f * gs_warp.sw / gs_warp.w * gs_warp.sw /
        (gs_warp.sw + gs_warp.amplitude);
    const float v_scale = 16.0f * gs_warp.sh / gs_warp.h * gs_warp.sh /
        (gs_warp.sh + gs_warp.amplitude);

    uint64 warp_tex0 = GS_SET_TEX0(alias_texture >> 6, GS_ALIAS_TEXTURE_WIDTH / 64,
        GS_PSM_8, 9, 8, 1, 1, warp_clut >> 6, GS_PSM_32, 0, 0, 1);
#ifdef PS2_GS_WARP_NATIVE
    if (gs_warp_native_scene) {
        /* World and entities have finished with Z32. Reuse its pages for the
         * disjoint RGB copy so the warp never samples its active framebuffer. */
        BEGIN_GS_PACKET(gs_dma_buf);
        GIF_TAG_AD(gs_dma_buf, 4, 1, 0, 0, 0);
        GIF_DATA_AD(gs_dma_buf, bitbltbuf, GS_BITBLTBUF(frame_buffer[draw_buffer] >> 6,
            frame_width / 64, GS_PSM_32, depth_buffer >> 6, GS_WARP_WIDTH / 64, GS_PSM_32));
        GIF_DATA_AD(gs_dma_buf, trxpos, GS_TRXPOS(gs_warp.sx, gs_warp.sy, gs_warp.sx, gs_warp.sy, 0));
        GIF_DATA_AD(gs_dma_buf, trxreg, GS_TRXREG(gs_warp.sw, gs_warp.sh));
        GIF_DATA_AD(gs_dma_buf, trxdir, GS_TRXDIR(XDIR_GS_GS));
        SEND_GS_PACKET(gs_dma_buf);
        warp_tex0 = GS_SET_TEX0(depth_buffer >> 6, GS_WARP_WIDTH / 64,
            GS_PSM_32, 9, 8, 1, 1, 0, 0, 0, 0, 0);
    } else
#endif
    upload_image(alias_texture, GS_ALIAS_TEXTURE_WIDTH, GS_PSM_8, GS_WARP_WIDTH,
        GS_WARP_HEIGHT, alias_texture_upload_data, GS_WARP_WIDTH * GS_WARP_HEIGHT);
    BEGIN_GS_PACKET(gs_dma_buf);
    GIF_TAG_AD(gs_dma_buf, 12, 1, 0, 0, 0);
    GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
    GIF_DATA_AD(gs_dma_buf, frame_1,
        GS_FRAME(frame_buffer[draw_buffer] >> 11, frame_width / 64, frame_psm, 0));
    GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
    GIF_DATA_AD(gs_dma_buf, zbuf_1, GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
    GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
    GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
    GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
    GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
    GIF_DATA_AD(gs_dma_buf, tex0_1, warp_tex0);
    GIF_DATA_AD(gs_dma_buf, clamp_1, GS_SET_CLAMP(2, 2, gs_warp.sx,
        gs_warp.sx + gs_warp.sw - 1, gs_warp.sy, gs_warp.sy + gs_warp.sh - 1));
    GIF_DATA_AD(gs_dma_buf, prim, GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
    GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
    SEND_GS_PACKET(gs_dma_buf);

    BEGIN_GS_PACKET(gs_dma_buf);
    const uint64 registers = GS_REG_UV | (GS_REG_XYZ2 << 4) |
        (GS_REG_UV << 8) | (GS_REG_XYZ2 << 12);
    GIF_TAG(gs_dma_buf, 0, 1, 0, 0, 1, 4, registers);
    int sprites = 0;
    for (int y = 0; y < gs_warp.h;) {
        int next_y = warp_run_end(sine, y, gs_warp.h);
        for (int x = 0; x < gs_warp.w;) {
            int next_x = warp_run_end(sine, x, gs_warp.w);
            int u0 = gs_warp.sx * 16 + (int)((x + sine[y]) * u_scale);
            int u1 = gs_warp.sx * 16 + (int)((next_x + sine[y]) * u_scale);
            int v0 = gs_warp.sy * 16 + (int)((y + sine[x]) * v_scale);
            int v1 = gs_warp.sy * 16 + (int)((next_y + sine[x]) * v_scale);
            gs_dma_buf[gs_dma_buf_cur++] = GS_SET_UV(u0, v0);
            gs_dma_buf[gs_dma_buf_cur++] = GS_XYZ2((gs_warp.x + x) * 16, (gs_warp.y + y) * 16, 0);
            gs_dma_buf[gs_dma_buf_cur++] = GS_SET_UV(u1, v1);
            gs_dma_buf[gs_dma_buf_cur++] = GS_XYZ2((gs_warp.x + next_x) * 16, (gs_warp.y + next_y) * 16, 0);
            if (++sprites == GS_DMA_PACKET_ITEMS / 2) {
                send_warp_sprites(sprites);
                BEGIN_GS_PACKET(gs_dma_buf);
                GIF_TAG(gs_dma_buf, 0, 1, 0, 0, 1, 4, registers);
                sprites = 0;
            }
            x = next_x;
        }
        y = next_y;
    }
    if (sprites) send_warp_sprites(sprites);
}
#ifdef PS2_GS_WARP_NATIVE
static void draw_warp_tint(void)
{
    /* Inherit warp's frame, disabled depth writes and zero origin.
     * Blend only the view, then restore textured sprites for the UI. */
    if (!gs_warp_tint) return;
    BEGIN_GS_PACKET(gs_dma_buf);
    GIF_TAG_AD(gs_dma_buf, 7, 1, 0, 0, 0);
    GIF_DATA_AD(gs_dma_buf, alpha_1, GS_ALPHA(0, 1, 0, 1, 0));
    GIF_DATA_AD(gs_dma_buf, prim, GS_PRIM(PRIM_SPRITE, 0, 0, 0, 1, 0, 0, 0, 0));
    GIF_DATA_AD(gs_dma_buf, rgbaq, gs_warp_tint);
    GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2(gs_warp.x * 16, gs_warp.y * 16, 0));
    GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2((gs_warp.x + gs_warp.w) * 16,
        (gs_warp.y + gs_warp.h) * 16, 0));
    GIF_DATA_AD(gs_dma_buf, prim, GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
    GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));
    SEND_GS_PACKET(gs_dma_buf);
}
#endif
#endif

#ifdef PS2_HUD_OPTIONS
static int aim_mode, aim_x, aim_y;
void gs_set_crosshair(int mode, int x, int y)
{
	aim_mode = mode;
	aim_x = x;
	aim_y = y;
}

/* 640x224 is stretched vertically on display. Use wider horizontal arms. */
static void draw_crosshair(void)
{
	if (!aim_mode || aim_x < 10 || aim_x > max_x - 10 ||
		aim_y < 6 || aim_y > max_y - 6) return;
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, (aim_mode == 2 ? 16 : 12), 1, 0, 0, 0);
	GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
	GIF_DATA_AD(gs_dma_buf, frame_1, GS_FRAME(frame_buffer[draw_buffer] >> 11,
		frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, scissor_1, GS_SCISSOR(0, max_x, 0, max_y));
	GIF_DATA_AD(gs_dma_buf, zbuf_1, GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
	GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
	GIF_DATA_AD(gs_dma_buf, prim, GS_PRIM(PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0));
	for (int border = 1; border >= 0; --border)
	{
		int color = border ? 0 : 255;
		GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(color, color, color, 128, 0));
		for (int arm = 0; arm < aim_mode; ++arm)
		{
			int dx = (aim_mode == 1 ? 2 : arm ? 1 : 8) + border;
			int dy = (arm ? 4 : 1) + border;
			GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2((aim_x-dx)*16, (aim_y-dy)*16, 0));
			GIF_DATA_AD(gs_dma_buf, xyz2, GS_XYZ2((aim_x+dx)*16, (aim_y+dy)*16, 0));
		}
	}
	SEND_GS_PACKET(gs_dma_buf);
}
#endif

void put_image8(uint16 w, uint16 h, unsigned char *data,
	int hud_top, int hud_source_x, int direct_scene)
{
	AP_Stage(AP_BASE);
	#ifdef PS2_GS_PROFILE
	PS2_GPBegin();
	ps2_gp_flags[GP_DIRECT] = direct_scene && PS2_GS_WorldFrameColourReady();
	ps2_gp_flags[GP_SOFTWARE] = !ps2_gp_flags[GP_DIRECT];
	ps2_gp_flags[GP_WATER] = ps2_gp_flags[GP_DIRECT] && turbulent_surface_count > 0;
	#endif
	int sprite_count = (w == 640 && hud_top < h) ? 2 : 1;
	int register_count = 10 + sprite_count * 4;
#ifdef PS2_GS_WARP
	int warp_pass = gs_warp_pending;
	gs_warp_pending = 0;
	if (warp_pass) {
#ifdef PS2_GS_WARP_NATIVE
		if (!gs_warp_native_scene)
#endif
		draw_warp_pass();
		register_count += 2; /* Opaque HUD replaces the transparent view setup. */
	}
#endif
	#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
	/* Metrics were composed before this call: publish the completed previous
	 * frame there, then count only this frame's weapon geometry packets. */
	viewmodel_geometry_packets = 0;
	#ifdef PS2_GS_ALIAS_PACKET_BATCH
	alias_geometry_packets = 0;
	#endif
	#endif
#ifdef PS2_GS_WORLD_BATCH
	register_count++;
	/* Origin reset, plus the HUD region clamp when using two sprites. */
	register_count += 1 + (sprite_count == 2);
#endif

	#ifdef PS2_GS_UPLOAD_AUDIT
 upload_image_classified(8,
 #else
 upload_image(
 #endif
 indexed_texture[draw_buffer], indexed_texture_stride,
		GS_PSM_8, w, h, data, w * h);
	BEGIN_GS_PACKET(gs_dma_buf);
	GIF_TAG_AD(gs_dma_buf, register_count, 1, 0, 0, 0);
#ifdef PS2_GS_WORLD_BATCH
	GIF_DATA_AD(gs_dma_buf, xyoffset_1, GS_XYOFFSET(0, 0));
#endif
	GIF_DATA_AD(gs_dma_buf, frame_1,
		GS_FRAME(frame_buffer[draw_buffer] >> 11,
			frame_width / 64, frame_psm, 0));
	GIF_DATA_AD(gs_dma_buf, scissor_1,
		GS_SCISSOR(0, max_x, 0, max_y));
	/* Direct geometry leaves depth/alpha tests enabled.  The indexed
	 * presenter is the opaque software-frame base and must overwrite every
	 * framebuffer pixel instead of exposing the previous draw buffer. */
	GIF_DATA_AD(gs_dma_buf, test_1,
#ifdef PS2_GS_WARP
		warp_pass ? GS_SET_TEST(1, 6, 0, 0, 0, 0, 0, 0) :
#endif
		GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
#ifdef PS2_GS_WORLD_BATCH
	GIF_DATA_AD(gs_dma_buf, zbuf_1,
		GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 1));
#endif
	GIF_DATA_AD(gs_dma_buf, texflush, GS_SET_TEXFLUSH(0));
	GIF_DATA_AD(gs_dma_buf, texclut, GS_SET_TEXCLUT(1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, tex1_1, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0));
	uint64 indexed_tex0 = GS_SET_TEX0(indexed_texture[draw_buffer] >> 6,
			indexed_texture_stride / 64, GS_PSM_8,
			texture_log2(w), texture_log2(h), 1, 1,
			texture_clut >> 6, GS_PSM_32, 0, 0, 1);
#ifdef PS2_GS_WARP
	if (warp_pass) {
		GIF_DATA_AD(gs_dma_buf, tex0_1,
			GS_SET_TEX0(indexed_texture[draw_buffer] >> 6,
				indexed_texture_stride / 64, GS_PSM_8,
				texture_log2(w), texture_log2(h), 1, 1,
				alias_texture_clut >> 6, GS_PSM_32, 0, 0, 1));
	} else
#endif
	{
		/* GIF_DATA_AD emits two statements. Keep both in the else branch
		 * or an orphan register shifts every subsequent A+D pair. */
		GIF_DATA_AD(gs_dma_buf, tex0_1, indexed_tex0);
	}
	GIF_DATA_AD(gs_dma_buf, clamp_1,
		GS_SET_CLAMP(1, 1, 0, w - 1, 0, h - 1));
	GIF_DATA_AD(gs_dma_buf, prim,
		GS_PRIM(PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
	GIF_DATA_AD(gs_dma_buf, rgbaq, GS_RGBAQ(128, 128, 128, 128, 0));

	if (sprite_count == 2)
	{
		draw_indexed_sprite(0, 0, w, hud_top, 0, 0, w, hud_top);
#ifdef PS2_GS_WARP
		if (warp_pass) {
			GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
			GIF_DATA_AD(gs_dma_buf, tex0_1, indexed_tex0);
		}
#endif
#ifdef PS2_GS_WORLD_BATCH
		draw_hud_sprite(hud_source_x, hud_source_x + 320, w, h, hud_top);
#else
		draw_indexed_sprite(hud_source_x, hud_top,
			hud_source_x + 320, h, 0, hud_top, w, h);
#endif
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
	/* Menus and the console are already composed into the software frame.
	 * Keep direct scene passes from drawing over that finished image. */
	/* A88S: atomic colour ownership includes the complete direct scene. On a
	 * rejected world frame the uploaded Software framebuffer is already final;
	 * even the nominally depth-only world pass must not touch it. This also
	 * keeps direct entities from running without a validated shared GS depth. */
	if (direct_scene && PS2_GS_WorldFrameColourReady())
	{
		#ifdef PS2_GS_LIGHTMAP_COVERAGE_PROBE
#ifdef PS2_GS_WARP_NATIVE
		if (gs_warp_native_scene)
			draw_coverage_background(gs_warp.sw, gs_warp.sh, 1);
		else
			draw_coverage_background(w, hud_top > 0 && hud_top < h ? hud_top : h, 0);
#else
		draw_coverage_background(w, hud_top > 0 && hud_top < h ? hud_top : h);
#endif
		#endif
		GP_STAGE(GP_WORLD);
#ifdef PS2_A305P
		ap_row[AP_DIRECT] = 1;
#endif
		AP_Stage(AP_WORLD);
#ifdef PS2_SCENE_BENCH
        float scene_submit_start = PS2_SceneBenchPhaseStart();
        ps2_scene_submit_active = PS2_SceneBenchProfileSubmit();
        unsigned submit_ticks = ps2_scene_submit_active ? PS2_SceneBenchReadCount() : 0;
#endif
		draw_world_batch();
		AP_Stage(AP_WATER);
#ifdef PS2_SCENE_BENCH
        if (ps2_scene_submit_active)
            ps2_scene_submit_ticks[SCENE_SUBMIT_TOTAL] = PS2_SceneBenchReadCount() - submit_ticks;
        ps2_scene_submit_active = 0;
        PS2_SceneBenchPhaseEnd(SCENE_SUBMIT, scene_submit_start);
#endif
#ifdef PS2_GS_TURBULENT_DIRECT
		/* Finish world colour/depth before entity visibility masks and overlays. */
		PS2_GS_TurbulentDirectDraw();
#endif
		GP_STAGE(GP_ENTITIES);
		AP_Stage(AP_MODELS);
#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
		/* World colour remains direct, but alias occlusion uses the exact Z
		 * decisions already made by Quake's Software edge rasterizer. */
		#ifndef PS2_GS_NATIVE_WORLD_DEPTH
		if (software_depth_required)
			upload_software_depth();
		#endif
#endif
#ifdef PS2_GS_ALIAS_DIRECT
		draw_alias_scene_layer(direct_scene);
#endif
#if defined(PS2_GS_EXCLUSIVE_OWNERSHIP) && defined(PS2_GS_ALIAS_DIRECT)
		/* Restore only pixels written by software-owned entities. Their software
		 * Z-tested image already contains correct wall and self occlusion. */
		#ifndef PS2_GS_ALIAS_VISIBILITY_MASK
		draw_entity_overlay();
		#endif
#endif
#ifdef PS2_GS_SPRITE_DIRECT
		PS2_GS_SpriteDirectDraw();
#endif
#ifdef PS2_GS_PARTICLE_DIRECT
		PS2_GS_ParticleDirectDraw();
#endif

#ifdef PS2_GS_VIEWMODEL_DIRECT
		#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
		if (viewmodel_gs_colour_owner)
			PS2_GS_AliasViewModelDirectDraw();
		else
			draw_viewmodel_overlay();
		#else
		/* Clipped view-model triangles stay in Quake's software rasterizer.
		 * Restore those changed pixels after the direct world, then cover the
		 * fully captured area with the depth-correct direct alias pass. */
		#ifdef PS2_GS_VIEWMODEL_VISIBILITY_MASK
		/* Give the final weapon its own exact Software coverage stencil. The
		 * overlay writes destination alpha only at opaque weapon pixels. */
		clear_framebuffer_alpha();
		#endif
		draw_viewmodel_overlay();
		PS2_GS_AliasViewModelDirectDraw();
		#endif
#else
		draw_viewmodel_overlay();
#endif
		/* HUD is software-composed, but must be the final visible scene layer. */
		GP_STAGE(GP_OVERLAYS);
		AP_Stage(AP_OVERLAY);
#ifdef PS2_GS_WARP_NATIVE
		if (gs_warp_native_scene) {
			draw_warp_pass();
			draw_warp_tint();
#ifdef PS2_VISUAL_TEST
			if (gs_warp_tint) PS2_VisualTintSubmitted();
#endif
			/* The indexed view has already been uploaded. Draw it over the
			 * warp with the transparent palette, without a second upload. */
			BEGIN_GS_PACKET(gs_dma_buf);
			GIF_TAG_AD(gs_dma_buf, 8, 1, 0, 0, 0);
			GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(1, 6, 0, 0, 0, 0, 0, 0));
			GIF_DATA_AD(gs_dma_buf, tex0_1, GS_SET_TEX0(indexed_texture[draw_buffer] >> 6,
				indexed_texture_stride / 64, GS_PSM_8, texture_log2(w), texture_log2(h),
				1, 1, alias_texture_clut >> 6, GS_PSM_32, 0, 0, 1));
			GIF_DATA_AD(gs_dma_buf, clamp_1, GS_SET_CLAMP(1, 1, 0, w - 1, 0, h - 1));
			draw_indexed_sprite(0, 0, w, hud_top, 0, 0, w, hud_top);
			GIF_DATA_AD(gs_dma_buf, test_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 0));
			SEND_GS_PACKET(gs_dma_buf);
		}
#endif
		draw_hud_overlay(w, h, hud_top, hud_source_x);
#if defined(PS2_GS_EXCLUSIVE_OWNERSHIP) && defined(PS2_GS_ALIAS_DIRECT)
#ifdef PS2_A306W
		extern int ps2_notify_height;
		extern unsigned char ps2_notify_pixels[];
		if (ps2_notify_height && !metrics_overlay_active && !gs_warp_native_scene)
			draw_indexed_overlay(640, ps2_notify_height, ps2_notify_pixels, 0, 0);
#endif
		draw_metrics_overlay(
#ifdef PS2_GS_WARP_NATIVE
			gs_warp_native_scene
#else
			0
#endif
			);
#endif
	}
#ifdef PS2_GS_WARP
	/* Warp owns the scene, so composite the diagnostics after its last sprite. */
	if (warp_pass)
#ifdef PS2_GS_WARP_NATIVE
		if (!gs_warp_native_scene)
#endif
		draw_metrics_overlay(1);
#endif
#endif

#ifdef PS2_HUD_OPTIONS
	draw_crosshair();
#endif
	GP_STAGE(GP_VSYNC);
	AP_Stage(AP_FINISH);
	GS_WaitForPresent();
	GP_STAGE(GP_REST);
	#ifdef PS2_GS_SPAN_COLOR_OWNERSHIP
	/* A frame with omitted Software colour is never exposed unless its complete
	 * GS replacement passed the current frame's atomic validation. Retain the
	 * old front buffer for one refresh; BeginFrame disables ownership next. */
	if (!PS2_GS_WorldColourOwnershipPresentable(direct_scene))
	{
#if defined(PS2_SCENE_BENCH) && defined(PS2_DEMO1_BENCHMARK)
        CL_PS2_DemoNpotCount(DEMO_NPOT_HELD);
#endif
		#ifdef PS2_GS_PROFILE
		ps2_gp_flags[GP_HELD] = 1;
		PS2_GPEnd();
		#endif
		return;
	}
	#endif
	GS_SET_DISPFB2(frame_buffer[draw_buffer] >> 11,
		frame_width / 64, frame_psm, 0, 0);
#ifdef PS2_VISUAL_TEST
	PS2_VisualCapture(frame_buffer[draw_buffer], w, h, frame_psm);
#endif
	draw_buffer ^= 1;
#ifdef PS2_DEMO_WARP_GS_AB
	if (warp_pass) CL_PS2_DemoWarpPresentedGS();
#endif
#ifdef PS2_SCENE_BENCH
    PS2_SceneBenchPresent(direct_scene && PS2_GS_WorldFrameColourReady());
#endif
#ifdef PS2_GS_PROFILE
	PS2_GPEnd();
#endif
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
