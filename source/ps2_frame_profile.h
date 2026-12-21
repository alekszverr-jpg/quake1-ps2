#ifndef PS2_FRAME_PROFILE_H
#define PS2_FRAME_PROFILE_H
#ifdef PS2_FRAME_PROFILE
enum { FP_WORLD, FP_BRUSH, FP_SCAN, FP_ENTITY, FP_WEAPON, FP_PARTICLE,
FP_PREP, FP_PRESENT, FP_OTHER, FP_TOTAL, FP_BUCKETS };
extern double ps2_frame_seconds[FP_BUCKETS];
extern unsigned ps2_frame_samples, ps2_frame_negative;
#ifdef PS2_WORLD_COST_PROFILE
enum { WC_TOTAL, WC_INVENTORY, WC_REBUILD, WC_CAPTURE, WC_PRESENT, WC_ENTITIES, WC_BUCKETS };
extern double ps2_world_cost_current[2], ps2_world_cost_seconds[4][WC_BUCKETS];
extern unsigned ps2_world_cost_counts[4], ps2_world_failure_counts[9];
extern int ps2_world_failure_class;
#ifdef PS2_WORLD_FORCE_PROFILE
extern int ps2_world_force_detail, ps2_world_force_mask;
extern unsigned ps2_world_force_counts[12], ps2_world_force_masks[4];
#ifdef PS2_WORLD_SURFACE_PROFILE
extern int ps2_world_surface_detail;
extern unsigned ps2_world_surface_counts[12];
#endif
#endif
#endif
#ifdef PS2_WORLD_SCAN_BYPASS
extern int r_world_scan_status;
extern unsigned ps2_world_scan_counts[3];
#endif
#ifdef PS2_WORLD_DEPTH_DEFER
extern int ps2_depth_defer_status;
extern unsigned ps2_depth_defer_counts[3];
#endif
#ifdef PS2_WORLD_DEPTH_PROFILE
extern unsigned ps2_depth_current[3], ps2_depth_max_hw;
extern double ps2_depth_counts[3][3], ps2_depth_seconds[3];
#endif
#ifdef PS2_GS_ALIAS_DEFER_RASTER
extern unsigned ps2_alias_defer_counts[3]; /* accepted native, recovery, mixed */
extern int r_alias_defer_status;
#ifdef PS2_GS_ALIAS_DEFER_DETAIL
extern int r_alias_defer_blockers;
extern unsigned ps2_alias_blocker_counts[8];
#endif
#endif
#ifdef PS2_WORLD_DEFER_PROFILE
enum { WDP_QUEUED, WDP_NO_GS, WDP_BRUSH, WDP_FACE_CAP,
WDP_SPAN_CAP, WDP_OTHER, WDP_BUCKETS };
extern unsigned ps2_wdp_faces[WDP_BUCKETS], ps2_wdp_pixels[WDP_BUCKETS];
extern double ps2_wdp_time[WDP_BUCKETS], ps2_wdp_face_sum[WDP_BUCKETS],
ps2_wdp_pixel_sum[WDP_BUCKETS], ps2_wdp_time_sum[WDP_BUCKETS];
#endif
#ifdef PS2_OTHER_PROFILE
enum { OP_HOST, OP_SCREEN, OP_RENDER, OP_HUD, OP_BUCKETS };
extern double ps2_other_seconds[OP_BUCKETS];
extern double ps2_screen_start, ps2_view_start, ps2_view_end, ps2_video_start;
#ifdef PS2_RENDER_REST_PROFILE
enum { RP_SETUP, RP_VISIBILITY, RP_FINALIZE, RP_LAZY, RP_VIEWMODEL, RP_WARP,
#ifdef PS2_ATLAS_PROFILE
RP_ATLAS_SORT, RP_ATLAS_ROWS, RP_ATLAS_EDGES, RP_ATLAS_TOTAL,
#endif
RP_BUCKETS };
extern double ps2_render_rest_current[RP_BUCKETS], ps2_render_rest_seconds[RP_BUCKETS];
#define PS2_RENDER_MEASURE(bucket, call) do { double rp_start = Sys_FloatTime(); \
 call; ps2_render_rest_current[bucket] += Sys_FloatTime() - rp_start; } while (0)
#else
#define PS2_RENDER_MEASURE(bucket, call) do { call; } while (0)
#endif
#endif
void PS2_FrameProfileReset(void);
void PS2_FrameProfileRecord(double now, const double *stages, int eligible);
#ifdef PS2_CACHE_PROFILE
enum { SCP_CALLS, SCP_HITS, SCP_REBUILDS, SCP_ALLOCATIONS, SCP_DLIGHT,
SCP_TEXTURE, SCP_STYLE, SCP_PIXELS, SCP_BUCKETS };
extern unsigned ps2_cp_current[SCP_BUCKETS];
extern double ps2_cp_generate_current;
extern double ps2_cp_sum[SCP_BUCKETS], ps2_cp_generate_sum;
void PS2_CacheProfileBegin(void);
#endif
#ifdef PS2_SCAN_PROFILE
enum { SP_CACHE, SP_COLOR, SP_Z, SP_SURFACE_REST, SP_SCAN_REST, SP_TOTAL,
#ifdef PS2_COLOR_PROFILE
SP_ORDINARY, SP_WATER, SP_SKY, SP_BACKGROUND,
#endif
#ifdef PS2_SCAN_WORK_PROFILE
SP_CAPTURE, SP_JOURNAL, SP_EDGES, SP_AUDIO,
#endif
#ifdef PS2_EDGE_WORK_PROFILE
SP_INSERT, SP_SPANS, SP_REMOVE, SP_STEP, SP_EDGE_REST,
#endif
SP_BUCKETS };
#ifdef PS2_EDGE_WORK_PROFILE
enum { EP_INSERT, EP_SPANS, EP_REMOVE, EP_STEP, EP_BUCKETS };
extern double ps2_edge_parts[EP_BUCKETS];
#define PS2_EDGE_TIME(bucket, expression) do { \
 double ps2_edge_started = Sys_FloatTime(); expression; \
 ps2_edge_parts[bucket] += Sys_FloatTime() - ps2_edge_started; } while (0)
#endif
#ifdef PS2_SCAN_WORK_PROFILE
extern double ps2_scan_capture_time, ps2_scan_journal_time,
ps2_scan_edges_time, ps2_scan_audio_time;
/* GNU C statement expression preserves a helper's return value and measures
 * every early return without changing its implementation or call order. */
#define PS2_SCAN_VALUE(accumulator, expression) \
 ({ double ps2_scan_start = Sys_FloatTime(); \
    int ps2_scan_result = (expression); \
    (accumulator) += Sys_FloatTime() - ps2_scan_start; ps2_scan_result; })
#endif
#ifdef PS2_COLOR_PROFILE
enum { CP_ORDINARY, CP_WATER, CP_SKY, CP_BACKGROUND, CP_BUCKETS };
extern double ps2_color_parts[CP_BUCKETS];
#endif
extern double ps2_scan_current[SP_BUCKETS], ps2_scan_seconds[SP_BUCKETS];
void PS2_ScanProfileSet(double scan, double surfaces, double cache, double color, double z);
#endif
#endif
#endif
