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

#include "quakedef.h"
#include "ps2_gs_profile.h"
#include "ps2_visual_test.h"
#if defined(PS2_SCENE_BENCH) && defined(PS2_DEMO1_BENCHMARK)
#include "ps2_scene_bench.h"
#include "ps2_hall_audit.h"
#include "ps2_gs_texture.h"
#endif

void CL_FinishTimeDemo (void);

#ifdef PS2_BENCHMARK_NO_VSYNC
int CL_PS2_TimedemoUncapped(void)
{
	return cls.timedemo;
}
#endif

#ifdef PS2_DEMO1_BENCHMARK
#ifdef PS2_SCENE_BENCH
/* Use the normal timedemo loop for one warmup, then three ON/OFF pairs. */
static int ps2_bench_run;
static int demo_npot_frames[6];
static float demo_npot_seconds[6];
static unsigned demo_npot_counts[2][DEMO_NPOT_EVENTS];
enum { DEMO_TIME_NATIVE, DEMO_TIME_RECOVERY, DEMO_TIME_SOFTWARE, DEMO_TIME_HELD, DEMO_TIME_PATHS };
enum { DEMO_SW_WATER, DEMO_SW_ENTITY, DEMO_SW_SURFACE, DEMO_SW_DEPTH,
    DEMO_SW_GATE, DEMO_SW_RESOURCE, DEMO_SW_OTHER, DEMO_SW_REASONS };
#define DEMO_MS_BINS 256
static struct {
    unsigned histogram[DEMO_MS_BINS], paths[DEMO_TIME_PATHS], reasons[DEMO_SW_REASONS];
    double ms[DEMO_TIME_PATHS];
    unsigned samples, no_present;
} demo_frame_stats[2];
static float demo_frame_start;
static int demo_frame_run, demo_frame_event;
unsigned ps2_demo_water_failure;
float ps2_demo_world_recovery;
static unsigned demo_water_reasons[WATER_FAIL_COUNT][2];
static unsigned demo_water_recovered[2];
static double demo_recovery_ms[2], demo_water_recovery_ms[2];
#ifdef PS2_DEMO_WARP_PROFILE
static struct {
    float seconds[DEMO_WARP_PHASES];
    unsigned calls[DEMO_WARP_PHASES];
} demo_warp_frame;
static struct {
    double ms[4];
    unsigned samples, invalid;
} demo_warp_stats[2];
#ifdef PS2_DEMO_WARP_GS_AB
static unsigned demo_warp_gs_frames[2];

int CL_PS2_DemoWarpGS(void)
{
    return cls.timedemo && ps2_bench_run > 0 && ps2_bench_run < 7 && (ps2_bench_run & 1);
}

void CL_PS2_DemoWarpPresentedGS(void)
{
    if (demo_frame_run)
        ++demo_warp_gs_frames[(demo_frame_run - 1) & 1];
}
#endif

float CL_PS2_DemoWarpStart(void)
{
    return demo_frame_run ? Sys_FloatTime() : -1;
}

void CL_PS2_DemoWarpEnd(int phase, float start)
{
    if (start < 0 || !demo_frame_run) return;
    demo_warp_frame.seconds[phase] += Sys_FloatTime() - start;
    ++demo_warp_frame.calls[phase];
}

static void CL_PS2_DemoWarpSample(int mode, double ms)
{
    for (int phase = 0; phase < DEMO_WARP_PHASES; ++phase) {
        if (demo_warp_frame.calls[phase] != 1 || demo_warp_frame.seconds[phase] < 0) {
            ++demo_warp_stats[mode].invalid;
            return;
        }
    }
    const float *seconds = demo_warp_frame.seconds;
    if (seconds[DEMO_WARP_VIEW] < seconds[DEMO_WARP_EFFECT]) {
        ++demo_warp_stats[mode].invalid;
        return;
    }
    ++demo_warp_stats[mode].samples;
    demo_warp_stats[mode].ms[0] += 1000.0 * (seconds[DEMO_WARP_VIEW] - seconds[DEMO_WARP_EFFECT]);
    demo_warp_stats[mode].ms[1] += 1000.0 * seconds[DEMO_WARP_EFFECT];
    demo_warp_stats[mode].ms[2] += 1000.0 * seconds[DEMO_WARP_PRESENT];
    demo_warp_stats[mode].ms[3] += ms - 1000.0 * (seconds[DEMO_WARP_VIEW] + seconds[DEMO_WARP_PRESENT]);
}
#endif
#if defined(PS2_DEMO_GATE_PROFILE) && !defined(PS2_DEMO_WARP_PROFILE)
/* Labels follow the bit positions in R_HallGateBits(). */
static const char *const demo_gate_names[][3] = {
    {"MENU", "WARP", "NOENT"}, {"DEBUG", "PART", "MODEL"}, {"FLAT", "CULL", "ORDER"}
};
static unsigned demo_gate_counts[3][3][2];
#endif

#ifdef PS2_WATER_QUEUE_AB
unsigned ps2_demo_water_peak;
static unsigned demo_water_peak[2];

int CL_PS2_DemoWaterLimit(void)
{
#ifndef PS2_DEMO_WARP_GS_AB
    if (cls.timedemo && ps2_bench_run > 0 && ps2_bench_run < 7 && (ps2_bench_run & 1))
        return DEMO_WATER_HIGH_LIMIT;
#endif
    return DEMO_WATER_BASE_LIMIT;
}
#endif

void CL_PS2_DemoFrameBegin(void)
{
#ifdef PS2_DEMO_WARP_PROFILE
    memset(&demo_warp_frame, 0, sizeof(demo_warp_frame));
#endif
#ifdef PS2_WATER_QUEUE_AB
    ps2_demo_water_peak = 0;
#endif
    demo_frame_run = 0;
    demo_frame_event = -1;
    ps2_demo_water_failure = WATER_FAIL_UNSET;
    ps2_demo_world_recovery = 0;
    if (cls.timedemo && ps2_bench_run > 0 && ps2_bench_run < 7 &&
        host_framecount >= cls.td_startframe + 1) {
        demo_frame_run = ps2_bench_run;
        demo_frame_start = Sys_FloatTime();
    }
}

void CL_PS2_DemoFrameEnd(void)
{
    if (!demo_frame_run || !cls.timedemo || ps2_bench_run != demo_frame_run) return;
    double ms = (Sys_FloatTime() - demo_frame_start) * 1000.0;
    if (ms < 0) return;
    int mode = (demo_frame_run - 1) & 1;
#ifdef PS2_WATER_QUEUE_AB
    if (ps2_demo_water_peak > demo_water_peak[mode])
        demo_water_peak[mode] = ps2_demo_water_peak;
#endif
    unsigned bin = ms >= DEMO_MS_BINS - 1 ? DEMO_MS_BINS - 1 : (unsigned)ms;
    ++demo_frame_stats[mode].histogram[bin];
    ++demo_frame_stats[mode].samples;
    if (demo_frame_event < 0) {
        ++demo_frame_stats[mode].no_present;
        return;
    }

    int path = DEMO_TIME_NATIVE;
    if (demo_frame_event == DEMO_NPOT_SOFTWARE) {
        path = r_world_scan_status == 3 ? DEMO_TIME_RECOVERY : DEMO_TIME_SOFTWARE;
        int reason = DEMO_SW_OTHER;
        if (ps2_hall_audit.first == WFR_WATER) reason = DEMO_SW_WATER;
        else if (ps2_hall_audit.scene_reject == 2) reason = DEMO_SW_ENTITY;
        else if (ps2_hall_audit.scene_reject == 1) reason = DEMO_SW_SURFACE;
        else if (ps2_hall_audit.scene_reject == 3) reason = DEMO_SW_DEPTH;
        else if (ps2_hall_audit.resource || ps2_hall_audit.reason == 5 || ps2_hall_audit.reason == 6)
            reason = DEMO_SW_RESOURCE;
        else if (ps2_hall_audit.gate) reason = DEMO_SW_GATE;
        ++demo_frame_stats[mode].reasons[reason];
#ifdef PS2_DEMO_WARP_PROFILE
        if (path == DEMO_TIME_SOFTWARE && reason == DEMO_SW_GATE && (ps2_hall_audit.gate & 2))
            CL_PS2_DemoWarpSample(mode, ms);
#elif defined(PS2_DEMO_GATE_PROFILE)
        if (reason == DEMO_SW_GATE) {
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    if (ps2_hall_audit.gate & (1 << (row * 3 + column)))
                        ++demo_gate_counts[row][column][mode];
        }
#endif
        if (path == DEMO_TIME_RECOVERY)
            demo_recovery_ms[mode] += ps2_demo_world_recovery * 1000.0;
        if (reason == DEMO_SW_WATER) {
            unsigned detail = ps2_demo_water_failure;
            if (detail >= WATER_FAIL_COUNT) detail = WATER_FAIL_UNSET;
            ++demo_water_reasons[detail][mode];
            if (path == DEMO_TIME_RECOVERY) {
                ++demo_water_recovered[mode];
                demo_water_recovery_ms[mode] += ps2_demo_world_recovery * 1000.0;
            }
        }
    } else if (demo_frame_event == DEMO_NPOT_HELD) {
        path = DEMO_TIME_HELD;
    }
    ++demo_frame_stats[mode].paths[path];
    demo_frame_stats[mode].ms[path] += ms;
}

static unsigned CL_PS2_DemoP95(int mode)
{
    unsigned samples = demo_frame_stats[mode].samples;
    unsigned remaining = samples - samples / 20;
    for (unsigned bin = 0; bin < DEMO_MS_BINS; ++bin) {
        if (remaining <= demo_frame_stats[mode].histogram[bin]) return bin;
        remaining -= demo_frame_stats[mode].histogram[bin];
    }
    return DEMO_MS_BINS - 1;
}

int CL_PS2_DemoNpotEnabled(void)
{
#ifdef PS2_WATER_QUEUE_AB
    return 0;
#else
    return ps2_bench_run < 7 && (ps2_bench_run & 1);
#endif
}

void CL_PS2_DemoNpotCount(int event)
{
    if (cls.timedemo && ps2_bench_run > 0 && ps2_bench_run < 7 &&
        host_framecount >= cls.td_startframe + 1)
    {
        ++demo_npot_counts[(ps2_bench_run - 1) & 1][event];
        if (event <= DEMO_NPOT_HELD) demo_frame_event = event;
    }
}

static void CL_PS2_DemoNpotResult(int frames, float seconds)
{
    if (ps2_bench_run >= 7) return;
    if (ps2_bench_run) {
        demo_npot_frames[ps2_bench_run - 1] = frames;
        demo_npot_seconds[ps2_bench_run - 1] = seconds;
    }
    if (++ps2_bench_run < 7)
        Cbuf_AddText(PS2_BENCHMARK_COMMAND);
    else
        key_dest = key_console;
}

qboolean CL_PS2_DrawBenchmarkResults(void)
{
    if (ps2_bench_run != 7) return false;
    char line[48];
    int total[2] = {0, 0}, matched = 1;
    double seconds[2] = {0, 0};
    Draw_Fill(0, 0, vid.width, vid.height, 0);
#ifdef PS2_DEMO_WARP_GS_AB
    snprintf(line, sizeof(line), "A299U DEMO%s %dX%d WARP GS/SW",
        PS2_BENCHMARK_DEMO_NUMBER, vid.width, vid.height);
#elif defined(PS2_WATER_QUEUE_AB)
    snprintf(line, sizeof(line), "%s DEMO%s %dX%d %d/%d",
#ifdef PS2_DEMO_WARP_PROFILE
        "A298U",
#elif defined(PS2_DEMO_GATE_PROFILE)
        "A297G",
#else
        DEMO_WATER_BASE_LIMIT == 64 ? "A296Q" : "A295Q",
#endif
        PS2_BENCHMARK_DEMO_NUMBER, vid.width, vid.height,
        DEMO_WATER_HIGH_LIMIT, DEMO_WATER_BASE_LIMIT);
#else
    snprintf(line, sizeof(line), "A294W DEMO%s %dX%d ON / OFF",
        PS2_BENCHMARK_DEMO_NUMBER, vid.width, vid.height);
#endif
    Draw_String(16, 16, line);
    for (int i = 0; i < 6; i += 2) {
        matched &= demo_npot_frames[i] > 0 && demo_npot_frames[i] == demo_npot_frames[i + 1] &&
            demo_npot_seconds[i] > 0 && demo_npot_seconds[i + 1] > 0;
        for (int mode = 0; mode < 2; ++mode) {
            total[mode] += demo_npot_frames[i + mode];
            seconds[mode] += demo_npot_seconds[i + mode];
        }
        snprintf(line, sizeof(line), "PAIR %d  %.2f / %.2f FPS", i / 2 + 1,
            demo_npot_seconds[i] > 0 ? demo_npot_frames[i] / demo_npot_seconds[i] : 0,
            demo_npot_seconds[i + 1] > 0 ? demo_npot_frames[i + 1] / demo_npot_seconds[i + 1] : 0);
        Draw_String(16, 32 + 8 * (i / 2), line);
    }
    if (matched) {
        snprintf(line, sizeof(line), "AVG MS %.2f / %.2f",
            1000 * seconds[0] / total[0], 1000 * seconds[1] / total[1]);
        Draw_String(16, 56, line);
    } else {
        Draw_String(16, 56, "DEMO FRAME COUNT MISMATCH");
    }
    unsigned on_p95 = CL_PS2_DemoP95(0), off_p95 = CL_PS2_DemoP95(1);
    if (demo_frame_stats[0].samples && demo_frame_stats[1].samples)
        snprintf(line, sizeof(line), "P95 MS %u%s / %u%s",
            on_p95, on_p95 == DEMO_MS_BINS - 1 ? "+" : "",
            off_p95, off_p95 == DEMO_MS_BINS - 1 ? "+" : "");
    else
        snprintf(line, sizeof(line), "P95 MS NO SAMPLES");
    Draw_String(16, 64, line);
    static const char *path_names[] = {"NAT", "REC", "SW", "HELD"};
    for (int path = 0; path < DEMO_TIME_PATHS; ++path) {
        unsigned on = demo_frame_stats[0].paths[path], off = demo_frame_stats[1].paths[path];
        snprintf(line, sizeof(line), "%s %u/%u AVG %.1f/%.1f", path_names[path], on, off,
            on ? demo_frame_stats[0].ms[path] / on : 0, off ? demo_frame_stats[1].ms[path] / off : 0);
        Draw_String(16, 72 + 8 * path, line);
    }
    const unsigned *on = demo_frame_stats[0].reasons, *off = demo_frame_stats[1].reasons;
    snprintf(line, sizeof(line), "WATER %u/%u ENTITY %u/%u", on[0], off[0], on[1], off[1]);
    Draw_String(16, 104, line);
    snprintf(line, sizeof(line), "SURF %u/%u DEPTH %u/%u", on[2], off[2], on[3], off[3]);
    Draw_String(16, 112, line);
    snprintf(line, sizeof(line), "GATE %u/%u RES %u/%u OTHER %u/%u", on[4], off[4], on[5], off[5], on[6], off[6]);
    Draw_String(16, 120, line);
#ifdef PS2_DEMO_WARP_PROFILE
    unsigned warp_on = demo_warp_stats[0].samples, warp_off = demo_warp_stats[1].samples;
    snprintf(line, sizeof(line), "WARP FRAMES %u/%u BAD %u/%u", warp_on, warp_off,
        demo_warp_stats[0].invalid, demo_warp_stats[1].invalid);
    Draw_String(16, 136, line);
    static const char *const warp_labels[] = {"VIEW", "EFFECT", "PRESENT", "OTHER"};
    for (int phase = 0; phase < 4; ++phase) {
        if (warp_on && warp_off)
            snprintf(line, sizeof(line), "%s MS %.2f / %.2f", warp_labels[phase],
                demo_warp_stats[0].ms[phase] / warp_on, demo_warp_stats[1].ms[phase] / warp_off);
        else
            snprintf(line, sizeof(line), "%s MS NO PAIRED SAMPLES", warp_labels[phase]);
        Draw_String(16, 144 + 8 * phase, line);
    }
    snprintf(line, sizeof(line), "W NEAR %u/%u  W QUEUE %u/%u",
        demo_water_reasons[WATER_FAIL_NEAR][0], demo_water_reasons[WATER_FAIL_NEAR][1],
        demo_water_reasons[WATER_FAIL_SURFACES][0], demo_water_reasons[WATER_FAIL_SURFACES][1]);
    Draw_String(16, 184, line);
#ifdef PS2_DEMO_WARP_GS_AB
    snprintf(line, sizeof(line), "WARP GS USED %u/%u", demo_warp_gs_frames[0], demo_warp_gs_frames[1]);
    Draw_String(16, 192, line);
    if (warp_on && warp_off) {
        snprintf(line, sizeof(line), "EFFECT+OUT MS %.2f / %.2f",
            (demo_warp_stats[0].ms[1] + demo_warp_stats[0].ms[2]) / warp_on,
            (demo_warp_stats[1].ms[1] + demo_warp_stats[1].ms[2]) / warp_off);
        Draw_String(16, 200, line);
    }
#endif
#else
    unsigned rec_on = demo_frame_stats[0].paths[DEMO_TIME_RECOVERY];
    unsigned rec_off = demo_frame_stats[1].paths[DEMO_TIME_RECOVERY];
    snprintf(line, sizeof(line), "WORLD REBUILD MS %.1f / %.1f",
        rec_on ? demo_recovery_ms[0] / rec_on : 0, rec_off ? demo_recovery_ms[1] / rec_off : 0);
    Draw_String(16, 128, line);
    snprintf(line, sizeof(line), "WATER REBUILD MS %.1f / %.1f",
        demo_water_recovered[0] ? demo_water_recovery_ms[0] / demo_water_recovered[0] : 0,
        demo_water_recovered[1] ? demo_water_recovery_ms[1] / demo_water_recovered[1] : 0);
    Draw_String(16, 136, line);
#ifdef PS2_WATER_QUEUE_AB
    snprintf(line, sizeof(line), "PEAK Q %u/%u", demo_water_peak[0], demo_water_peak[1]);
    Draw_String(16, 144, line);
#endif
    static const char *water_names[] = {"UNSET", "NEAR", "MESH", "CLIP", "PROJECT", "STQ",
        "UV", "INPUT", "TEXTURE", "SURF QUEUE", "SPAN QUEUE", "SPAN BOUNDS", "SPAN Q"};
    int y = 152;
    unsigned hidden[2] = {0, 0};
    for (int i = 0; i < WATER_FAIL_COUNT; ++i) {
        unsigned hits_on = demo_water_reasons[i][0], hits_off = demo_water_reasons[i][1];
#ifdef PS2_WATER_QUEUE_AB
        if (!hits_on && !hits_off && i != WATER_FAIL_SURFACES) continue;
#else
        if (!hits_on && !hits_off) continue;
#endif
#ifdef PS2_DEMO_GATE_PROFILE
        if (y >= 184) {
#else
        if (y >= 208) {
#endif
            hidden[0] += hits_on;
            hidden[1] += hits_off;
            continue;
        }
        snprintf(line, sizeof(line), "W %s %u/%u", water_names[i], hits_on, hits_off);
        Draw_String(16, y, line);
        y += 8;
    }
    if (hidden[0] || hidden[1]) {
        snprintf(line, sizeof(line), "W MORE %u/%u", hidden[0], hidden[1]);
        Draw_String(16, y, line);
    }
#ifdef PS2_DEMO_GATE_PROFILE
    for (int row = 0; row < 3; ++row) {
        const char *const *names = demo_gate_names[row];
        unsigned (*counts)[2] = demo_gate_counts[row];
        snprintf(line, sizeof(line), "%s %u/%u %s %u/%u %s %u/%u",
            names[0], counts[0][0], counts[0][1], names[1], counts[1][0], counts[1][1],
            names[2], counts[2][0], counts[2][1]);
        Draw_String(16, 192 + 8 * row, line);
    }
#endif
#endif
    if (demo_frame_stats[0].no_present || demo_frame_stats[1].no_present) {
        snprintf(line, sizeof(line), "NO PRESENT %u/%u",
            demo_frame_stats[0].no_present, demo_frame_stats[1].no_present);
#ifdef PS2_WATER_QUEUE_AB
        Draw_String(16, 216, line);
#else
        Draw_String(16, 144, line);
#endif
    }
    return true;
}
#else
static int ps2_bench_run;
static int ps2_bench_frames[3];
static float ps2_bench_seconds[3];
#ifdef PS2_FRAME_PROFILE
static double bench_frame_seconds[FP_BUCKETS];
#ifdef PS2_OTHER_PROFILE
static double bench_other_seconds[OP_BUCKETS];
#ifdef PS2_RENDER_REST_PROFILE
static double bench_render_rest_seconds[RP_BUCKETS];
#endif
#endif
#ifdef PS2_LAZY_PROFILE
static double bench_lp[LP_BUCKETS];
#endif
static unsigned bench_frame_samples, bench_frame_negative;
#ifdef PS2_WORLD_COST_PROFILE
static double bench_world_cost_seconds[4][WC_BUCKETS];
static unsigned bench_world_cost_counts[4], bench_world_failure_counts[9];
#ifdef PS2_WORLD_FORCE_PROFILE
static unsigned bench_world_force_counts[12], bench_world_force_masks[4];
#ifdef PS2_WORLD_SURFACE_PROFILE
static unsigned bench_world_surface_counts[12];
#endif
#endif
#endif
#ifdef PS2_WORLD_SCAN_BYPASS
static unsigned bench_world_scan_counts[3];
#endif
#ifdef PS2_WORLD_DEPTH_DEFER
static unsigned bench_depth_defer_counts[3];
#endif
#ifdef PS2_WORLD_DEPTH_PROFILE
static double bench_depth_counts[3][3], bench_depth_seconds[3];
static unsigned bench_depth_max_hw;
#endif
#ifdef PS2_GS_ALIAS_DEFER_RASTER
static unsigned bench_alias_defer_counts[3];
#ifdef PS2_GS_ALIAS_DEFER_DETAIL
static unsigned bench_alias_blocker_counts[8];
#endif
#endif
#ifdef PS2_SCAN_PROFILE
static double bench_scan_seconds[SP_BUCKETS];
#endif
#ifdef PS2_WORLD_DEFER_PROFILE
static double bench_wdp_faces[WDP_BUCKETS], bench_wdp_pixels[WDP_BUCKETS],
bench_wdp_time[WDP_BUCKETS];
#endif
#ifdef PS2_CACHE_PROFILE
static double bench_cp_counts[SCP_BUCKETS], bench_cp_generate_seconds;
#endif
#ifdef PS2_GS_PROFILE
static double bench_gp_seconds[GP_BUCKETS];
static unsigned bench_gp_counts[GP_COUNTS];
#endif
#endif
#ifdef PS2_ENT_PROFILE
static double bench_ent_seconds[ENT_BUCKETS];
static unsigned bench_ent_samples;
#endif

qboolean CL_PS2_DrawBenchmarkResults(void)
{
	char line[80];
	int i, total_frames = 0;
	float total_seconds = 0;
	if (ps2_bench_run != 4)
		return false;
	Draw_Fill(0, 0, vid.width, vid.height, 0);
	Draw_String(16, 16, "DEMO1 BENCH COMPLETE");
	#if defined(PS2_GS_WORLD_PACKET_DIRECT)
    Draw_String(16, 32, "Build: A246P / DIRECT WORLD PACKET");
	#elif defined(PS2_GS_WORLD_PAIR_GEOMETRY_REUSE)
    Draw_String(16, 32, "Build: A245R / PAIR GEOMETRY REUSE");
	#elif defined(PS2_GS_WORLD_GROUP_INDEX)
    Draw_String(16, 32, "Build: A244G / WORLD GROUP INDEX");
	#elif defined(PS2_NATIVE_GS_PROFILE)
    #ifdef PS2_GS_SYNC_PROFILE
    Draw_String(16, 32, "Build: A243G / NATIVE GS SYNC");
    #else
    Draw_String(16, 32, "Build: A243G / NATIVE GS PASSES");
    #endif
	#elif defined(PS2_NATIVE_STAGE_PROFILE)
	Draw_String(16, 32, "Build: A242P / NATIVE FRAME STAGES");
	#elif defined(PS2_WORLD_SINGLE_PASS)
	Draw_String(16, 32, "Build: A241S / SINGLE WORLD WALK");
	#elif defined(PS2_NATIVE_WORLD_VERTEX_LIMIT)
	Draw_String(16, 32, "Build: A240V / NATIVE WORLD VERTEX LIMIT");
	#elif defined(PS2_WORLD_SURFACE_PROFILE)
	Draw_String(16, 32, "Build: A239S / SURFACE FAILURE DETAIL");
	#elif defined(PS2_WORLD_FORCE_PROFILE)
	Draw_String(16, 32, "Build: A238F / WORLD FAILURE DETAIL");
	#elif defined(PS2_WORLD_COST_PROFILE)
	Draw_String(16, 32, "Build: A237D / DIRECT AND RECOVERY COST");
	#elif defined(PS2_NATIVE_BRUSH_POLYGONS)
	Draw_String(16, 32, "Build: A236B / NATIVE BRUSH POLYGONS");
	#elif defined(PS2_WORLD_SCAN_BYPASS)
	Draw_String(16, 32, "Build: A235B / STATIC WORLD POLYGONS");
	#elif defined(PS2_WORLD_DEPTH_DEFER)
	Draw_String(16, 32, "Build: A234Z / DEFER WORLD DEPTH");
	#elif defined(PS2_WORLD_DEPTH_PROFILE)
	Draw_String(16, 32, "Build: A233Z / WORLD CPU DEPTH COST");
	#elif defined(PS2_GS_SPRITE_DEFER_RASTER)
	Draw_String(16, 32, "Build: A232S / NATIVE SPRITE DEPTH");
	#elif defined(PS2_GS_PARTICLE_DEFER_RASTER)
	Draw_String(16, 32, "Build: A231P / NATIVE PARTICLE DEPTH");
	#elif defined(PS2_GS_ALIAS_DEFER_DETAIL)
	Draw_String(16, 32, "Build: A230B / MIXED FRAME REASONS");
	#elif defined(PS2_GS_ALIAS_DEFER_RASTER)
	Draw_String(16, 32, "Build: A229H / DEFER ALIAS RASTER");
	#elif defined(PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT)
	Draw_String(16, 32, "Build: A228N / NATIVE ALIAS DEPTH");
	#elif defined(PS2_ALIAS_Z_PREFIX_SKIP)
	Draw_String(16, 32, "Build: A227Z / ALIAS Z PREFIX SKIP");
	#elif defined(PS2_ALIAS_SPAN_UNROLL4)
	Draw_String(16, 32, "Build: A226U / ALIAS SPAN UNROLL4");
	#elif defined(PS2_GS_ALIAS_MODEL_REUSE)
	Draw_String(16, 32, "Build: A225R / ALIAS MODEL REUSE");
	#elif defined(PS2_GS_SYNC_PROFILE)
	Draw_String(16, 32, "Build: A224D / GS SYNC DETAIL");
	#elif defined(PS2_ENTITY_MASK_WORD_SCAN)
	Draw_String(16, 32, "Build: A223S / ENTITY MASK SCAN");
	#elif defined(PS2_ALIAS_MASK_BATCH)
	Draw_String(16, 32, "Build: A222M / ALIAS MASK BATCH");
	#elif defined(PS2_ENTITY_WORK_PROFILE)
	Draw_String(16, 32, "Build: A221E / ENTITY WORK DETAIL");
	#elif defined(PS2_ALIAS_INTEGER_EDGES)
	Draw_String(16, 32, "Build: A220D / INTEGER ALIAS EDGES");
	#elif defined(PS2_SPAN_FAST_WALK)
	Draw_String(16, 32, "Build: A219S / FAST SPAN WALK");
	#elif defined(PS2_EDGE_WORK_PROFILE)
	Draw_String(16, 32, "Build: A218E / EDGE WORK DETAIL");
	#elif defined(PS2_SCAN_WORK_PROFILE)
	Draw_String(16, 32, "Build: A217S / SCAN WORK DETAIL");
	#elif defined(PS2_GS_WORLD_LARGE_JOURNAL)
	Draw_String(16, 32, "Build: A216J / JOURNAL 8192");
	#elif defined(PS2_WORLD_DEFER_PROFILE)
	Draw_String(16, 32, "Build: A215D / DEFER REASONS");
	#elif defined(PS2_GS_WORLD_FULL_COLOR_DEFER)
	Draw_String(16, 32, "Build: A214F / FULL COLOUR DEFER");
	#elif defined(PS2_GS_WORLD_PACKET_BATCH)
	Draw_String(16, 32, "Build: A213B / WORLD PACKET BATCH");
	#elif defined(PS2_GS_OVERLAY_ORIGIN_FIX)
	Draw_String(16, 32, "Build: A212O / OVERLAY ORIGIN");
	#elif defined(PS2_GS_ALIAS_TEXEL_CENTER)
	Draw_String(16, 32, "Build: A211U / ALIAS TEXEL CENTRE");
	#elif defined(PS2_GS_WORLD_ZERO_SPAN_FACES)
	Draw_String(16, 32, "Build: A210V / GS FACE VISIBILITY");
	#elif defined(PS2_GS_LIGHTMAP_COVERAGE_PROBE)
	Draw_String(16, 32, "Build: A209C / COVERAGE PROBE");
	#elif defined(PS2_GS_TURBULENT_FULL_POLYGONS)
	Draw_String(16, 32, "Build: A208W / GLQ WORLD");
	#elif defined(PS2_GS_WORLD_SUBPIXEL_GUARD)
	Draw_String(16, 32, "Build: A207G / GLQ WORLD");
	#elif defined(PS2_GS_WORLD_NEAR_POLYGONS)
	Draw_String(16, 32, "Build: A206N / GLQ WORLD");
	#elif defined(PS2_GS_WORLD_TJUNCTION_MESH)
	Draw_String(16, 32, "Build: A205J / GLQ WORLD");
	#elif defined(PS2_GS_TEXTURE_TRANSFER_TAIL)
	Draw_String(16, 32, "Build: A204T / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_POLYGON_PLANES)
	Draw_String(16, 32, "Build: A203Q / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_SPAN_PLANES)
	Draw_String(16, 32, "Build: A202P / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_LIGHTING)
	Draw_String(16, 32, "Build: A199L / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_DEBUG)
	Draw_String(16, 32, "Build: A198D / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_COVERAGE_PLANES)
	Draw_String(16, 32, "Build: A197R / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_PAIRED_PASSES) && defined(PS2_GS_LIGHTMAP_DRAW_STREAM)
	Draw_String(16, 32, "Build: A195S / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_EXACT_COVERAGE)
	Draw_String(16, 32, "Build: A194E / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_PAIRED_PASSES)
	Draw_String(16, 32, "Build: A193P / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_GEOMETRY_FIX)
	Draw_String(16, 32, "Build: A192D / GLQ WORLD");
	#elif defined(PS2_GS_GLQUAKE_WORLD)
	Draw_String(16, 32, "Build: A191G / GLQ WORLD");
	#elif defined(PS2_RENDER_REST_PROFILE)
	#ifdef PS2_ATLAS_PROFILE
	Draw_String(16, 32, "Build: A190A / ATLAS DETAIL");
	#elif defined(PS2_GS_ATLAS_SKIP_LIGHTMAPS)
	Draw_String(16, 32, "Build: A189L / RENDER REST");
	#else
	Draw_String(16, 32, "Build: A188R / RENDER REST");
	#endif
	#elif defined(PS2_OTHER_PROFILE)
	Draw_String(16, 32, "Build: A187O / OTHER DETAIL");
	#elif defined(PS2_SURFACE_CACHE_UNROLL4) && defined(PS2_FRAME_SUMMARY)
	Draw_String(16, 32, "Build: A186F / FRAME DETAIL");
	#elif defined(PS2_SURFACE_CACHE_UNROLL4) && defined(PS2_CACHE_PROFILE)
	Draw_String(16, 32, "Build: A185U / CACHE DETAIL");
	#elif defined(PS2_SURFACE_CACHE_UNROLL4)
	Draw_String(16, 32, "Build: A185U");
	#elif defined(PS2_SURFACE_CACHE_LOCAL_DRAW) && defined(PS2_CACHE_PROFILE)
	Draw_String(16, 32, "Build: A184L / CACHE DETAIL");
	#elif defined(PS2_SURFACE_CACHE_LOCAL_DRAW)
	Draw_String(16, 32, "Build: A184L");
	#elif defined(PS2_BENCHMARK_NO_VSYNC) && defined(PS2_CACHE_PROFILE)
	Draw_String(16, 32, "Build: A183U / CACHE DETAIL");
	#elif defined(PS2_BENCHMARK_NO_VSYNC)
	Draw_String(16, 32, "Build: A183U / NO VSYNC");
	#elif defined(PS2_CACHE_PROFILE)
	Draw_String(16, 32, "Build: A182C / CACHE DETAIL");
	#elif defined(PS2_SCAN_SUMMARY)
	Draw_String(16, 32, "Build: A181S / SCAN DETAIL");
	#elif defined(PS2_FRAME_SUMMARY)
	Draw_String(16, 32, "Build: A180F / FRAME DETAIL");
	#elif defined(PS2_GS_LAZY_VALUE_TUNE) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A179T / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_VALUE_TUNE)
	Draw_String(16, 32, "Build: A179T");
	#elif defined(PS2_GS_LAZY_FULL_ONLY) && !defined(PS2_GS_LAZY_VALUE_FILTER) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A178N / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_FULL_ONLY) && !defined(PS2_GS_LAZY_VALUE_FILTER)
	Draw_String(16, 32, "Build: A178N");
	#elif defined(PS2_GS_LAZY_FULL_ONLY) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A177F / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_FULL_ONLY)
	Draw_String(16, 32, "Build: A177F");
	#elif defined(PS2_GS_LAZY_VALUE_FILTER) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A176V / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_VALUE_FILTER)
	Draw_String(16, 32, "Build: A176V");
	#elif defined(PS2_GS_LAZY_EDGE4) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A175E / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_EDGE4)
	Draw_String(16, 32, "Build: A175E");
	#elif defined(PS2_LAZY_REJECT_PROFILE)
	Draw_String(16, 32, "Build: A174B / ELIGIBILITY");
	#elif defined(PS2_GS_LAZY_BLOCK16) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A174B / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_BLOCK16)
	Draw_String(16, 32, "Build: A174B");
	#elif defined(PS2_GS_LAZY_SKIP_PROJECT) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A173P / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_SKIP_PROJECT)
	Draw_String(16, 32, "Build: A173P");
	#elif defined(PS2_GS_LAZY_MASK_FILL) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A172M / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_MASK_FILL)
	Draw_String(16, 32, "Build: A172M");
	#elif defined(PS2_GS_LAZY_ROW_INDEX) && defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A171I / LAZY DETAIL");
	#elif defined(PS2_GS_LAZY_ROW_INDEX)
	Draw_String(16, 32, "Build: A171I");
	#elif defined(PS2_LAZY_PROFILE)
	Draw_String(16, 32, "Build: A170L / LAZY DETAIL");
	#elif defined(PS2_GS_WORLD_LAZY_COLOR)
	Draw_String(16, 32, "Build: A170L");
	#elif defined(PS2_COLOR_PROFILE)
	Draw_String(16, 32, "Build: A169C / COLOUR DETAIL");
	#elif defined(PS2_SCAN_PROFILE)
	Draw_String(16, 32, "Build: A169C / SCAN DETAIL");
	#elif defined(PS2_GS_TURBULENT_REUSE) && defined(PS2_GS_PROFILE)
	Draw_String(16, 32, "Build: A169C / GS DETAIL");
	#elif defined(PS2_GS_TURBULENT_REUSE) && defined(PS2_FRAME_PROFILE)
	Draw_String(16, 32, "Build: A169C / FRAME PROFILE");
	#elif defined(PS2_GS_TURBULENT_REUSE)
	Draw_String(16, 32, "Build: A169C");
	#elif defined(PS2_GS_PROFILE)
	Draw_String(16, 32, "Build: A168B / GS DETAIL");
	#elif defined(PS2_GS_TURBULENT_BATCH) && defined(PS2_FRAME_PROFILE)
	Draw_String(16, 32, "Build: A168B / FRAME PROFILE");
	#elif defined(PS2_GS_TURBULENT_BATCH)
	Draw_String(16, 32, "Build: A168B");
	#elif defined(PS2_GS_TURBULENT_SPANS) && defined(PS2_FRAME_PROFILE)
	Draw_String(16, 32, "Build: A167S / FRAME PROFILE");
	#elif defined(PS2_GS_TURBULENT_SPANS)
	Draw_String(16, 32, "Build: A167S");
	#elif defined(PS2_FRAME_PROFILE)
	Draw_String(16, 32, "Build: A165F / FRAME PROFILE");
	#elif defined(PS2_GS_ALIAS_FUSED_WALK)
	Draw_String(16, 32, "Build: A165F");
	#elif defined(PS2_GS_ALIAS_REUSE_CULL)
	Draw_String(16, 32, "Build: A164R");
	#elif defined(PS2_ENT_PROFILE_DETAIL)
	Draw_String(16, 32, "Build: A163L / ENT DETAIL");
	#elif defined(PS2_ENT_PROFILE)
	Draw_String(16, 32, "Build: A163L / ENT PROFILE");
	#elif defined(PS2_GS_ALIAS_LOCAL_STEPS)
	Draw_String(16, 32, "Build: A163L");
	#else
	Draw_String(16, 32, "Build: A162S");
	#endif
	#ifdef PS2_BENCHMARK_NO_VSYNC
	Draw_String(16, 48, "Warmup excluded. View 100 / FOV 90 / No VSync");
	#else
	Draw_String(16, 48, "Warmup excluded. View 100 / FOV 90");
	#endif
	for (i = 0; i < 3; ++i)
	{
		snprintf(line, sizeof(line), "Run %i: %i frames %.2fs %.2f fps", i + 1,
			ps2_bench_frames[i], ps2_bench_seconds[i],
			ps2_bench_frames[i] / ps2_bench_seconds[i]);
		Draw_String(16, 72 + i * 16, line);
		total_frames += ps2_bench_frames[i];
		total_seconds += ps2_bench_seconds[i];
	}
	snprintf(line, sizeof(line), "Combined: %.2f fps", total_frames / total_seconds);
	#ifdef PS2_LAZY_PROFILE
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "Mean per frame: %u samples; times in ms", bench_frame_samples);
	Draw_String(16, 136, line);
	{
		#ifdef PS2_LAZY_REJECT_PROFILE
		static const char *labels[10] = {"Surfaces tried", "Surfaces queued", "Capacity rejects",
			"Unsupported", "All spans narrow", "Neighbour coverage", "Spans inspected",
			"Spans saved", "Pixels skipped", "Queue ms"};
		static const int buckets[10] = {LP_TRIED, LP_QUEUED, LP_CAPACITY, LP_UNSUPPORTED,
			LP_NARROW, LP_NEIGHBOURS, LP_SPANS, LP_SAVED_SPANS, LP_PIXELS, LP_QUEUE};
		for (i=0;i<10;++i) {
			int bucket = buckets[i];
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				bench_lp[bucket] * (bucket<3 ? 1000.0 : 1.0) / bench_frame_samples : 0.0);
			Draw_String(16+(i/5)*320,152+(i%5)*12,line);
		}
		#else
		static const char *labels[LP_BUCKETS] = {"Queue ms", "Ordinary raster ms", "Resolve ms",
			"Surfaces tried", "Surfaces queued", "Capacity rejects", "Blocks tested",
			"Blocks skipped", "Pixels skipped", "SW replay frames"
#ifdef PS2_GS_LAZY_VALUE_FILTER
            , "Value rejects"
#endif
        };
		for (i=0;i<LP_BUCKETS;++i) {
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				bench_lp[i] * (i<3 ? 1000.0 : 1.0) / bench_frame_samples : 0.0);
			#ifdef PS2_GS_LAZY_VALUE_FILTER
            Draw_String(16+(i/6)*320,152+(i%6)*10,line);
#else
            Draw_String(16+(i/5)*320,152+(i%5)*12,line);
#endif
		}
		#endif
	}
	#elif defined(PS2_CACHE_PROFILE)
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "Mean per frame: %u samples", bench_frame_samples);
	Draw_String(16, 136, line);
	{
		static const char *labels[SCP_BUCKETS] = {"Cache calls", "Cache hits",
			"Rebuilds", "New allocations", "Dynamic misses", "Texture changes",
			"Style changes", "Pixels rebuilt"};
		for (i = 0; i < SCP_BUCKETS; ++i) {
			snprintf(line, sizeof(line), "%s: %.3f", labels[i],
				bench_frame_samples ? bench_cp_counts[i] / bench_frame_samples : 0.0);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		}
		snprintf(line, sizeof(line), "Cache TOTAL ms: %.3f", bench_frame_samples ?
			1000.0 * bench_scan_seconds[SP_CACHE] / bench_frame_samples : 0.0);
		Draw_String(336, 188, line);
		snprintf(line, sizeof(line), "Build pixels ms: %.3f", bench_frame_samples ?
			1000.0 * bench_cp_generate_seconds / bench_frame_samples : 0.0);
		Draw_String(336, 200, line);
	}
	#elif defined(PS2_WORLD_DEFER_PROFILE)
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "%u samples; F=faces/frame PX=pixels/frame MS=cache+colour", bench_frame_samples);
	Draw_String(16, 136, line);
	{
		static const char *labels[WDP_BUCKETS] = {"GS queued", "GS declined", "Brush",
			"Journal faces full", "Journal spans full", "Other unsupported"};
		double total = 0, divisor = bench_frame_samples ? bench_frame_samples : 1;
		for (i = 0; i < WDP_BUCKETS; ++i)
		{
			total += bench_wdp_time[i];
			snprintf(line, sizeof(line), "%s: F %.1f PX %.0f MS %.3f", labels[i],
				bench_wdp_faces[i] / divisor, bench_wdp_pixels[i] / divisor,
				1000.0 * bench_wdp_time[i] / divisor);
			Draw_String(16, 152 + i * 10, line);
		}
		snprintf(line, sizeof(line), "CPU cache+colour: %.3f ms; scan total: %.3f ms",
			1000.0 * total / divisor, 1000.0 * bench_scan_seconds[SP_TOTAL] / divisor);
		Draw_String(16, 212, line);
	}
	#elif defined(PS2_WORLD_DEPTH_PROFILE)
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "Samples %u HW %u REPLAY %u MIXED %u NEG %u", bench_frame_samples,
		bench_alias_defer_counts[0], bench_alias_defer_counts[1], bench_alias_defer_counts[2], bench_frame_negative);
	Draw_String(16, 136, line);
	{
		static const char *labels[10] = {"CPU Z all ms", "CPU Z HW ms", "GS prepare ms", "Edges ms", "Cache + colour ms",
			"Z spans/HW frame", "Max Z spans HW", "Z pixels/HW frame", "Journal ms", "SCAN TOTAL ms"};
		double values[10], samples = bench_frame_samples ? bench_frame_samples : 1;
		double hw = bench_alias_defer_counts[0] ? bench_alias_defer_counts[0] : 1;
		values[0] = 1000.0 * (bench_depth_seconds[0]+bench_depth_seconds[1]+bench_depth_seconds[2]) / samples;
		values[1] = 1000.0 * bench_depth_seconds[0] / hw;
		values[2] = 1000.0 * bench_scan_seconds[SP_CAPTURE] / samples;
		values[3] = 1000.0 * bench_scan_seconds[SP_EDGES] / samples;
		values[4] = 1000.0 * (bench_scan_seconds[SP_CACHE]+bench_scan_seconds[SP_COLOR]) / samples;
		values[5] = bench_depth_counts[0][1] / hw; values[6] = bench_depth_max_hw;
		values[7] = bench_depth_counts[0][2] / hw;
		values[8] = 1000.0 * bench_scan_seconds[SP_JOURNAL] / samples;
		values[9] = 1000.0 * bench_scan_seconds[SP_TOTAL] / samples;
		for (i = 0; i < 10; ++i) {
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], values[i]);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		}
	}
	#elif defined(PS2_EDGE_WORK_PROFILE)
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "Mean ms/frame: %u samples; first 5 sum to Edges TOTAL", bench_frame_samples);
	Draw_String(16, 136, line);
	{
		static const char *labels[8] = {"Insert edges", "Make visible spans",
			"Remove edges", "Step/sort edges", "Edge other", "Edges TOTAL",
			"Surfaces TOTAL", "SCAN TOTAL"};
		double values[8], divisor = bench_frame_samples ? bench_frame_samples : 1;
		values[0] = bench_scan_seconds[SP_INSERT]; values[1] = bench_scan_seconds[SP_SPANS];
		values[2] = bench_scan_seconds[SP_REMOVE]; values[3] = bench_scan_seconds[SP_STEP];
		values[4] = bench_scan_seconds[SP_EDGE_REST]; values[5] = bench_scan_seconds[SP_EDGES];
		values[6] = bench_scan_seconds[SP_CACHE] + bench_scan_seconds[SP_COLOR] +
			bench_scan_seconds[SP_Z] + bench_scan_seconds[SP_CAPTURE] +
			bench_scan_seconds[SP_JOURNAL] + bench_scan_seconds[SP_SURFACE_REST];
		values[7] = bench_scan_seconds[SP_TOTAL];
		for (i = 0; i < 8; ++i)
		{
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], 1000.0 * values[i] / divisor);
			Draw_String(16 + (i / 4) * 320, 156 + (i % 4) * 16, line);
		}
	}
	#elif defined(PS2_SCAN_PROFILE)
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "Mean ms/frame: %u samples", bench_frame_samples);
	Draw_String(16, 136, line);
	{
		static const char *labels[SP_BUCKETS] = {"Surface cache", "Colour TOTAL",
			"Software Z", "Surface rest",
#ifdef PS2_SCAN_WORK_PROFILE
			"Outer scan rest",
#else
			"Scan/audio rest",
#endif
			"SCAN TOTAL"
			#ifdef PS2_COLOR_PROFILE
			, "Colour ordinary/flat", "Colour water/portal", "Colour sky", "Colour background"
			#endif
#ifdef PS2_SCAN_WORK_PROFILE
			, "GS capture/prepare", "Journal admission", "Edge walk + spans", "In-scan audio"
#endif
		};
		for (i = 0; i < SP_BUCKETS; ++i)
		{
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				1000.0 * bench_scan_seconds[i] / bench_frame_samples : 0.0);
			#if defined(PS2_COLOR_PROFILE) || defined(PS2_SCAN_WORK_PROFILE)
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
			#else
			Draw_String(16 + (i / 3) * 320, 156 + (i % 3) * 16, line);
			#endif
		}
	}
	#elif defined(PS2_GS_PROFILE)
	Draw_String(16, 120, line);
#ifdef PS2_GS_SYNC_PROFILE
	snprintf(line, sizeof(line), "Samples %u Packets/f %.1f Uploads/f %.1f KiB/f %.1f",
		bench_frame_samples,
		bench_frame_samples ? (double)bench_gp_counts[GP_PACKETS] / bench_frame_samples : 0,
		bench_frame_samples ? (double)bench_gp_counts[GP_TRANSFERS] / bench_frame_samples : 0,
		bench_frame_samples ? (double)bench_gp_counts[GP_TRANSFER_QWORDS] / (64.0 * bench_frame_samples) : 0);
#else
	snprintf(line, sizeof(line), "Samples %u  GS %u  GS water %u  SW %u  Warp %u  Held %u",
		bench_frame_samples, bench_gp_counts[GP_DIRECT], bench_gp_counts[GP_WATER],
		bench_gp_counts[GP_SOFTWARE], bench_gp_counts[GP_WARP], bench_gp_counts[GP_HELD]);
#endif
	Draw_String(16, 136, line);
    #ifdef PS2_NATIVE_GS_PROFILE
    snprintf(line, sizeof(line), "WORLD DIRECT %u EARLY %u LATE %u",
        bench_world_scan_counts[0], bench_world_scan_counts[1], bench_world_scan_counts[2]);
    Draw_String(16, 144, line);
    #endif
	{
#ifdef PS2_GS_SYNC_PROFILE
		static const char *labels[9] = {"Packet cache flush", "Packet DMA submit",
			"Packet DMA wait", "Texture cache flush", "Texture DMA submit",
			"Texture DMA wait", "GS FINISH wait", "CPU/rest (residual)", "GS TOTAL"};
		double values[9], leaf_sum = 0;
		for (i = 0; i < 7; ++i) {
			values[i] = bench_gp_seconds[GP_PACKET_CACHE + i]; leaf_sum += values[i];
		}
		values[8] = bench_gp_seconds[GP_TOTAL]; values[7] = values[8] - leaf_sum;
		for (i = 0; i < 9; ++i) {
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				1000.0 * values[i] / bench_frame_samples : 0);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		}
#else
		static const char *labels[GP_BUCKETS] = {"Base upload/draw", "World",
			"Water tile/RGBA", "Water upload", "Water draw",
			"Entities/masks/weapon", "HUD/metrics overlays",
			#ifdef PS2_BENCHMARK_NO_VSYNC
			"GS finish wait",
			#else
			"VSync wait",
			#endif
			"Present rest", "Texture transfers", "GS TOTAL"};
		for (i = 0; i < GP_BUCKETS; ++i)
		{
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				1000.0 * bench_gp_seconds[i] / bench_frame_samples : 0.0);
			Draw_String(16 + (i / 6) * 320, 152 + (i % 6) * 12, line);
		}
#endif
	}
	#elif defined(PS2_FRAME_PROFILE)
	Draw_String(16, 120, line);
	#ifndef PS2_WORLD_COST_PROFILE
	#ifdef PS2_GS_ALIAS_DEFER_RASTER
	snprintf(line, sizeof(line), "Samples %u NEG %u HW %u REPLAY %u MIXED %u",
		bench_frame_samples, bench_frame_negative, bench_alias_defer_counts[0],
		bench_alias_defer_counts[1], bench_alias_defer_counts[2]);
	#else
	snprintf(line, sizeof(line), "Mean ms/frame: %u samples, %u negative residuals",
		bench_frame_samples, bench_frame_negative);
	#endif
	Draw_String(16, 136, line);
	#endif
	{
		#ifdef PS2_GS_ALIAS_DEFER_DETAIL
		/* A230B has its own diagnostic summary. */
		static const char *labels[8] = {"Unclassified", "Particles only", "Sprites only",
			"Particles + sprites", "Other only", "Other + particles", "Other + sprites", "All three"};
		for (i = 0; i < 8; ++i) {
			snprintf(line, sizeof(line), "%s: %u", labels[i], bench_alias_blocker_counts[i]);
			Draw_String(16 + (i / 4) * 320, 152 + (i % 4) * 12, line);
		}
		snprintf(line, sizeof(line), "Entities %.3f ms / TOTAL %.3f ms", bench_frame_samples ?
			1000.0 * bench_frame_seconds[FP_ENTITY] / bench_frame_samples : 0.0,
			bench_frame_samples ? 1000.0 * bench_frame_seconds[FP_TOTAL] / bench_frame_samples : 0.0);
		Draw_String(16, 204, line);
		#elif defined(PS2_RENDER_REST_PROFILE)
		#ifdef PS2_ATLAS_PROFILE
		static const char *labels[10] = {"Atlas sort", "Copy + side edges", "Top/bottom edges",
			"Atlas rest", "Atlas total", "Finalize rest", "World finalize",
			"Render rest total", "Measured render", "TOTAL FRAME"};
		double values[10], render = 0;
		values[0] = bench_render_rest_seconds[RP_ATLAS_SORT];
		values[1] = bench_render_rest_seconds[RP_ATLAS_ROWS];
		values[2] = bench_render_rest_seconds[RP_ATLAS_EDGES];
		values[4] = bench_render_rest_seconds[RP_ATLAS_TOTAL];
		values[3] = values[4] - values[0] - values[1] - values[2];
		values[6] = bench_render_rest_seconds[RP_FINALIZE]; values[5] = values[6] - values[4];
		values[7] = bench_other_seconds[OP_RENDER];
		for (i = FP_WORLD; i <= FP_PARTICLE; ++i) render += bench_frame_seconds[i];
		values[8] = render; values[9] = bench_frame_seconds[FP_TOTAL];
		#else
		static const char *labels[10] = {"Frame setup", "Mark leaves", "World finalize",
			"Lazy resolve", "Viewmodel resolve", "Warp", "Render rest total",
			"Unassigned render", "Measured render", "TOTAL FRAME"};
		double values[10], split = 0, render = 0;
		for (i = 0; i < RP_BUCKETS; ++i) { values[i] = bench_render_rest_seconds[i]; split += values[i]; }
		for (i = FP_WORLD; i <= FP_PARTICLE; ++i) render += bench_frame_seconds[i];
		values[6] = bench_other_seconds[OP_RENDER]; values[7] = values[6] - split;
		values[8] = render; values[9] = bench_frame_seconds[FP_TOTAL];
		#endif
		for (i = 0; i < 10; ++i) {
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				1000.0 * values[i] / bench_frame_samples : 0.0);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		}
		#elif defined(PS2_OTHER_PROFILE)
		static const char *labels[10] = {"Before screen", "Screen setup", "Render rest",
			"HUD/palette", "Unassigned rest", "Original Other", "Measured render",
			"VID prep", "GS submit/wait", "TOTAL FRAME"};
		double values[10], split = 0, render = 0;
		for (i = 0; i < OP_BUCKETS; ++i) { values[i] = bench_other_seconds[i]; split += values[i]; }
		for (i = FP_WORLD; i <= FP_PARTICLE; ++i) render += bench_frame_seconds[i];
		values[4] = bench_frame_seconds[FP_OTHER] - split;
		values[5] = bench_frame_seconds[FP_OTHER]; values[6] = render;
		values[7] = bench_frame_seconds[FP_PREP]; values[8] = bench_frame_seconds[FP_PRESENT];
		values[9] = bench_frame_seconds[FP_TOTAL];
		for (i = 0; i < 10; ++i) {
			snprintf(line, sizeof(line), "%s: %.3f", labels[i], bench_frame_samples ?
				1000.0 * values[i] / bench_frame_samples : 0.0);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		}
		#else
		#ifdef PS2_WORLD_COST_PROFILE
		snprintf(line, sizeof(line), "Samples %u D %u E %u L %u OFF %u NEG %u",
			bench_frame_samples, bench_world_cost_counts[1], bench_world_cost_counts[2],
			bench_world_cost_counts[3], bench_world_cost_counts[0], bench_frame_negative);
		Draw_String(16, 128, line);
		#ifdef PS2_WORLD_FORCE_PROFILE
        snprintf(line, sizeof(line), "CAP ONLY %u FORCE ONLY %u BOTH %u NEITHER %u",
            bench_world_force_masks[1], bench_world_force_masks[2],
            bench_world_force_masks[3], bench_world_force_masks[0]);
        Draw_String(16, 136, line);
        snprintf(line, sizeof(line), "PRIMARY DROP/FORCE %u OTHER %u",
            bench_world_failure_counts[0], bench_world_cost_counts[3] - bench_world_failure_counts[0]);
        Draw_String(16, 144, line);
        #ifdef PS2_WORLD_SURFACE_PROFILE
        { static const char *names[12] = {"Unknown surface", "Mesh", "UV range >=16", "Near clip", "Frustum clip", "Near guard",
            "Projection depth", "Projection XY", "Batch admission", "Span admission", "Probe only", "Other first cause"};
          for (i = 0; i < 12; ++i) {
            snprintf(line, sizeof(line), "%s: %u", names[i], bench_world_surface_counts[i]);
            Draw_String(16 + (i / 6) * 320, 152 + (i % 6) * 12, line);
          }
        }
        #else
        { static const char *names[12] = {"Unclassified", "Batch capacity", "Stage reject", "Sky", "Background", "Mesh",
            "Clip", "Plane", "Surface reject", "Water capture", "Colour replay", "Generic force"};
          for (i = 0; i < 12; ++i) {
            snprintf(line, sizeof(line), "%s: %u", names[i], bench_world_force_counts[i]);
            Draw_String(16 + (i / 6) * 320, 152 + (i % 6) * 12, line);
          }
        }
        #endif /* PS2_WORLD_SURFACE_PROFILE */
        #else
		snprintf(line, sizeof(line), "DROP/FORCE %u WORLD %u BRUSH %u ENTITY %u",
			bench_world_failure_counts[0], bench_world_failure_counts[1],
			bench_world_failure_counts[2], bench_world_failure_counts[3]);
		Draw_String(16, 136, line);
		snprintf(line, sizeof(line), "DEPTH %u ACCOUNT %u PREFLIGHT %u RESIDENCY %u OTHER %u",
			bench_world_failure_counts[4], bench_world_failure_counts[5],
			bench_world_failure_counts[6], bench_world_failure_counts[7], bench_world_failure_counts[8]);
		Draw_String(16, 144, line);
		{ static const char *names[10] = {"Direct TOTAL", "Direct inventory", "Direct capture", "Direct GS", "Direct ent+gun",
			"Late TOTAL", "Late inventory", "Late capture", "Late GS", "Late world rebuild"};
		  static const int parts[10] = {WC_TOTAL, WC_INVENTORY, WC_CAPTURE, WC_PRESENT, WC_ENTITIES,
			WC_TOTAL, WC_INVENTORY, WC_CAPTURE, WC_PRESENT, WC_REBUILD};
		  for (i = 0; i < 10; ++i) {
			int bucket = i < 5 ? 1 : 3;
			snprintf(line, sizeof(line), "%s: %.3f", names[i], bench_world_cost_counts[bucket] ?
				1000.0 * bench_world_cost_seconds[bucket][parts[i]] / bench_world_cost_counts[bucket] : 0.0);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		  }
		}
        #endif /* PS2_WORLD_FORCE_PROFILE */
		#else
		#ifdef PS2_NATIVE_STAGE_PROFILE
        static const char *labels[FP_BUCKETS] = {"World/PVS capture", "Brush capture",
            "Scan/audio tail", "Entities", "Weapon", "Particles", "VID prep",
            "GS submit/wait", "Other (residual)", "TOTAL FRAME"};
        #else
        static const char *labels[FP_BUCKETS] = {"World", "Brush models",
			"Scan + surfaces", "Entities", "Weapon", "Particles", "VID prep",
			"GS submit/wait", "Other (residual)", "TOTAL FRAME"};
        #endif
		for (i = 0; i < FP_BUCKETS; ++i)
		{
			snprintf(line, sizeof(line), "%s: %.3f", labels[i],
				bench_frame_samples ? 1000.0 * bench_frame_seconds[i] / bench_frame_samples : 0.0);
			Draw_String(16 + (i / 5) * 320, 152 + (i % 5) * 12, line);
		}
		#ifdef PS2_WORLD_DEPTH_DEFER
		#ifdef PS2_WORLD_SCAN_BYPASS
		snprintf(line, sizeof(line), "WORLD DIRECT %u EARLY %u LATE %u",
			bench_world_scan_counts[0], bench_world_scan_counts[1], bench_world_scan_counts[2]);
		#else
		snprintf(line, sizeof(line), "Z SKIP %u REPLAY %u FULL %u",
			bench_depth_defer_counts[0], bench_depth_defer_counts[1], bench_depth_defer_counts[2]);
		#endif
		Draw_String(16, 144, line);
		#endif
		#endif /* PS2_WORLD_COST_PROFILE */
		#endif
	}
	#elif defined(PS2_ENT_PROFILE)
	Draw_String(16, 120, line);
	snprintf(line, sizeof(line), "ENT mean ms / sampled frame (%u samples)", bench_ent_samples);
	Draw_String(16, 136, line);
	{
		static const char *labels[ENT_BUCKETS] = {
#ifdef PS2_ENTITY_WORK_PROFILE
			"Cull/light/sprites", "Model setup/rest", "SW raster + Z/mask",
			"GS triangle capture", "CPU mask clear/scan", "Vertex transform/project",
			"Triangle loop/clip"
#else
			"Other (cull/light/sprites)",
			#ifdef PS2_ENT_PROFILE_DETAIL
			"Alias model setup/rest",
			#else
			"Alias setup/transform/clip",
			#endif
			"Software raster + Z/mask", "GS triangle preparation",
			"Mask clear/overlay scan"
			#ifdef PS2_ENT_PROFILE_DETAIL
			, "Vertex transform/project", "Triangle loop/clip"
			#endif
#endif
		};
		for (i = 0; i < ENT_BUCKETS; ++i)
		{
			snprintf(line, sizeof(line), "%s: %.3f", labels[i],
				bench_ent_samples ? 1000.0 * bench_ent_seconds[i] / bench_ent_samples : 0.0);
			#ifdef PS2_ENTITY_WORK_PROFILE
			Draw_String(16 + (i / 4) * 320, 156 + (i % 4) * 16, line);
			#elif defined(PS2_ENT_PROFILE_DETAIL)
			Draw_String(16, 152 + i * 10, line);
			#else
			Draw_String(16, 152 + i * 12, line);
			#endif
		}
#ifdef PS2_ENTITY_WORK_PROFILE
		{
			double total = 0;
			for (i = 0; i < ENT_BUCKETS; ++i) total += bench_ent_seconds[i];
			snprintf(line, sizeof(line), "Entities TOTAL: %.3f", bench_ent_samples ?
				1000.0 * total / bench_ent_samples : 0.0);
			Draw_String(336, 204, line);
		}
#endif
	}
	#else
	Draw_String(16, 136, line);
	Draw_String(16, 168, "Photograph this screen.");
	Draw_String(16, 184, "Restart ELF to repeat.");
	#endif
	return true;
}

static void CL_PS2_BenchmarkResult(int frames, float seconds)
{
	int i, total_frames = 0;
	float total_seconds = 0;
	if (ps2_bench_run > 0 && ps2_bench_run <= 3)
	{
		ps2_bench_frames[ps2_bench_run - 1] = frames;
		ps2_bench_seconds[ps2_bench_run - 1] = seconds;
		#ifdef PS2_FRAME_PROFILE
		for (i = 0; i < FP_BUCKETS; ++i)
			bench_frame_seconds[i] += ps2_frame_seconds[i];
		#ifdef PS2_OTHER_PROFILE
		for (i = 0; i < OP_BUCKETS; ++i) bench_other_seconds[i] += ps2_other_seconds[i];
		#ifdef PS2_RENDER_REST_PROFILE
		for (i = 0; i < RP_BUCKETS; ++i) bench_render_rest_seconds[i] += ps2_render_rest_seconds[i];
		#endif
		#endif
		bench_frame_samples += ps2_frame_samples;
		#ifdef PS2_WORLD_COST_PROFILE
		for (i = 0; i < 4; ++i) {
			int k;
			bench_world_cost_counts[i] += ps2_world_cost_counts[i];
			for (k = 0; k < WC_BUCKETS; ++k) bench_world_cost_seconds[i][k] += ps2_world_cost_seconds[i][k];
		}
		for (i = 0; i < 9; ++i) bench_world_failure_counts[i] += ps2_world_failure_counts[i];
#ifdef PS2_WORLD_FORCE_PROFILE
 for (i = 0; i < 12; ++i) bench_world_force_counts[i] += ps2_world_force_counts[i];
 for (i = 0; i < 4; ++i) bench_world_force_masks[i] += ps2_world_force_masks[i];
#ifdef PS2_WORLD_SURFACE_PROFILE
 for (i = 0; i < 12; ++i) bench_world_surface_counts[i] += ps2_world_surface_counts[i];
#endif
#endif
		#endif
		#ifdef PS2_WORLD_SCAN_BYPASS
		for (i = 0; i < 3; ++i) bench_world_scan_counts[i] += ps2_world_scan_counts[i];
		#endif
		#ifdef PS2_WORLD_DEPTH_DEFER
		for (i = 0; i < 3; ++i) bench_depth_defer_counts[i] += ps2_depth_defer_counts[i];
		#endif
		#ifdef PS2_WORLD_DEPTH_PROFILE
		for (i = 0; i < 3; ++i) {
			int k;
			bench_depth_seconds[i] += ps2_depth_seconds[i];
			for (k = 0; k < 3; ++k) bench_depth_counts[i][k] += ps2_depth_counts[i][k];
		}
		if (ps2_depth_max_hw > bench_depth_max_hw) bench_depth_max_hw = ps2_depth_max_hw;
		#endif
		#ifdef PS2_GS_ALIAS_DEFER_RASTER
		for (i = 0; i < 3; ++i) bench_alias_defer_counts[i] += ps2_alias_defer_counts[i];
		#ifdef PS2_GS_ALIAS_DEFER_DETAIL
		for (i = 0; i < 8; ++i) bench_alias_blocker_counts[i] += ps2_alias_blocker_counts[i];
		#endif
		#endif
#ifdef PS2_WORLD_DEFER_PROFILE
		for (i = 0; i < WDP_BUCKETS; ++i)
		{
			bench_wdp_faces[i] += ps2_wdp_face_sum[i];
			bench_wdp_pixels[i] += ps2_wdp_pixel_sum[i];
			bench_wdp_time[i] += ps2_wdp_time_sum[i];
		}
#endif
#ifdef PS2_LAZY_PROFILE
		for (i=0;i<LP_BUCKETS;++i) bench_lp[i] += ps2_lp_sum[i];
#endif
		bench_frame_negative += ps2_frame_negative;
		#ifdef PS2_SCAN_PROFILE
		for (i = 0; i < SP_BUCKETS; ++i) bench_scan_seconds[i] += ps2_scan_seconds[i];
		#endif
		#ifdef PS2_CACHE_PROFILE
		for (i = 0; i < SCP_BUCKETS; ++i) bench_cp_counts[i] += ps2_cp_sum[i];
		bench_cp_generate_seconds += ps2_cp_generate_sum;
		#endif
		#ifdef PS2_GS_PROFILE
		for (i = 0; i < GP_BUCKETS; ++i) bench_gp_seconds[i] += ps2_gp_seconds[i];
		for (i = 0; i < GP_COUNTS; ++i) bench_gp_counts[i] += ps2_gp_counts[i];
		#endif
		#endif
		#ifdef PS2_ENT_PROFILE
		for (i = 0; i < ENT_BUCKETS; ++i)
			bench_ent_seconds[i] += ps2_ent_seconds[i];
		bench_ent_samples += ps2_ent_samples;
		#endif
	}
	if (++ps2_bench_run < 4)
	{
		Cbuf_AddText("timedemo demo1\n");
		return;
	}
	Con_Printf("\nDEMO1 BENCH COMPLETE\n");
	#if defined(PS2_GS_WORLD_PACKET_DIRECT)
    Con_Printf("Build: A246P / DIRECT WORLD PACKET\n");
	#elif defined(PS2_GS_WORLD_PAIR_GEOMETRY_REUSE)
    Con_Printf("Build: A245R / PAIR GEOMETRY REUSE\n");
	#elif defined(PS2_GS_WORLD_GROUP_INDEX)
    Con_Printf("Build: A244G / WORLD GROUP INDEX\n");
	#elif defined(PS2_NATIVE_GS_PROFILE)
    #ifdef PS2_GS_SYNC_PROFILE
    Con_Printf("Build: A243G / NATIVE GS SYNC\n");
    #else
    Con_Printf("Build: A243G / NATIVE GS PASSES\n");
    #endif
	#elif defined(PS2_NATIVE_STAGE_PROFILE)
	Con_Printf("Build: A242P / NATIVE FRAME STAGES\n");
	#elif defined(PS2_WORLD_SINGLE_PASS)
	Con_Printf("Build: A241S / SINGLE WORLD WALK\n");
	#elif defined(PS2_NATIVE_WORLD_VERTEX_LIMIT)
	Con_Printf("Build: A240V / NATIVE WORLD VERTEX LIMIT\n");
	#elif defined(PS2_WORLD_SURFACE_PROFILE)
	Con_Printf("Build: A239S / SURFACE FAILURE DETAIL\n");
	#elif defined(PS2_WORLD_FORCE_PROFILE)
	Con_Printf("Build: A238F / WORLD FAILURE DETAIL\n");
	#elif defined(PS2_WORLD_COST_PROFILE)
	Con_Printf("Build: A237D / DIRECT AND RECOVERY COST\n");
	#elif defined(PS2_NATIVE_BRUSH_POLYGONS)
	Con_Printf("Build: A236B / NATIVE BRUSH POLYGONS\n");
	#elif defined(PS2_WORLD_SCAN_BYPASS)
	Con_Printf("Build: A235B / STATIC WORLD POLYGONS\n");
	#elif defined(PS2_WORLD_DEPTH_DEFER)
	Con_Printf("Build: A234Z / DEFER WORLD DEPTH\n");
	#elif defined(PS2_WORLD_DEPTH_PROFILE)
	Con_Printf("Build: A233Z / WORLD CPU DEPTH COST\n");
	#elif defined(PS2_GS_SPRITE_DEFER_RASTER)
	Con_Printf("Build: A232S / NATIVE SPRITE DEPTH\n");
	#elif defined(PS2_GS_PARTICLE_DEFER_RASTER)
	Con_Printf("Build: A231P / NATIVE PARTICLE DEPTH\n");
	#elif defined(PS2_GS_ALIAS_DEFER_DETAIL)
	Con_Printf("Build: A230B / MIXED FRAME REASONS\n");
	#elif defined(PS2_GS_ALIAS_DEFER_RASTER)
	Con_Printf("Build: A229H / DEFER ALIAS RASTER\n");
	#elif defined(PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT)
	Con_Printf("Build: A228N / NATIVE ALIAS DEPTH\n");
	#elif defined(PS2_ALIAS_Z_PREFIX_SKIP)
	Con_Printf("Build: A227Z / ALIAS Z PREFIX SKIP\n");
	#elif defined(PS2_ALIAS_SPAN_UNROLL4)
	Con_Printf("Build: A226U / ALIAS SPAN UNROLL4\n");
	#elif defined(PS2_GS_ALIAS_MODEL_REUSE)
	Con_Printf("Build: A225R / ALIAS MODEL REUSE\n");
	#elif defined(PS2_GS_SYNC_PROFILE)
	Con_Printf("Build: A224D / GS SYNC DETAIL\n");
	#elif defined(PS2_ENTITY_MASK_WORD_SCAN)
	Con_Printf("Build: A223S / ENTITY MASK SCAN\n");
	#elif defined(PS2_ALIAS_MASK_BATCH)
	Con_Printf("Build: A222M / ALIAS MASK BATCH\n");
	#elif defined(PS2_ENTITY_WORK_PROFILE)
	Con_Printf("Build: A221E / ENTITY WORK DETAIL\n");
	#elif defined(PS2_ALIAS_INTEGER_EDGES)
	Con_Printf("Build: A220D / INTEGER ALIAS EDGES\n");
	#elif defined(PS2_SPAN_FAST_WALK)
	Con_Printf("Build: A219S / FAST SPAN WALK\n");
	#elif defined(PS2_EDGE_WORK_PROFILE)
	Con_Printf("Build: A218E / EDGE WORK DETAIL\n");
	#elif defined(PS2_SCAN_WORK_PROFILE)
	Con_Printf("Build: A217S / SCAN WORK DETAIL\n");
	#elif defined(PS2_GS_WORLD_LARGE_JOURNAL)
	Con_Printf("Build: A216J / JOURNAL 8192\n");
	#elif defined(PS2_WORLD_DEFER_PROFILE)
	Con_Printf("Build: A215D / DEFER REASONS\n");
	#elif defined(PS2_GS_WORLD_FULL_COLOR_DEFER)
	Con_Printf("Build: A214F / FULL COLOUR DEFER\n");
	#elif defined(PS2_GS_WORLD_PACKET_BATCH)
	Con_Printf("Build: A213B / WORLD PACKET BATCH\n");
	#elif defined(PS2_GS_OVERLAY_ORIGIN_FIX)
	Con_Printf("Build: A212O / OVERLAY ORIGIN\n");
	#elif defined(PS2_GS_ALIAS_TEXEL_CENTER)
	Con_Printf("Build: A211U / ALIAS TEXEL CENTRE\n");
	#elif defined(PS2_GS_WORLD_ZERO_SPAN_FACES)
	Con_Printf("Build: A210V / GS FACE VISIBILITY\n");
	#elif defined(PS2_GS_LIGHTMAP_COVERAGE_PROBE)
	Con_Printf("Build: A209C / COVERAGE PROBE\n");
	#elif defined(PS2_GS_TURBULENT_FULL_POLYGONS)
	Con_Printf("Build: A208W / GLQ WORLD\n");
	#elif defined(PS2_GS_WORLD_SUBPIXEL_GUARD)
	Con_Printf("Build: A207G / GLQ WORLD\n");
	#elif defined(PS2_GS_WORLD_NEAR_POLYGONS)
	Con_Printf("Build: A206N / GLQ WORLD\n");
	#elif defined(PS2_GS_WORLD_TJUNCTION_MESH)
	Con_Printf("Build: A205J / GLQ WORLD\n");
	#elif defined(PS2_GS_TEXTURE_TRANSFER_TAIL)
	Con_Printf("Build: A204T / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_POLYGON_PLANES)
	Con_Printf("Build: A203Q / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_SPAN_PLANES)
	Con_Printf("Build: A202P / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_LIGHTING)
	Con_Printf("Build: A199L / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_DEBUG)
	Con_Printf("Build: A198D / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_COVERAGE_PLANES)
	Con_Printf("Build: A197R / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_PAIRED_PASSES) && defined(PS2_GS_LIGHTMAP_DRAW_STREAM)
	Con_Printf("Build: A195S / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_EXACT_COVERAGE)
	Con_Printf("Build: A194E / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_PAIRED_PASSES)
	Con_Printf("Build: A193P / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_GEOMETRY_FIX)
	Con_Printf("Build: A192D / GLQ WORLD\n");
	#elif defined(PS2_GS_GLQUAKE_WORLD)
	Con_Printf("Build: A191G / GLQ WORLD\n");
	#elif defined(PS2_RENDER_REST_PROFILE)
	#ifdef PS2_ATLAS_PROFILE
	Con_Printf("Build: A190A / ATLAS DETAIL\n");
	#elif defined(PS2_GS_ATLAS_SKIP_LIGHTMAPS)
	Con_Printf("Build: A189L / RENDER REST\n");
	#else
	Con_Printf("Build: A188R / RENDER REST\n");
	#endif
	#elif defined(PS2_OTHER_PROFILE)
	Con_Printf("Build: A187O / OTHER DETAIL\n");
	#elif defined(PS2_SURFACE_CACHE_UNROLL4) && defined(PS2_FRAME_SUMMARY)
	Con_Printf("Build: A186F / FRAME DETAIL\n");
	#elif defined(PS2_SURFACE_CACHE_UNROLL4)
	Con_Printf("Build: A185U\n");
	#elif defined(PS2_SURFACE_CACHE_LOCAL_DRAW)
	Con_Printf("Build: A184L\n");
	#elif defined(PS2_BENCHMARK_NO_VSYNC)
	Con_Printf("Build: A183U / NO VSYNC\n");
	#elif defined(PS2_CACHE_PROFILE)
	Con_Printf("Build: A182C\n");
	#elif defined(PS2_SCAN_SUMMARY)
	Con_Printf("Build: A181S\n");
	#elif defined(PS2_FRAME_SUMMARY)
	Con_Printf("Build: A180F\n");
	#elif defined(PS2_GS_LAZY_VALUE_TUNE)
	Con_Printf("Build: A179T\n");
	#elif defined(PS2_GS_LAZY_FULL_ONLY) && !defined(PS2_GS_LAZY_VALUE_FILTER)
	Con_Printf("Build: A178N\n");
	#elif defined(PS2_GS_LAZY_FULL_ONLY)
	Con_Printf("Build: A177F\n");
	#elif defined(PS2_GS_LAZY_VALUE_FILTER)
	Con_Printf("Build: A176V\n");
	#elif defined(PS2_GS_LAZY_EDGE4)
	Con_Printf("Build: A175E\n");
	#elif defined(PS2_GS_LAZY_BLOCK16)
	Con_Printf("Build: A174B\n");
	#elif defined(PS2_GS_LAZY_SKIP_PROJECT)
	Con_Printf("Build: A173P\n");
	#elif defined(PS2_GS_LAZY_MASK_FILL)
	Con_Printf("Build: A172M\n");
	#elif defined(PS2_GS_LAZY_ROW_INDEX)
	Con_Printf("Build: A171I\n");
	#elif defined(PS2_GS_WORLD_LAZY_COLOR)
	Con_Printf("Build: A170L\n");
	#elif defined(PS2_GS_TURBULENT_REUSE)
	Con_Printf("Build: A169C\n");
	#elif defined(PS2_GS_TURBULENT_BATCH)
	Con_Printf("Build: A168B\n");
	#elif defined(PS2_GS_TURBULENT_SPANS)
	Con_Printf("Build: A167S\n");
	#elif defined(PS2_GS_ALIAS_FUSED_WALK)
	Con_Printf("Build: A165F\n");
	#elif defined(PS2_GS_ALIAS_REUSE_CULL)
	Con_Printf("Build: A164R\n");
	#elif defined(PS2_GS_ALIAS_LOCAL_STEPS)
	Con_Printf("Build: A163L\n");
	#else
	Con_Printf("Build: A162S\n");
	#endif
	#ifdef PS2_BENCHMARK_NO_VSYNC
	Con_Printf("Warmup excluded. View 100 / FOV 90 / No VSync\n");
	#else
	Con_Printf("Warmup excluded. View 100 / FOV 90\n");
	#endif
	for (i = 0; i < 3; ++i)
	{
		Con_Printf("Run %i: %i frames %.2fs %.2f fps\n", i + 1,
			ps2_bench_frames[i], ps2_bench_seconds[i],
			ps2_bench_frames[i] / ps2_bench_seconds[i]);
		total_frames += ps2_bench_frames[i];
		total_seconds += ps2_bench_seconds[i];
	}
	Con_Printf("Combined: %.2f fps\n", total_frames / total_seconds);
	Con_Printf("Photograph this result. Restart ELF to repeat.\n");
	key_dest = key_console;
}
#endif
#endif

/*
==============================================================================

DEMO CODE

When a demo is playing back, all NET_SendMessages are skipped, and
NET_GetMessages are read from the demo file.

Whenever cl.time gets past the last received message, another message is
read from the demo file.
==============================================================================
*/

/*
==============
CL_StopPlayback

Called when a demo file runs out, or the user starts a game
==============
*/
void CL_StopPlayback (void)
{
	if (!cls.demoplayback)
		return;

	fclose (cls.demofile);
	cls.demoplayback = false;
	cls.demofile = NULL;
	cls.state = ca_disconnected;

	if (cls.timedemo)
		CL_FinishTimeDemo ();
}

/*
====================
CL_WriteDemoMessage

Dumps the current net message, prefixed by the length and view angles
====================
*/
void CL_WriteDemoMessage (void)
{
	int		len;
	int		i;
	float	f;

	len = LittleLong (net_message.cursize);
	fwrite (&len, 4, 1, cls.demofile);
	for (i=0 ; i<3 ; i++)
	{
		f = LittleFloat (cl.viewangles[i]);
		fwrite (&f, 4, 1, cls.demofile);
	}
	fwrite (net_message.data, net_message.cursize, 1, cls.demofile);
	fflush (cls.demofile);
}

/*
====================
CL_GetMessage

Handles recording and playback of demos, on top of NET_ code
====================
*/
int CL_GetMessage (void)
{
	int		r, i;
	float	f;
	
	if	(cls.demoplayback)
	{
	// decide if it is time to grab the next message		
		if (cls.signon == SIGNONS)	// allways grab until fully connected
		{
			if (cls.timedemo)
			{
				if (host_framecount == cls.td_lastframe)
					return 0;		// allready read this frame's message
				cls.td_lastframe = host_framecount;
			// if this is the second frame, grab the real td_starttime
			// so the bogus time on the first frame doesn't count
				if (host_framecount == cls.td_startframe + 1)
					cls.td_starttime = realtime;
			}
			else if ( /* cl.time > 0 && */ cl.time <= cl.mtime[0])
			{
					return 0;		// don't need another message yet
			}
		}
		
	// get the next message
		fread (&net_message.cursize, 4, 1, cls.demofile);
		VectorCopy (cl.mviewangles[0], cl.mviewangles[1]);
		for (i=0 ; i<3 ; i++)
		{
			r = fread (&f, 4, 1, cls.demofile);
			cl.mviewangles[0][i] = LittleFloat (f);
		}
		
		net_message.cursize = LittleLong (net_message.cursize);
		if (net_message.cursize > MAX_MSGLEN)
			Sys_Error ("Demo message > MAX_MSGLEN");
		r = fread (net_message.data, net_message.cursize, 1, cls.demofile);
		if (r != 1)
		{
			CL_StopPlayback ();
			return 0;
		}
	
		return 1;
	}

	while (1)
	{
		r = NET_GetMessage (cls.netcon);
		
		if (r != 1 && r != 2)
			return r;
	
	// discard nop keepalive message
		if (net_message.cursize == 1 && net_message.data[0] == svc_nop)
			Con_Printf ("<-- server to client keepalive\n");
		else
			break;
	}

	if (cls.demorecording)
		CL_WriteDemoMessage ();
	
	return r;
}


/*
====================
CL_Stop_f

stop recording a demo
====================
*/
void CL_Stop_f (void)
{
	if (cmd_source != src_command)
		return;

	if (!cls.demorecording)
	{
		Con_Printf ("Not recording a demo.\n");
		return;
	}

// write a disconnect message to the demo file
	SZ_Clear (&net_message);
	MSG_WriteByte (&net_message, svc_disconnect);
	CL_WriteDemoMessage ();

// finish up
	fclose (cls.demofile);
	cls.demofile = NULL;
	cls.demorecording = false;
	Con_Printf ("Completed demo\n");
}

/*
====================
CL_Record_f

record <demoname> <map> [cd track]
====================
*/
void CL_Record_f (void)
{
	int		c;
	char	name[MAX_OSPATH];
	int		track;

	if (cmd_source != src_command)
		return;

	c = Cmd_Argc();
	if (c != 2 && c != 3 && c != 4)
	{
		Con_Printf ("record <demoname> [<map> [cd track]]\n");
		return;
	}

	if (strstr(Cmd_Argv(1), ".."))
	{
		Con_Printf ("Relative pathnames are not allowed.\n");
		return;
	}

	if (c == 2 && cls.state == ca_connected)
	{
		Con_Printf("Can not record - already connected to server\nClient demo recording must be started before connecting\n");
		return;
	}

// write the forced cd track number, or -1
	if (c == 4)
	{
		track = atoi(Cmd_Argv(3));
		Con_Printf ("Forcing CD track to %i\n", cls.forcetrack);
	}
	else
		track = -1;	

	sprintf (name, "%s/%s", com_gamedir, Cmd_Argv(1));
	
//
// start the map up
//
	if (c > 2)
		Cmd_ExecuteString ( va("map %s", Cmd_Argv(2)), src_command);
	
//
// open the demo file
//
	COM_DefaultExtension (name, ".dem");

	Con_Printf ("recording to %s.\n", name);
	cls.demofile = fopen (name, "wb");
	if (!cls.demofile)
	{
		Con_Printf ("ERROR: couldn't open.\n");
		return;
	}

	cls.forcetrack = track;
	fprintf (cls.demofile, "%i\n", cls.forcetrack);
	
	cls.demorecording = true;
}


/*
====================
CL_PlayDemo_f

play [demoname]
====================
*/
void CL_PlayDemo_f (void)
{
	char	name[256];
	int c;
	qboolean neg = false;

	if (cmd_source != src_command)
		return;

	if (Cmd_Argc() != 2)
	{
		Con_Printf ("play <demoname> : plays a demo\n");
		return;
	}

//
// disconnect from server
//
	CL_Disconnect ();
	
//
// open the demo file
//
	strcpy (name, Cmd_Argv(1));
	COM_DefaultExtension (name, ".dem");

	Con_Printf ("Playing demo from %s.\n", name);
	COM_FOpenFile (name, &cls.demofile);
	if (!cls.demofile)
	{
		Con_Printf ("ERROR: couldn't open.\n");
		cls.demonum = -1;		// stop demo loop
		return;
	}

	cls.demoplayback = true;
	cls.state = ca_connected;
	cls.forcetrack = 0;

	while ((c = getc(cls.demofile)) != '\n')
		if (c == '-')
			neg = true;
		else
			cls.forcetrack = cls.forcetrack * 10 + (c - '0');

	if (neg)
		cls.forcetrack = -cls.forcetrack;
// ZOID, fscanf is evil
//	fscanf (cls.demofile, "%i\n", &cls.forcetrack);
}

/*
====================
CL_FinishTimeDemo

====================
*/
void CL_FinishTimeDemo (void)
{
	int		frames;
	float	time;
	
	cls.timedemo = false;
	
// the first frame didn't count
	frames = (host_framecount - cls.td_startframe) - 1;
	time = realtime - cls.td_starttime;
#ifdef PS2_DEMO2_THROUGHPUT
	PS2_Demo2Finish(frames, time);
#endif
	if (!time)
		time = 1;
	Con_Printf ("%i frames %5.1f seconds %5.1f fps\n", frames, time, frames/time);
	#ifdef PS2_DEMO1_BENCHMARK
	#ifdef PS2_SCENE_BENCH
	CL_PS2_DemoNpotResult(frames, time);
	#else
	CL_PS2_BenchmarkResult(frames, time);
	#endif
	#endif
}

/*
====================
CL_TimeDemo_f

timedemo [demoname]
====================
*/
void CL_TimeDemo_f (void)
{
	if (cmd_source != src_command)
		return;

	if (Cmd_Argc() != 2)
	{
		Con_Printf ("timedemo <demoname> : gets demo speeds\n");
		return;
	}

	#if defined(PS2_DEMO1_BENCHMARK) || defined(PS2_VISUAL_TEST)
	cls.demonum = -1;
	key_dest = key_game;
	#endif
	CL_PlayDemo_f ();
	#ifdef PS2_DEMO1_BENCHMARK
	if (!cls.demoplayback)
	{
		Con_Printf("BENCH FAILED: %s could not be opened.\n", Cmd_Argv(1));
		key_dest = key_console;
		return;
	}
	#ifdef PS2_SCENE_BENCH
	PS2_SceneTextureCacheReset();
	#endif
	#endif
	
// cls.td_starttime will be grabbed at the second frame of the demo, so
// all the loading time doesn't get counted
	
	cls.timedemo = true;
	#ifdef PS2_FRAME_PROFILE
	PS2_FrameProfileReset();
	#endif
	#ifdef PS2_ENT_PROFILE
	PS2_EntReset();
	#endif
	cls.td_startframe = host_framecount;
	cls.td_lastframe = -1;		// get a new message this frame
}

