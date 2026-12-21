/*
 * Copyright (C) 2026 Quake for PlayStation 2 contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Experimental PSMT8 texture streaming cache for the PS2 GS backend.
 */

#ifndef PS2_GS_TEXTURE_H
#define PS2_GS_TEXTURE_H
#include "ps2_world_audit.h"

#ifdef PS2_GS_NATIVE_SKY
#include "ps2_native_sky.h"
int PS2_GS_SkyAdd(const ps2_sky_point_t *polygon, int count, const ps2_sky_view_t *view);
int PS2_GS_SkyTriangleCount(void);
#endif

#ifdef PS2_GS_UPLOAD_AUDIT
/* Per cache segment; milliseconds are inclusive synchronous transfer costs. */
typedef struct ps2_upload_audit_s {
    unsigned calls[9], bytes[9]; /* base, LM check, sky, other, LM draw, model, overlay, water, presenter */
    double ms[9];
    unsigned npot_calls, light_builds, sky_builds;
    double npot_ms, light_ms, sky_ms;
    int base_hits, base_evictions, light_hits, light_slots;
} ps2_upload_audit_t;
const ps2_upload_audit_t *PS2_GS_GetUploadAudit(void);
void PS2_GS_UploadAuditFinishFrame(void);
#endif

typedef struct msurface_s msurface_t;
struct espan_s;

#ifdef PS2_GS_GLQUAKE_DEBUG
int PS2_GS_WorldDebugMode(void);
#endif
#ifdef PS2_GS_GLQUAKE_LIGHTING
int PS2_GS_WorldFullbright(void);
#endif

typedef struct ps2_gs_texture_stats_s
{
	int touches;
	int hits;
	int uploads;
	int evictions;
	int rejected;
	int world_candidates;
	int world_queued;
	int world_clipped;
	int world_clip_rejected;
	int world_invalid_rejected;
	int world_near_rejected;
	int world_range_rejected;
	int world_uv_rejected;
	int world_rejected;
	int world_dropped;
	int world_depth_queued;
	int world_depth_skipped;
	int world_frame_ready;
	int world_frame_reason;
	int world_preflight_textures;
	int world_preflight_lightmaps;
	int world_preflight_reason;
	int world_preflight_width;
	int world_preflight_height;
	int world_plan_texture_uploads;
	int world_plan_lightmap_uploads;
	int world_plan_lightmap_texels;
	int world_stage_lightmap_texels;
	int world_replay_lightmap_uploads;
	int world_replay_lightmap_texels;
	unsigned int world_replay_lightmap_checksum;
	int world_resident_textures;
	int world_upload_lightmap_uploads;
	int world_upload_lightmap_texels;
	int world_colour_active;
	int world_colour_surfaces;
	int world_colour_surfaces_expected;
	int world_colour_lightmaps;
	int world_colour_lightmaps_expected;
	int world_drawn;
	int world_triangles;
	int brush_entities;
	int brush_entities_visible;
	int brush_surfaces;
	int brush_capture_candidates;
	int brush_capture_ready;
	int brush_capture_rejected;
	int brush_capture_vertices;
	unsigned int brush_capture_checksum;
	int brush_span_surfaces;
	int brush_span_fragments;
	int lightmap_surfaces;
	int lightmap_dynamic;
	int lightmap_texels;
	int lightmap_cache_hits;
	int lightmap_cache_uploads;
	int lightmap_cache_slots;
	int alias_models;
	int alias_triangles;
	int alias_owned_models;
	int alias_viewmodel_triangles;
	int alias_dropped;
	int sprite_models;
	int sprite_triangles;
	int sprite_dropped;
	int particles;
	int particles_dropped;
	int turbulent_surfaces;
	int turbulent_triangles;
	int turbulent_dropped;
} ps2_gs_texture_stats_t;

#define PS2_GS_WORLD_PROBE_MAX_VERTS 24
/* Match Quake's default complete software surface pool.  This queue lives in
 * EE RAM and does not consume additional GS VRAM. */
#define PS2_GS_WORLD_BATCH_MAX_SURFACES 800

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

typedef struct ps2_gs_alias_probe_vertex_s
{
	float x;
	float y;
	float s;
	float t;
	int light;
	int inverse_z;
} ps2_gs_alias_probe_vertex_t;

typedef struct ps2_gs_sprite_vertex_s
{
	float x;
	float y;
	float s;
	float t;
	float inverse_z;
} ps2_gs_sprite_vertex_t;

void PS2_GS_TextureCacheReset(void);
void PS2_GS_TextureCacheBeginFrame(void);
int PS2_GS_TextureCacheTouch(const void *key, int width, int height,
	const unsigned char *pixels);
int PS2_GS_TextureCacheRefresh(const void *key, int width, int height,
	const unsigned char *pixels);
const ps2_gs_texture_stats_t *PS2_GS_GetTextureStats(void);
void PS2_GS_WorldProbeConsider(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count,
	float screen_area);
int PS2_GS_WorldBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe);
#ifdef PS2_GS_LIFT_DEPTH
void PS2_GS_SetLastBrushDepthPlane(float origin, float u, float v);
#endif
int PS2_GS_BrushBatchAdd(int texture_slot, const void *texture_key,
	int texture_width, int texture_height,
	const unsigned char *texture_pixels,
	int lightmap_width, int lightmap_height,
	const unsigned char *lightmap_samples,
	const unsigned char *lightmap_styles, const int *lightmap_scales,
	int ambient_light, int lightmap_dynamic,
	msurface_t *lightmap_surface,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count, int clipped,
	int depth_safe);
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
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t);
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
	int s_adjust, int t_adjust, int texture_min_s, int texture_min_t);
void PS2_GS_WorldBatchCandidate(void);
void PS2_GS_WorldBatchReject(void);
void PS2_GS_WorldBatchClipReject(void);
void PS2_GS_WorldBatchNearReject(void);
void PS2_GS_WorldBatchRangeReject(void);
void PS2_GS_WorldBatchUVReject(void);
void PS2_GS_WorldFrameFinalize(void);
int PS2_GS_WorldFrameColourReady(void);
int PS2_GS_WorldColourOwnershipAllowed(void);
void PS2_GS_WorldColourOwnershipUsed(void);
int PS2_GS_WorldColourOwnershipPresentable(int direct_scene);
void PS2_GS_WorldFrameForceSoftware(void);
#ifdef PS2_WORLD_FORCE_PROFILE
enum { WFR_UNKNOWN, WFR_BATCH, WFR_STAGE, WFR_SKY, WFR_BACKGROUND,
 WFR_MESH, WFR_CLIP, WFR_PLANE, WFR_SURFACE, WFR_WATER, WFR_REPLAY, WFR_GENERIC };
void PS2_GS_WorldForceReason(int reason);
int PS2_GS_WorldFailureDetail(void);
int PS2_GS_WorldFailureMask(void);
#ifdef PS2_WORLD_SURFACE_PROFILE
enum { WSR_UNKNOWN, WSR_MESH, WSR_UV, WSR_NEAR_CLIP, WSR_FRUSTUM_CLIP,
 WSR_NEAR_GUARD, WSR_PROJECT_DEPTH, WSR_PROJECT_XY, WSR_BATCH, WSR_SPANS,
 WSR_PROBE, WSR_OTHER_FIRST };
void PS2_GS_WorldSurfaceRejectReason(int reason);
int PS2_GS_WorldSurfaceFailure(void);
#define PS2_WORLD_SURFACE_REJECT(reason, brush) do { if (!(brush)) PS2_GS_WorldSurfaceRejectReason(reason); } while (0)
#else
#define PS2_WORLD_SURFACE_REJECT(reason, brush) ((void)0)
#endif
#define PS2_WORLD_FORCE(reason) PS2_GS_WorldForceReason(reason)
#else
#define PS2_WORLD_FORCE(reason) PS2_GS_WorldFrameForceSoftware()
#define PS2_WORLD_SURFACE_REJECT(reason, brush) ((void)0)
#endif
#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
void PS2_GS_SoftwareDepthSetRequired(int required);
void PS2_GS_SetSoftwareDepth(const short *depth, unsigned int *upload,
	int width, int height);
#endif
const unsigned char *PS2_GS_WorldBatchLastStagedPixels(
	int *width, int *height);
void PS2_GS_BrushDiagnosticsBeginFrame(void);
void PS2_GS_BrushEntityCandidate(void);
void PS2_GS_BrushEntityVisible(void);
void PS2_GS_BrushSurfaceDrawn(void);
#ifdef PS2_WORLD_COST_PROFILE
int PS2_GS_WorldFailureClass(void);
#endif
void PS2_GS_BrushCaptureCandidate(void);
void PS2_GS_BrushCaptureReject(void);
void PS2_GS_BrushCaptureReady(const ps2_gs_screen_vertex_t *vertices,
	int vertex_count, int texture_width, int texture_height);
int PS2_GS_AliasProbeBeginModel(int is_viewmodel, const void *skin_pixels,
	int skin_width, int skin_height);
int PS2_GS_AliasProbeTriangle(
	const ps2_gs_alias_probe_vertex_t vertices[3], int is_viewmodel);
void PS2_GS_AliasProbeAbortModel(void);
void PS2_GS_AliasProbeCommitModel(void);
#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH
int PS2_GS_ViewModelPacketCount(void);
#ifdef PS2_GS_ALIAS_PACKET_BATCH
int PS2_GS_AliasPacketCount(void);
#endif
#endif
#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
void PS2_GS_ViewModelCaptureComplete(int success);
int PS2_GS_ViewModelResolveOwner(int eligible);
int PS2_GS_ViewModelGSColourOwner(void);
#endif
#ifdef PS2_GS_ALIAS_DIRECT
void PS2_GS_AliasDirectDraw(void);
#ifdef PS2_GS_VIEWMODEL_DIRECT
void PS2_GS_AliasViewModelDirectDraw(void);
#endif
#endif
#ifdef PS2_GS_SPRITE_DIRECT
int PS2_GS_SpriteCapture(const void *pixels, int width, int height,
	const ps2_gs_sprite_vertex_t *vertices, int vertex_count);
#ifdef PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX
void PS2_GS_SpriteFrameFinalize(int software_overlay_active);
#endif
void PS2_GS_SpriteDirectDraw(void);
#endif
#ifdef PS2_GS_PARTICLE_DIRECT
int PS2_GS_ParticleCapture(int x, int y, int width, int height,
	float inverse_z, int color);
void PS2_GS_ParticleDirectDraw(void);
#endif
#ifdef PS2_GS_TURBULENT_DIRECT
#ifdef PS2_GS_TURBULENT_SPANS
int PS2_GS_TurbulentSpanBegin(const unsigned char *pixels, const float *planes);
void PS2_GS_TurbulentSpanAdd(int x, int y, int count);
#endif
void PS2_GS_TurbulentCapture(const unsigned char *base_pixels,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count);
#ifdef PS2_GS_TURBULENT_DEPTH_FIX
int PS2_GS_TurbulentDirectPolygonCapture(const unsigned char *base_pixels,
	const ps2_gs_screen_vertex_t *vertices, int vertex_count);
#endif
#endif

#ifdef PS2_GS_WORLD_UPLOAD_CHAIN
#ifdef PS2_GS_LIGHTMAP_PAGES
void PS2_GS_LightmapPageStats(unsigned *uploads, unsigned *draws, unsigned *fallbacks);
#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
void PS2_GS_PageResidencyStats(unsigned *keeps, unsigned *drops);
#endif
#endif
void PS2_GS_WorldChainFinishFrame(void);
void PS2_GS_WorldChainStats(unsigned *joins,unsigned *qwords);
#ifdef PS2_GS_REFRESH_UPLOAD_ONCE
unsigned PS2_GS_RefreshUploadSkips(void);
#ifdef PS2_GS_WORLD_CACHE_PROTECT
void PS2_GS_WorldCacheStats(unsigned *hits, unsigned *misses, unsigned *avoids);
#endif
#endif
#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
void PS2_GS_LightmapStreamStats(unsigned *reuses, unsigned *attempts);
#endif
#endif

#endif
