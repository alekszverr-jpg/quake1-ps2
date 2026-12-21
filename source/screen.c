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
// screen.c -- master for refresh, status bar, console, chat, notify, etc

#include "quakedef.h"
#include "ps2_frame_profile.h"
#include "r_local.h"
#include "ps2_a305p.h"
#ifdef PS2_GS_WARP
#include "ps2_warp.h"
extern qboolean sb_showscores;
#endif
#ifdef PS2_SCENE_BENCH
#include "ps2_scene_bench.h"
#include "ps2_gs_texture.h"
#include "ps2_hall_audit.h"
#endif

// only the refresh window will be updated unless these variables are flagged 
int			scr_copytop;
int			scr_copyeverything;

float		scr_con_current;
float		scr_conlines;		// lines of console to display

float		oldscreensize, oldfov;
cvar_t		scr_viewsize = {"viewsize","100", true};
cvar_t		scr_fov = {"fov","90"};	// 10 - 170
cvar_t		scr_conspeed = {"scr_conspeed","300"};
cvar_t		scr_centertime = {"scr_centertime","2"};
cvar_t		scr_showram = {"showram","1"};
cvar_t		scr_showturtle = {"showturtle","0"};
cvar_t		scr_showpause = {"showpause","1"};
cvar_t		scr_printspeed = {"scr_printspeed","8"};

qboolean	scr_initialized;		// ready to draw

qpic_t		*scr_ram;
qpic_t		*scr_net;
qpic_t		*scr_turtle;

int			scr_fullupdate;

int			clearconsole;
int			clearnotify;

viddef_t	vid;				// global video state

vrect_t		*pconupdate;
vrect_t		scr_vrect;

qboolean	scr_disabled_for_loading;
qboolean	scr_drawloading;
float		scr_disabled_time;
qboolean	scr_skipupdate;

qboolean	block_drawing;

void SCR_ScreenShot_f (void);

/*
===============================================================================

CENTER PRINTING

===============================================================================
*/

char		scr_centerstring[1024];
float		scr_centertime_start;	// for slow victory printing
float		scr_centertime_off;
int			scr_center_lines;
int			scr_erase_lines;
int			scr_erase_center;

/*
==============
SCR_CenterPrint

Called for important messages that should stay in the center of the screen
for a few moments
==============
*/
void SCR_CenterPrint (char *str)
{
	strncpy (scr_centerstring, str, sizeof(scr_centerstring)-1);
	scr_centertime_off = scr_centertime.value;
	scr_centertime_start = cl.time;

// count the number of lines for centering
	scr_center_lines = 1;
	while (*str)
	{
		if (*str == '\n')
			scr_center_lines++;
		str++;
	}
}

void SCR_EraseCenterString (void)
{
	int		y;

	if (scr_erase_center++ > vid.numpages)
	{
		scr_erase_lines = 0;
		return;
	}

	if (scr_center_lines <= 4)
		y = vid.height*0.35;
	else
		y = 48;

	scr_copytop = 1;
	Draw_TileClear (0, y,vid.width, 8*scr_erase_lines);
}

void SCR_DrawCenterString (void)
{
	char	*start;
	int		l;
	int		j;
	int		x, y;
	int		remaining;

// the finale prints the characters one at a time
	if (cl.intermission)
		remaining = scr_printspeed.value * (cl.time - scr_centertime_start);
	else
		remaining = 9999;

	scr_erase_center = 0;
	start = scr_centerstring;

	if (scr_center_lines <= 4)
		y = vid.height*0.35;
	else
		y = 48;

	do	
	{
	// scan the width of the line
		for (l=0 ; l<40 ; l++)
			if (start[l] == '\n' || !start[l])
				break;
		x = (vid.width - l*8)/2;
		for (j=0 ; j<l ; j++, x+=8)
		{
			Draw_Character (x, y, start[j]);	
			if (!remaining--)
				return;
		}
			
		y += 8;

		while (*start && *start != '\n')
			start++;

		if (!*start)
			break;
		start++;		// skip the \n
	} while (1);
}

void SCR_CheckDrawCenterString (void)
{
	scr_copytop = 1;
	if (scr_center_lines > scr_erase_lines)
		scr_erase_lines = scr_center_lines;

	scr_centertime_off -= host_frametime;
	
	if (scr_centertime_off <= 0 && !cl.intermission)
		return;
	if (key_dest != key_game)
		return;

	SCR_DrawCenterString ();
}

//=============================================================================

/*
====================
CalcFov
====================
*/
float CalcFov (float fov_x, float width, float height)
{
        float   a;
        float   x;

        if (fov_x < 1 || fov_x > 179)
                Sys_Error ("Bad fov: %f", fov_x);

        x = width/tan(fov_x/360*M_PI);

        a = atan (height/x);

        a = a*360/M_PI;

        return a;
}

/*
=================
SCR_CalcRefdef

Must be called whenever vid changes
Internal use only
=================
*/
static void SCR_CalcRefdef (void)
{
	vrect_t		vrect;
	float		size;

	scr_fullupdate = 0;		// force a background redraw
	vid.recalc_refdef = 0;

// force the status bar to redraw
	Sbar_Changed ();

//========================================
	
// bound viewsize
	if (scr_viewsize.value < 30)
		Cvar_Set ("viewsize","30");
	if (scr_viewsize.value > 120)
		Cvar_Set ("viewsize","120");

// bound field of view
	if (scr_fov.value < 10)
		Cvar_Set ("fov","10");
	if (scr_fov.value > 170)
		Cvar_Set ("fov","170");

	r_refdef.fov_x = scr_fov.value;
	r_refdef.fov_y = CalcFov (r_refdef.fov_x, r_refdef.vrect.width, r_refdef.vrect.height);

// intermission is always full screen	
	if (cl.intermission)
		size = 120;
	else
		size = scr_viewsize.value;

	if (size >= 120)
		sb_lines = 0;		// no status bar at all
	else if (size >= 110)
		sb_lines = 24;		// no inventory
	else
		sb_lines = 24+16+8;

// these calculations mirror those in R_Init() for r_refdef, but take no
// account of water warping
	vrect.x = 0;
	vrect.y = 0;
	vrect.width = vid.width;
	vrect.height = vid.height;

	R_SetVrect (&vrect, &scr_vrect, sb_lines);

// guard against going from one mode to another that's less than half the
// vertical resolution
	if (scr_con_current > vid.height)
		scr_con_current = vid.height;

// notify the refresh of the change
	R_ViewChanged (&vrect, sb_lines, vid.aspect);
}


/*
=================
SCR_SizeUp_f

Keybinding command
=================
*/
void SCR_SizeUp_f (void)
{
	Cvar_SetValue ("viewsize",scr_viewsize.value+10);
	vid.recalc_refdef = 1;
}


/*
=================
SCR_SizeDown_f

Keybinding command
=================
*/
void SCR_SizeDown_f (void)
{
	Cvar_SetValue ("viewsize",scr_viewsize.value-10);
	vid.recalc_refdef = 1;
}

//============================================================================

#ifdef PS2_SCENE_BENCH
#define SCENE_WARMUP 12
#define SCENE_FRAMES 60
#define SCENE_RUNS 3
static int scene_active, scene_run, scene_frame, scene_presented, scene_native;
static int scene_world_only, scene_compare_lightmaps, scene_compare_cache, scene_run_count;
static int scene_profile_submit, scene_compare_npot;
static int scene_npot_detail, scene_npot_full;
static struct scene_npot_detail_row {
    const void *key;
    unsigned bytes, hits, rejects;
    unsigned frame_ticks;
    float off_ms;
    unsigned short width, height;
    unsigned char brush;
} scene_npot_rows[6];
static unsigned scene_npot_row_count, scene_npot_unlisted;
static struct {
    unsigned short frame, gate, reason, first, resource, reject;
    unsigned short entity_failure, entity_used, entity_limit;
    char model[16];
} scene_first_software[2];
static double scene_npot_tex_ms[2];
static unsigned scene_npot_events[2][SCENE_TEX_EVENTS];
int ps2_scene_submit_active;
unsigned ps2_scene_submit_ticks[SCENE_SUBMIT_COUNT];
unsigned ps2_scene_submit_packets[2];
static double scene_submit_ms[SCENE_SUBMIT_COUNT];
static unsigned scene_submit_packets[2];
unsigned ps2_scene_tex_ticks[SCENE_TEX_TIMINGS];
unsigned ps2_scene_tex_events[SCENE_TEX_EVENTS];
static double scene_tex_ms[SCENE_TEX_TIMINGS];
static unsigned scene_tex_events[SCENE_TEX_EVENTS];
static unsigned scene_cache_requests[2], scene_cache_hits[2];
static cvar_t scene_lm_cache = {"scene_lm_cache", "0"};
static int scene_native_samples[2 * SCENE_RUNS];
static double scene_seconds[2 * SCENE_RUNS];
static unsigned scene_lightmap_draws[2];
static double scene_phase_seconds[SCENE_PHASE_COUNT];
static double scene_frame_phases[SCENE_PHASE_COUNT];
static unsigned scene_phase_mask;
int ps2_scene_prep_active;
unsigned ps2_scene_prep_ticks[SCENE_PREP_COUNT];
static double scene_prep_ms[SCENE_PREP_COUNT];
static struct scene_lm_input {
    const void *surface, *samples;
    int scales[4];
    int ambient;
    unsigned char width, height, fullbright, reusable, styles[4];
} scene_lm_previous[PS2_GS_WORLD_BATCH_MAX_SURFACES];
static unsigned scene_lm_count, scene_lm_prev_count, scene_lm_hits, scene_lm_dynamic;
static unsigned scene_lm_total, scene_lm_total_hits, scene_lm_total_dynamic;

void PS2_SceneBenchLightmap(const void *surface, const void *samples,
    unsigned width, unsigned height, int ambient, int dynamic, int fullbright,
    const unsigned char styles[4], const int scales[4])
{
    unsigned index = scene_lm_count++;
    if (dynamic) ++scene_lm_dynamic;
    if (index >= PS2_GS_WORLD_BATCH_MAX_SURFACES) return;
    struct scene_lm_input *previous = &scene_lm_previous[index];
    int reusable = surface != NULL && !dynamic && width <= 255 && height <= 255;
    if (reusable && index < scene_lm_prev_count && previous->reusable &&
        previous->surface == surface && previous->samples == samples &&
        previous->width == width && previous->height == height &&
        previous->ambient == ambient && previous->fullbright == (fullbright != 0) &&
        !memcmp(previous->styles, styles, sizeof(previous->styles)) &&
        !memcmp(previous->scales, scales, sizeof(previous->scales)))
        ++scene_lm_hits;
    previous->surface = surface;
    previous->samples = samples;
    previous->width = width;
    previous->height = height;
    previous->ambient = ambient;
    previous->fullbright = fullbright != 0;
    previous->reusable = reusable;
    memcpy(previous->styles, styles, sizeof(previous->styles));
    memcpy(previous->scales, scales, sizeof(previous->scales));
}
static vec3_t scene_origin, scene_angles;
static char scene_map[MAX_QPATH];
static const char *scene_error;
static int scene_gate, scene_reason, scene_first, scene_resource, scene_reject;
static float scene_saved_viewsize, scene_saved_fov, scene_saved_lcd;

static void SCR_SceneBenchStop(void)
{
    scene_active = 0;
    Cvar_SetValue("viewsize", scene_saved_viewsize);
    Cvar_SetValue("fov", scene_saved_fov);
    Cvar_SetValue("lcd_x", scene_saved_lcd);
    vid.recalc_refdef = 1;
}

int PS2_SceneBenchActive(void) { return scene_active; }

int PS2_SceneBenchWorldOnly(void) { return scene_active && scene_world_only; }

int PS2_SceneBenchProfileSubmit(void)
{
    return scene_active && scene_profile_submit && scene_frame >= SCENE_WARMUP;
}

int PS2_SceneBenchUseTextureCache(void)
{
#ifdef PS2_DEMO1_BENCHMARK
    if (cls.timedemo) return CL_PS2_DemoNpotEnabled();
#endif
    return scene_active && scene_compare_npot && !(scene_run & 1);
}

int PS2_SceneBenchAuditNpot(void)
{
    return scene_npot_detail && PS2_SceneBenchProfileSubmit();
}

void PS2_SceneBenchNpotSample(const void *key, int brush, int width, int height,
    unsigned bytes, unsigned ticks, int outcome)
{
    unsigned i;
    for (i = 0; i < scene_npot_row_count; ++i) {
        const struct scene_npot_detail_row *row = &scene_npot_rows[i];
        if (row->key == key && row->width == width && row->height == height && row->brush == brush)
            break;
    }
    if (i == scene_npot_row_count) {
        if (i == sizeof(scene_npot_rows) / sizeof(scene_npot_rows[0])) {
            ++scene_npot_unlisted;
            return;
        }
        ++scene_npot_row_count;
        scene_npot_rows[i] = (struct scene_npot_detail_row){
            .key = key, .width = width, .height = height, .brush = brush, .bytes = bytes
        };
    }
    struct scene_npot_detail_row *row = &scene_npot_rows[i];
    if (scene_run & 1) {
        row->frame_ticks += ticks;
    } else {
        row->hits += outcome == SCENE_NPOT_HIT;
        row->rejects += outcome == SCENE_NPOT_REJECT;
    }
}

int PS2_SceneBenchSkipLightmaps(void)
{
    return scene_active && scene_compare_lightmaps && (scene_run & 1);
}

int PS2_SceneBenchUseLightmapCache(void)
{
    return scene_active ? scene_compare_cache && !(scene_run & 1) : scene_lm_cache.value != 0;
}

void PS2_SceneBenchCacheSample(int hit)
{
    if (scene_active && scene_compare_cache && scene_frame >= SCENE_WARMUP) {
        ++scene_cache_requests[scene_run & 1];
        scene_cache_hits[scene_run & 1] += hit != 0;
    }
}

float PS2_SceneBenchPhaseStart(void)
{
    return scene_active && (scene_world_only || scene_npot_full) && !scene_compare_lightmaps && !scene_compare_cache ? Sys_FloatTime() : -1;
}

void PS2_SceneBenchPhaseEnd(int phase, float start)
{
    if (start < 0) return;
    float elapsed = Sys_FloatTime() - start;
    if (elapsed < 0 || (scene_phase_mask & (1u << phase))) return;
    scene_frame_phases[phase] = elapsed;
    scene_phase_mask |= 1u << phase;
}

void PS2_SceneBenchPresent(int native)
{
#ifdef PS2_DEMO1_BENCHMARK
    CL_PS2_DemoNpotCount(native ? DEMO_NPOT_NATIVE : DEMO_NPOT_SOFTWARE);
#endif
    if (scene_active) {
        ++scene_presented;
        scene_native += native != 0;
    }
}

static void SCR_SceneBench_f(void)
{
    if (scene_active) return;
    if (!sv.active || cls.signon != SIGNONS || !cl.worldmodel ||
        cls.demoplayback || cl.maxclients != 1 || cl.intermission || con_forcedup)
        scene_error = "ENTER A LOCAL SINGLE PLAYER GAME";
    else if (PS2_GS_WorldDebugMode() != 0)
        scene_error = "SET RENDER MODE TO NORMAL";
    else
        scene_error = NULL;
    if (scene_error) {
        Con_Printf("scene_bench: %s\n", scene_error);
        return;
    }
    scene_saved_viewsize = scr_viewsize.value;
    scene_saved_fov = scr_fov.value;
    scene_saved_lcd = lcd_x.value;
    Cvar_SetValue("viewsize", 100);
    Cvar_SetValue("fov", 90);
    Cvar_SetValue("lcd_x", 0);
    vid.recalc_refdef = 1;
    const char *mode = Cmd_Argc() == 2 ? Cmd_Argv(1) : "";
    scene_compare_lightmaps = !strcmp(mode, "lightmaps");
    scene_compare_cache = !strcmp(mode, "cache");
    scene_npot_detail = !strcmp(mode, "npotdetail");
    scene_npot_full = !strcmp(mode, "npotfull");
    scene_compare_npot = scene_npot_full || scene_npot_detail || !strcmp(mode, "npot");
    scene_npot_row_count = scene_npot_unlisted = 0;
    memset(scene_first_software, 0, sizeof(scene_first_software));
    scene_profile_submit = scene_compare_npot || !strcmp(mode, "submit");
    if (scene_compare_npot) PS2_SceneTextureCacheReset();
    memset(scene_npot_tex_ms, 0, sizeof(scene_npot_tex_ms));
    memset(scene_npot_events, 0, sizeof(scene_npot_events));
    if (scene_compare_cache) PS2_SceneLightmapCacheReset();
    memset(scene_cache_requests, 0, sizeof(scene_cache_requests));
    memset(scene_cache_hits, 0, sizeof(scene_cache_hits));
    scene_world_only = !scene_npot_full &&
        (scene_profile_submit || scene_compare_lightmaps || scene_compare_cache || !strcmp(mode, "world"));
    scene_run_count = (scene_compare_lightmaps || scene_compare_cache || scene_compare_npot) ? 2 * SCENE_RUNS : SCENE_RUNS;
    memset(scene_lightmap_draws, 0, sizeof(scene_lightmap_draws));
    scene_run = scene_frame = 0;
    scene_gate = scene_reason = scene_first = scene_resource = scene_reject = 0;
    memset(scene_seconds, 0, sizeof(scene_seconds));
    memset(scene_phase_seconds, 0, sizeof(scene_phase_seconds));
    memset(scene_prep_ms, 0, sizeof(scene_prep_ms));
    memset(scene_submit_ms, 0, sizeof(scene_submit_ms));
    memset(scene_submit_packets, 0, sizeof(scene_submit_packets));
    memset(scene_tex_ms, 0, sizeof(scene_tex_ms));
    memset(scene_tex_events, 0, sizeof(scene_tex_events));
    scene_lm_prev_count = scene_lm_total = scene_lm_total_hits = scene_lm_total_dynamic = 0;
    memset(scene_native_samples, 0, sizeof(scene_native_samples));
    snprintf(scene_map, sizeof(scene_map), "%s", cl.worldmodel->name);
    VectorCopy(r_refdef.vieworg, scene_origin);
    VectorCopy(r_refdef.viewangles, scene_angles);
    key_dest = key_game;
    scr_con_current = 0;
    Con_ClearNotify();
    scene_active = 1;
}

int PS2_SceneBenchFrame(void)
{
    double started, elapsed;
    double previous_step, previous_oldtime;
    qboolean previous_pause;
    if (!scene_active) return 0;
    if (key_dest != key_game || !sv.active || cls.signon != SIGNONS ||
        !cl.worldmodel || strcmp(scene_map, cl.worldmodel->name) ||
        scr_viewsize.value != 100 || scr_fov.value != 90 || lcd_x.value ||
        PS2_GS_WorldDebugMode() != 0) {
        SCR_SceneBenchStop();
        scene_error = "BENCHMARK CANCELLED";
        Sys_Printf("scene_bench cancelled\n");
        return 0;
    }
    previous_pause = cl.paused;
    previous_step = host_frametime;
    previous_oldtime = cl.oldtime;
    cl.oldtime = cl.time; /* Particle drawing uses this delta, not host_frametime. */
    cl.paused = true; /* Preserve the refdef and viewmodel from the last game frame. */
    host_frametime = 0;
    VectorCopy(scene_origin, r_refdef.vieworg);
    VectorCopy(scene_angles, r_refdef.viewangles);
    scene_presented = scene_native = 0;
    scene_phase_mask = 0;
    scene_lm_count = scene_lm_hits = scene_lm_dynamic = 0;
    memset(ps2_scene_prep_ticks, 0, sizeof(ps2_scene_prep_ticks));
    if (PS2_SceneBenchProfileSubmit()) {
        memset(ps2_scene_submit_ticks, 0, sizeof(ps2_scene_submit_ticks));
        memset(ps2_scene_submit_packets, 0, sizeof(ps2_scene_submit_packets));
        memset(ps2_scene_tex_ticks, 0, sizeof(ps2_scene_tex_ticks));
        memset(ps2_scene_tex_events, 0, sizeof(ps2_scene_tex_events));
    }
    ps2_scene_prep_active = scene_world_only && !scene_compare_lightmaps && !scene_compare_cache && !scene_profile_submit;
    /* A frozen frame skips CL_ReadFromServer. Start with the same dynamic
     * and temporary entities each time, then let BSP append statics once. */
    cl_numvisedicts = cl_scene_base_visedicts;
    started = Sys_FloatTime();
    SCR_UpdateScreen();
    elapsed = Sys_FloatTime() - started;
    ps2_scene_prep_active = 0;
    scene_lm_prev_count = scene_native ? scene_lm_count : 0;
    host_frametime = previous_step;
    cl.paused = previous_pause;
    cl.oldtime = previous_oldtime;
    if (scene_presented != 1 || elapsed <= 0) {
        SCR_SceneBenchStop();
        scene_error = "INVALID SAMPLE - RUN AGAIN";
        Sys_Printf("scene_bench aborted: invalid render sample\n");
        return 1;
    }
    if (scene_frame >= SCENE_WARMUP) {
        if (!scene_native && scene_npot_full) {
            int mode = scene_run & 1;
            if (!scene_first_software[mode].frame) {
                scene_first_software[mode].frame = (scene_run / 2) * SCENE_FRAMES + scene_frame - SCENE_WARMUP + 1;
                scene_first_software[mode].gate = ps2_hall_audit.gate;
                scene_first_software[mode].reason = ps2_hall_audit.reason;
                scene_first_software[mode].first = ps2_hall_audit.first;
                scene_first_software[mode].resource = ps2_hall_audit.resource;
                scene_first_software[mode].reject = ps2_hall_audit.scene_reject;
                scene_first_software[mode].entity_failure = ps2_hall_audit.entity_failure;
                scene_first_software[mode].entity_used = ps2_hall_audit.entity_used;
                scene_first_software[mode].entity_limit = ps2_hall_audit.entity_limit;
                if (ps2_hall_audit.entity_model) {
                    const char *name = strrchr(ps2_hall_audit.entity_model, '/');
                    snprintf(scene_first_software[mode].model, sizeof(scene_first_software[mode].model),
                        "%.15s", name ? name + 1 : ps2_hall_audit.entity_model);
                }
            }
        }
        if (!scene_native && !scene_npot_full) {
            scene_gate = ps2_hall_audit.gate;
            scene_reason = ps2_hall_audit.reason;
            scene_first = ps2_hall_audit.first;
            scene_resource = ps2_hall_audit.resource;
            scene_reject = ps2_hall_audit.scene_reject;
            SCR_SceneBenchStop();
            scene_error = "SOFTWARE FRAME - TIMING STOPPED";
            return 1;
        }
        if (scene_native && (scene_compare_lightmaps || scene_compare_cache || scene_compare_npot)) {
            unsigned pages, draws, fallbacks;
            PS2_GS_LightmapPageStats(&pages, &draws, &fallbacks);
            if (scene_compare_lightmaps && (scene_run & 1) && (pages || draws || fallbacks)) {
                SCR_SceneBenchStop();
                scene_error = "UNEXPECTED LIGHTMAP DRAW";
                return 1;
            }
            scene_lightmap_draws[scene_run & 1] += draws + fallbacks;
        }
        if (scene_native && (scene_world_only || scene_npot_full) && !scene_compare_lightmaps && !scene_compare_cache) {
            if (scene_phase_mask != (1u << SCENE_PHASE_COUNT) - 1) {
                SCR_SceneBenchStop();
                scene_error = "INCOMPLETE PHASE TIMING";
                return 1;
            }
            for (int phase = 0; phase < SCENE_PHASE_COUNT; ++phase)
                scene_phase_seconds[phase] += scene_frame_phases[phase];
        }
        if (scene_profile_submit && scene_native) {
            unsigned *ticks = ps2_scene_submit_ticks;
            double classified = 0;
            for (int bucket = 1; bucket < SCENE_SUBMIT_COUNT; ++bucket)
                classified += ticks[bucket];
            if (!ticks[SCENE_SUBMIT_TOTAL] || !ticks[SCENE_SUBMIT_GEOM] ||
                !ps2_scene_submit_packets[0] || classified > ticks[SCENE_SUBMIT_TOTAL]) {
                SCR_SceneBenchStop();
                scene_error = "INVALID SUBMIT COUNTERS";
                return 1;
            }
            double ms_per_tick = scene_frame_phases[SCENE_SUBMIT] * 1000 / ticks[SCENE_SUBMIT_TOTAL];
            if (scene_npot_detail && (scene_run & 1)) {
                for (unsigned i = 0; i < scene_npot_row_count; ++i) {
                    scene_npot_rows[i].off_ms += scene_npot_rows[i].frame_ticks * ms_per_tick;
                    scene_npot_rows[i].frame_ticks = 0;
                }
            }
            for (int bucket = 1; bucket < SCENE_SUBMIT_COUNT; ++bucket)
                scene_submit_ms[bucket] += ticks[bucket] * ms_per_tick;
            scene_submit_packets[0] += ps2_scene_submit_packets[0];
            scene_submit_packets[1] += ps2_scene_submit_packets[1];
            unsigned tex_ticks = 0;
            for (int bucket = 0; bucket < SCENE_TEX_TIMINGS; ++bucket)
                tex_ticks += ps2_scene_tex_ticks[bucket];
            unsigned builds = ps2_scene_tex_events[SCENE_TEX_NPOT_MISS] +
                ps2_scene_tex_events[SCENE_TEX_NPOT_REFRESH];
            unsigned rejected_builds = ps2_scene_tex_events[SCENE_TEX_POOL_BYTES_REJECT] +
                ps2_scene_tex_events[SCENE_TEX_POOL_SLOTS_REJECT];
            if (tex_ticks > ticks[SCENE_SUBMIT_TEXTURE] ||
                rejected_builds > ps2_scene_tex_events[SCENE_TEX_NPOT_MISS] ||
                ps2_scene_tex_events[SCENE_TEX_BRUSH_BUILD] > builds ||
                ps2_scene_tex_events[SCENE_TEX_BRUSH_REUSED] > ps2_scene_tex_events[SCENE_TEX_REUSED] ||
                ps2_scene_tex_events[SCENE_TEX_BRUSH_CHANGED] > ps2_scene_tex_events[SCENE_TEX_BRUSH_BUILD] ||
                ps2_scene_tex_events[SCENE_TEX_REFRESH] > ps2_scene_tex_events[SCENE_TEX_HIT] ||
                ps2_scene_tex_events[SCENE_TEX_NPOT_MISS] + ps2_scene_tex_events[SCENE_TEX_REUSED] >
                    ps2_scene_tex_events[SCENE_TEX_MISS] ||
                ps2_scene_tex_events[SCENE_TEX_NPOT_REFRESH] > ps2_scene_tex_events[SCENE_TEX_REFRESH]) {
                SCR_SceneBenchStop();
                scene_error = "INVALID TEX COUNTERS";
                return 1;
            }
            for (int bucket = 0; bucket < SCENE_TEX_TIMINGS; ++bucket)
                scene_tex_ms[bucket] += ps2_scene_tex_ticks[bucket] * ms_per_tick;
            for (int event = 0; event < SCENE_TEX_EVENTS; ++event)
                scene_tex_events[event] += ps2_scene_tex_events[event];
            if (scene_compare_npot) {
                int mode = scene_run & 1;
                scene_npot_tex_ms[mode] += ticks[SCENE_SUBMIT_TEXTURE] * ms_per_tick;
                for (int event = 0; event < SCENE_TEX_EVENTS; ++event)
                    scene_npot_events[mode][event] += ps2_scene_tex_events[event];
            }
        } else if (scene_world_only && !scene_compare_lightmaps && !scene_compare_cache) {
            unsigned *ticks = ps2_scene_prep_ticks;
            if (!ticks[SCENE_PREP_TOTAL] || ticks[SCENE_CAPTURE] > ticks[SCENE_BSP] ||
                (double)ticks[SCENE_CLIP] + ticks[SCENE_PROJECT] > ticks[SCENE_CAPTURE] ||
                (double)ticks[SCENE_BSP] + ticks[SCENE_BRUSH] + ticks[SCENE_ADMIT] > ticks[SCENE_PREP_TOTAL]) {
                SCR_SceneBenchStop();
                scene_error = "INVALID PREP COUNTERS";
                return 1;
            }
            if ((double)ticks[SCENE_LM_BUILD] + ticks[SCENE_LM_COPY] > ticks[SCENE_ADMIT]) {
                SCR_SceneBenchStop();
                scene_error = "INVALID LIGHTMAP TIMING";
                return 1;
            }
            scene_lm_total += scene_lm_count;
            scene_lm_total_hits += scene_lm_hits;
            scene_lm_total_dynamic += scene_lm_dynamic;
            double ms_per_tick = scene_frame_phases[SCENE_PREP] * 1000 / ticks[SCENE_PREP_TOTAL];
            for (int phase = SCENE_BSP; phase < SCENE_PREP_COUNT; ++phase)
                scene_prep_ms[phase] += ticks[phase] * ms_per_tick;
        }
        scene_seconds[scene_run] += elapsed;
        scene_native_samples[scene_run] += scene_native;
    }
    if (++scene_frame == SCENE_WARMUP + SCENE_FRAMES) {
        scene_frame = 0;
        if (++scene_run == scene_run_count) {
            SCR_SceneBenchStop();
            if (scene_compare_cache &&
                (!scene_cache_requests[0] || scene_cache_requests[0] != scene_cache_requests[1] ||
                 !scene_lightmap_draws[0] || scene_lightmap_draws[0] != scene_lightmap_draws[1] ||
                 scene_cache_hits[1])) {
                scene_error = "CACHE A/B WORKLOAD MISMATCH";
                return 1;
            }
            if (scene_compare_npot &&
                (scene_lightmap_draws[0] != scene_lightmap_draws[1] ||
                 scene_npot_events[0][SCENE_TEX_HIT] != scene_npot_events[1][SCENE_TEX_HIT] ||
                 scene_npot_events[0][SCENE_TEX_MISS] != scene_npot_events[1][SCENE_TEX_MISS] ||
                 scene_npot_events[0][SCENE_TEX_REFRESH] != scene_npot_events[1][SCENE_TEX_REFRESH] ||
                 scene_npot_events[0][SCENE_TEX_NPOT_REFRESH] != scene_npot_events[1][SCENE_TEX_NPOT_REFRESH] ||
                 scene_npot_events[0][SCENE_TEX_BRUSH_BUILD] + scene_npot_events[0][SCENE_TEX_BRUSH_REUSED] !=
                    scene_npot_events[1][SCENE_TEX_BRUSH_BUILD] ||
                 scene_npot_events[1][SCENE_TEX_REUSED] ||
                 scene_npot_events[1][SCENE_TEX_POOL_BYTES_REJECT] ||
                 scene_npot_events[1][SCENE_TEX_POOL_SLOTS_REJECT] ||
                 scene_npot_events[0][SCENE_TEX_NPOT_MISS] + scene_npot_events[0][SCENE_TEX_REUSED] !=
                    scene_npot_events[1][SCENE_TEX_NPOT_MISS])) {
                scene_error = "NPOT A/B WORKLOAD MISMATCH";
                return 1;
            }
            if (scene_npot_full) {
                for (int i = 0; i < scene_run_count; i += 2) {
                    if (scene_native_samples[i] != scene_native_samples[i + 1]) {
                        scene_error = "NPOT A/B NATIVE COUNT MISMATCH";
                        return 1;
                    }
                }
            }
            for (int i = 0; i < scene_run_count; ++i)
                Sys_Printf("run %d: %.3f ms native %d/%d\n", i + 1,
                    scene_seconds[i] * 1000 / SCENE_FRAMES, scene_native_samples[i], SCENE_FRAMES);
        }
    }
    return 1;
}

int PS2_SceneBenchDraw(void)
{
    static const char *reasons[] = {"SEE GATE AND REASON", "SURFACE REJECTED", "ENTITY REJECTED", "UNSAFE DEPTH COVERAGE"};
    char line[48];
    if (!scene_active && (scene_run_count == 0 || scene_run != scene_run_count) && !scene_error) return 0;
    Draw_Fill(0, 0, vid.width, 106, 0);
    if (scene_error) {
        Draw_String(4, 1, "A291V SCENE BENCHMARK");
        Draw_String(4, 9, (char *)scene_error);
    } else if (scene_active) {
        snprintf(line, sizeof(line), "A291V %dX%d RUN %d/%d%s", vid.width, vid.height, scene_run + 1, scene_run_count, (scene_compare_cache || scene_compare_npot) ? ((scene_run & 1) ? " CACHE OFF" : " CACHE ON") :
                scene_compare_lightmaps ? ((scene_run & 1) ? " LM OFF" : " LM ON") : "");
        Draw_String(4, 1, line);
    } else if (scene_run == scene_run_count) {
        if (scene_npot_detail) {
            Draw_String(4, 1, "A291V NPOT DETAIL 360/360");
            snprintf(line, sizeof(line), "TEX ON/OFF %.2f / %.2f MS",
                scene_npot_tex_ms[0] / (SCENE_RUNS * SCENE_FRAMES),
                scene_npot_tex_ms[1] / (SCENE_RUNS * SCENE_FRAMES));
            Draw_String(4, 9, line);
            unsigned used, capacity, entries, entry_limit;
            PS2_SceneTextureCacheStats(&used, &capacity, &entries, &entry_limit);
            snprintf(line, sizeof(line), "POOL %.1f/%uK ITEMS %u LOST %u", used / 1024.0,
                capacity / 1024, scene_npot_row_count, scene_npot_unlisted);
            Draw_String(4, 17, line);
            Draw_String(4, 25, "ID* SIZE      KIB   MS/F  HIT REJ");
            unsigned shown = 0;
            for (unsigned rank = 0; rank < scene_npot_row_count; ++rank) {
                unsigned best = scene_npot_row_count;
                for (unsigned i = 0; i < scene_npot_row_count; ++i) {
                    if (!(shown & (1u << i)) &&
                        (best == scene_npot_row_count || scene_npot_rows[i].off_ms > scene_npot_rows[best].off_ms))
                        best = i;
                }
                shown |= 1u << best;
                const struct scene_npot_detail_row *row = &scene_npot_rows[best];
                int cached = PS2_SceneTextureCached(row->key, row->brush, row->width, row->height);
                snprintf(line, sizeof(line), "%c%02u%c %3ux%-3u %5.1f %5.2f %4u %3u",
                    row->brush ? 'B' : 'M', best + 1, cached ? '*' : ' ', row->width, row->height, row->bytes / 1024.0,
                    row->off_ms / (SCENE_RUNS * SCENE_FRAMES), row->hits, row->rejects);
                Draw_String(4, 33 + 8 * rank, line);
            }
            return 1;
        }
        if (scene_compare_lightmaps || scene_compare_cache || scene_compare_npot) {
            double on = 0, off = 0;
            snprintf(line, sizeof(line), "A291V %dX%d %s ON / OFF MS", vid.width, vid.height,
                scene_npot_full ? "FULL" : scene_compare_npot ? "NPOT" : scene_compare_cache ? "CACHE" : "LM");
            Draw_String(4, 1, line);
            for (int i = 0; i < SCENE_RUNS; ++i) {
                double on_ms = scene_seconds[2 * i] * 1000 / SCENE_FRAMES;
                double off_ms = scene_seconds[2 * i + 1] * 1000 / SCENE_FRAMES;
                on += on_ms;
                off += off_ms;
                snprintf(line, sizeof(line), "PAIR %d  %.2f / %.2f", i + 1, on_ms, off_ms);
                Draw_String(4, 9 + i * 8, line);
            }
            int native = 0;
            for (int i = 0; i < scene_run_count; ++i)
                native += scene_native_samples[i];
            snprintf(line, sizeof(line), "DELTA %.2f MS  NATIVE %d/%d",
                (on - off) / SCENE_RUNS, native, scene_run_count * SCENE_FRAMES);
            Draw_String(4, 49, line);
            if (scene_compare_npot) {
                double n = SCENE_RUNS * SCENE_FRAMES;
                unsigned map_builds[2];
                for (int mode = 0; mode < 2; ++mode)
                    map_builds[mode] = scene_npot_events[mode][SCENE_TEX_NPOT_MISS] +
                        scene_npot_events[mode][SCENE_TEX_NPOT_REFRESH] -
                        scene_npot_events[mode][SCENE_TEX_BRUSH_BUILD];
                unsigned used, capacity, entries, entry_limit;
                PS2_SceneTextureCacheStats(&used, &capacity, &entries, &entry_limit);
                snprintf(line, sizeof(line), "TEX MS %.2f / %.2f", scene_npot_tex_ms[0] / n, scene_npot_tex_ms[1] / n);
                Draw_String(4, 57, line);
                if (scene_npot_full)
                    snprintf(line, sizeof(line), "RENDER FPS %.1f / %.1f", 1000 * SCENE_RUNS / on, 1000 * SCENE_RUNS / off);
                else
                    snprintf(line, sizeof(line), "NPOT MAP BUILDS %u / %u", map_builds[0], map_builds[1]);
                Draw_String(4, 65, line);
                if (!scene_first_software[0].frame && !scene_first_software[1].frame) {
                    snprintf(line, sizeof(line), "NPOT BRUSH BUILDS %u / %u",
                        scene_npot_events[0][SCENE_TEX_BRUSH_BUILD], scene_npot_events[1][SCENE_TEX_BRUSH_BUILD]);
                    Draw_String(4, 73, line);
                    snprintf(line, sizeof(line), "POOL %.1f/%uK  SLOTS %u/%u", used / 1024.0, capacity / 1024, entries, entry_limit);
                    Draw_String(4, 81, line);
                    snprintf(line, sizeof(line), "REJECT BYTES %u SLOTS %u",
                        scene_npot_events[0][SCENE_TEX_POOL_BYTES_REJECT], scene_npot_events[0][SCENE_TEX_POOL_SLOTS_REJECT]);
                    Draw_String(4, 89, line);
                    snprintf(line, sizeof(line), "HITS %u BRUSH %u CHANGED %u",
                        scene_npot_events[0][SCENE_TEX_REUSED], scene_npot_events[0][SCENE_TEX_BRUSH_REUSED],
                        scene_npot_events[0][SCENE_TEX_BRUSH_CHANGED]);
                    Draw_String(4, 97, line);
                }
            } else {
                if (scene_compare_cache)
                    snprintf(line, sizeof(line), "CACHE HITS %u/%u", scene_cache_hits[0], scene_cache_requests[0]);
                else
                    snprintf(line, sizeof(line), "LM DRAWS ON/OFF %u/%u", scene_lightmap_draws[0], scene_lightmap_draws[1]);
                Draw_String(4, 57, line);
            }
        } else {
            snprintf(line, sizeof(line), "A291V %dX%d %s MS NATIVE", vid.width, vid.height,
                scene_profile_submit ? "SUBMIT" : scene_world_only ? "WORLD" : "FULL");
            Draw_String(4, 1, line);
            for (int i = 0; i < SCENE_RUNS; ++i) {
                snprintf(line, sizeof(line), "RUN %d %.2f        %d/%d", i + 1,
                    scene_seconds[i] * 1000 / SCENE_FRAMES, scene_native_samples[i], SCENE_FRAMES);
                Draw_String(4, 9 + i * 8, line);
            }
        }
        snprintf(line, sizeof(line), "XYZ %.2f %.2f %.2f", scene_origin[0], scene_origin[1], scene_origin[2]);
        Draw_String(4, 33, line);
        snprintf(line, sizeof(line), "ANG %.2f %.2f %.2f", scene_angles[0], scene_angles[1], scene_angles[2]);
        Draw_String(4, 41, line);
        if (scene_world_only && !scene_compare_lightmaps && !scene_compare_cache && !scene_compare_npot) {
            double scale = 1000.0 / (SCENE_RUNS * SCENE_FRAMES);
            double total = scene_seconds[0] + scene_seconds[1] + scene_seconds[2];
            double prep = scene_phase_seconds[SCENE_PREP];
            double submit = scene_phase_seconds[SCENE_SUBMIT];
            double finish = scene_phase_seconds[SCENE_FINISH];
            snprintf(line, sizeof(line), "PREP %.2f SUBMIT %.2f MS", prep * scale, submit * scale);
            Draw_String(4, 49, line);
            snprintf(line, sizeof(line), "GS WAIT %.2f OTHER %.2f MS", finish * scale, (total - prep - submit - finish) * scale);
            Draw_String(4, 57, line);
            double n = SCENE_RUNS * SCENE_FRAMES;
            if (scene_profile_submit) {
                const double *b = scene_submit_ms;
                double tex_rest = b[SCENE_SUBMIT_TEXTURE];
                for (int bucket = 0; bucket < SCENE_TEX_TIMINGS; ++bucket)
                    tex_rest -= scene_tex_ms[bucket];
                snprintf(line, sizeof(line), "GEOM %.2f TEX %.2f", b[SCENE_SUBMIT_GEOM] / n, b[SCENE_SUBMIT_TEXTURE] / n);
                Draw_String(4, 65, line);
                snprintf(line, sizeof(line), "LOOKUP %.2f CHAIN %.2f REST %.2f",
                    scene_tex_ms[SCENE_TEX_LOOKUP] / n, scene_tex_ms[SCENE_TEX_CHAIN] / n, tex_rest / n);
                Draw_String(4, 73, line);
                snprintf(line, sizeof(line), "NPOT MS MISS %.2f REF %.2f",
                    scene_tex_ms[SCENE_TEX_RESAMPLE_MISS] / n, scene_tex_ms[SCENE_TEX_RESAMPLE_REFRESH] / n);
                Draw_String(4, 81, line);
                snprintf(line, sizeof(line), "PER FRAME H %.1f M %.1f REF %.1f",
                    scene_tex_events[SCENE_TEX_HIT] / n, scene_tex_events[SCENE_TEX_MISS] / n,
                    scene_tex_events[SCENE_TEX_REFRESH] / n);
                Draw_String(4, 89, line);
                snprintf(line, sizeof(line), "NPOT COUNT MISS %.1f REF %.1f",
                    scene_tex_events[SCENE_TEX_NPOT_MISS] / n, scene_tex_events[SCENE_TEX_NPOT_REFRESH] / n);
                Draw_String(4, 97, line);
                return 1;
            }
            double bsp = scene_prep_ms[SCENE_BSP] / n;
            double capture = scene_prep_ms[SCENE_CAPTURE] / n;
            double clip = scene_prep_ms[SCENE_CLIP] / n;
            double project = scene_prep_ms[SCENE_PROJECT] / n;
            double brush = scene_prep_ms[SCENE_BRUSH] / n;
            double admit = scene_prep_ms[SCENE_ADMIT] / n;
            snprintf(line, sizeof(line), "BSP WALK %.2f   BRUSH %.2f", bsp - capture, brush);
            Draw_String(4, 65, line);
            snprintf(line, sizeof(line), "CLIP %.2f PROJECT %.2f CAP REST %.2f", clip, project, capture - clip - project);
            Draw_String(4, 73, line);
            snprintf(line, sizeof(line), "ADMIT %.2f PREP REST %.2f", admit, prep * scale - bsp - brush - admit);
            Draw_String(4, 81, line);
            snprintf(line, sizeof(line), "LM BUILD %.2f COPY %.2f MS",
                scene_prep_ms[SCENE_LM_BUILD] / n, scene_prep_ms[SCENE_LM_COPY] / n);
            Draw_String(4, 89, line);
            snprintf(line, sizeof(line), "LM REPEAT %u/%u DYN %u", scene_lm_total_hits, scene_lm_total, scene_lm_total_dynamic);
            Draw_String(4, 97, line);
        }
    }
    if (!scene_active && scene_npot_full &&
        (scene_first_software[0].frame || scene_first_software[1].frame)) {
        for (int mode = 0; mode < 2; ++mode) {
            int y = 73 + mode * 16;
            const char *label = mode ? "OFF" : "ON";
            if (!scene_first_software[mode].frame) {
                snprintf(line, sizeof(line), "%s NO SOFTWARE FRAMES", label);
                Draw_String(4, y, line);
                continue;
            }
            int reject = scene_first_software[mode].reject;
            snprintf(line, sizeof(line), "%s SW #%d %s", label, scene_first_software[mode].frame,
                reasons[reject >= 0 && reject < 4 ? reject : 0]);
            Draw_String(4, y, line);
            if (reject == 2 && scene_first_software[mode].entity_failure)
                snprintf(line, sizeof(line), "ENTITY E%d Q%d/%d%s%s", scene_first_software[mode].entity_failure,
                    scene_first_software[mode].entity_used, scene_first_software[mode].entity_limit,
                    scene_first_software[mode].model[0] ? " " : "",
                    scene_first_software[mode].model);
            else
                snprintf(line, sizeof(line), "GATE %d R%d F%d RES%d", scene_first_software[mode].gate,
                    scene_first_software[mode].reason, scene_first_software[mode].first, scene_first_software[mode].resource);
            Draw_String(4, y + 8, line);
        }
    } else if (scene_reject || scene_gate || scene_reason || scene_first || scene_resource) {
        snprintf(line, sizeof(line), "SW GATE %d R%d F%d RES%d", scene_gate, scene_reason, scene_first, scene_resource);
        Draw_String(4, 17, line);
        Draw_String(4, 25, (char *)reasons[scene_reject]);
    }
    return 1;
}
#endif

/*
==================
SCR_Init
==================
*/
void SCR_Init (void)
{
	Cvar_RegisterVariable (&scr_fov);
	Cvar_RegisterVariable (&scr_viewsize);
	Cvar_RegisterVariable (&scr_conspeed);
	Cvar_RegisterVariable (&scr_showram);
	Cvar_RegisterVariable (&scr_showturtle);
	Cvar_RegisterVariable (&scr_showpause);
	Cvar_RegisterVariable (&scr_centertime);
	Cvar_RegisterVariable (&scr_printspeed);

//
// register our commands
//
	Cmd_AddCommand ("screenshot",SCR_ScreenShot_f);
#ifdef PS2_SCENE_BENCH
    Cmd_AddCommand ("scene_bench", SCR_SceneBench_f);
    Cvar_RegisterVariable(&scene_lm_cache);
#endif
	Cmd_AddCommand ("sizeup",SCR_SizeUp_f);
	Cmd_AddCommand ("sizedown",SCR_SizeDown_f);

	scr_ram = Draw_PicFromWad ("ram");
	scr_net = Draw_PicFromWad ("net");
	scr_turtle = Draw_PicFromWad ("turtle");

	scr_initialized = true;
}



/*
==============
SCR_DrawRam
==============
*/
void SCR_DrawRam (void)
{
	if (!scr_showram.value)
		return;

	if (!r_cache_thrash)
		return;

	Draw_Pic (scr_vrect.x+32, scr_vrect.y, scr_ram);
}

/*
==============
SCR_DrawTurtle
==============
*/
void SCR_DrawTurtle (void)
{
	static int	count;
	
	if (!scr_showturtle.value)
		return;

	if (host_frametime < 0.1)
	{
		count = 0;
		return;
	}

	count++;
	if (count < 3)
		return;

	Draw_Pic (scr_vrect.x, scr_vrect.y, scr_turtle);
}

/*
==============
SCR_DrawNet
==============
*/
void SCR_DrawNet (void)
{
	if (realtime - cl.last_received_message < 0.3)
		return;
	if (cls.demoplayback)
		return;

	Draw_Pic (scr_vrect.x+64, scr_vrect.y, scr_net);
}

/*
==============
DrawPause
==============
*/
void SCR_DrawPause (void)
{
	qpic_t	*pic;

	if (!scr_showpause.value)		// turn off for screenshots
		return;

	if (!cl.paused)
		return;

	pic = Draw_CachePic ("gfx/pause.lmp");
	Draw_Pic ( (vid.width - pic->width)/2, 
		(vid.height - 48 - pic->height)/2, pic);
}



/*
==============
SCR_DrawLoading
==============
*/
void SCR_DrawLoading (void)
{
	qpic_t	*pic;

	if (!scr_drawloading)
		return;
		
	pic = Draw_CachePic ("gfx/loading.lmp");
	Draw_Pic ( (vid.width - pic->width)/2, 
		(vid.height - 48 - pic->height)/2, pic);
}



//=============================================================================


/*
==================
SCR_SetUpToDrawConsole
==================
*/
void SCR_SetUpToDrawConsole (void)
{
	Con_CheckResize ();
	
	if (scr_drawloading)
		return;		// never a console with loading plaque
		
// decide on the height of the console
	con_forcedup = !cl.worldmodel || cls.signon != SIGNONS;

	if (con_forcedup)
	{
		scr_conlines = vid.height;		// full screen
		scr_con_current = scr_conlines;
	}
	else if (key_dest == key_console)
		scr_conlines = vid.height/2;	// half screen
	else
		scr_conlines = 0;				// none visible
	
	if (scr_conlines < scr_con_current)
	{
		scr_con_current -= scr_conspeed.value*host_frametime;
		if (scr_conlines > scr_con_current)
			scr_con_current = scr_conlines;

	}
	else if (scr_conlines > scr_con_current)
	{
		scr_con_current += scr_conspeed.value*host_frametime;
		if (scr_conlines < scr_con_current)
			scr_con_current = scr_conlines;
	}

	if (clearconsole++ < vid.numpages)
	{
		scr_copytop = 1;
		Draw_TileClear (0,(int)scr_con_current,vid.width, vid.height - (int)scr_con_current);
		Sbar_Changed ();
	}
	else if (clearnotify++ < vid.numpages)
	{
		scr_copytop = 1;
		Draw_TileClear (0,0,vid.width, con_notifylines);
	}
	else
		con_notifylines = 0;
}
	
/*
==================
SCR_DrawConsole
==================
*/
void SCR_DrawConsole (void)
{
	if (scr_con_current)
	{
		scr_copyeverything = 1;
		Con_DrawConsole (scr_con_current, true);
		clearconsole = 0;
	}
	else
	{
		if (key_dest == key_game || key_dest == key_message)
			Con_DrawNotify ();	// only draw notify in game
	}
}


/* 
============================================================================== 
 
						SCREEN SHOTS 
 
============================================================================== 
*/ 
 

typedef struct
{
    char	manufacturer;
    char	version;
    char	encoding;
    char	bits_per_pixel;
    unsigned short	xmin,ymin,xmax,ymax;
    unsigned short	hres,vres;
    unsigned char	palette[48];
    char	reserved;
    char	color_planes;
    unsigned short	bytes_per_line;
    unsigned short	palette_type;
    char	filler[58];
    unsigned char	data;			// unbounded
} pcx_t;

/* 
============== 
WritePCXfile 
============== 
*/ 
void WritePCXfile (char *filename, byte *data, int width, int height,
	int rowbytes, byte *palette) 
{
	int		i, j, length;
	pcx_t	*pcx;
	byte		*pack;
	  
	pcx = Hunk_TempAlloc (width*height*2+1000);
	if (pcx == NULL)
	{
		Con_Printf("SCR_ScreenShot_f: not enough memory\n");
		return;
	} 
 
	pcx->manufacturer = 0x0a;	// PCX id
	pcx->version = 5;			// 256 color
 	pcx->encoding = 1;		// uncompressed
	pcx->bits_per_pixel = 8;		// 256 color
	pcx->xmin = 0;
	pcx->ymin = 0;
	pcx->xmax = LittleShort((short)(width-1));
	pcx->ymax = LittleShort((short)(height-1));
	pcx->hres = LittleShort((short)width);
	pcx->vres = LittleShort((short)height);
	Q_memset (pcx->palette,0,sizeof(pcx->palette));
	pcx->color_planes = 1;		// chunky image
	pcx->bytes_per_line = LittleShort((short)width);
	pcx->palette_type = LittleShort(2);		// not a grey scale
	Q_memset (pcx->filler,0,sizeof(pcx->filler));

// pack the image
	pack = &pcx->data;
	
	for (i=0 ; i<height ; i++)
	{
		for (j=0 ; j<width ; j++)
		{
			if ( (*data & 0xc0) != 0xc0)
				*pack++ = *data++;
			else
			{
				*pack++ = 0xc1;
				*pack++ = *data++;
			}
		}

		data += rowbytes - width;
	}
			
// write the palette
	*pack++ = 0x0c;	// palette ID byte
	for (i=0 ; i<768 ; i++)
		*pack++ = *palette++;
		
// write output file 
	length = pack - (byte *)pcx;
	COM_WriteFile (filename, pcx, length);
} 
 


/* 
================== 
SCR_ScreenShot_f
================== 
*/  
void SCR_ScreenShot_f (void) 
{ 
	int     i; 
	char		pcxname[80]; 
	char		checkname[MAX_OSPATH];

// 
// find a file name to save it to 
// 
	strcpy(pcxname,"quake00.pcx");
		
	for (i=0 ; i<=99 ; i++) 
	{ 
		pcxname[5] = i/10 + '0'; 
		pcxname[6] = i%10 + '0'; 
		sprintf (checkname, "%s/%s", com_gamedir, pcxname);
		if (Sys_FileTime(checkname) == -1)
			break;	// file doesn't exist
	} 
	if (i==100) 
	{
		Con_Printf ("SCR_ScreenShot_f: Couldn't create a PCX file\n"); 
		return;
 	}

// 
// save the pcx file 
// 
	D_EnableBackBufferAccess ();	// enable direct drawing of console to back
									//  buffer

	WritePCXfile (pcxname, vid.buffer, vid.width, vid.height, vid.rowbytes,
				  host_basepal);

	D_DisableBackBufferAccess ();	// for adapters that can't stay mapped in
									//  for linear writes all the time

	Con_Printf ("Wrote %s\n", pcxname);
} 


//=============================================================================


/*
===============
SCR_BeginLoadingPlaque

================
*/
void SCR_BeginLoadingPlaque (void)
{
	S_StopAllSounds (true);

	if (cls.state != ca_connected)
		return;
	if (cls.signon != SIGNONS)
		return;
	
// redraw with no console and the loading plaque
	Con_ClearNotify ();
	scr_centertime_off = 0;
	scr_con_current = 0;

	scr_drawloading = true;
	scr_fullupdate = 0;
	Sbar_Changed ();
	SCR_UpdateScreen ();
	scr_drawloading = false;

	scr_disabled_for_loading = true;
	scr_disabled_time = realtime;
	scr_fullupdate = 0;
}

/*
===============
SCR_EndLoadingPlaque

================
*/
void SCR_EndLoadingPlaque (void)
{
	scr_disabled_for_loading = false;
	scr_fullupdate = 0;
	Con_ClearNotify ();
}

//=============================================================================

char	*scr_notifystring;
qboolean	scr_drawdialog;

void SCR_DrawNotifyString (void)
{
	char	*start;
	int		l;
	int		j;
	int		x, y;

	start = scr_notifystring;

	y = vid.height*0.35;

	do	
	{
	// scan the width of the line
		for (l=0 ; l<40 ; l++)
			if (start[l] == '\n' || !start[l])
				break;
		x = (vid.width - l*8)/2;
		for (j=0 ; j<l ; j++, x+=8)
			Draw_Character (x, y, start[j]);	
			
		y += 8;

		while (*start && *start != '\n')
			start++;

		if (!*start)
			break;
		start++;		// skip the \n
	} while (1);
}

/*
==================
SCR_ModalMessage

Displays a text string in the center of the screen and waits for a Y or N
keypress.  
==================
*/
int SCR_ModalMessage (char *text)
{
	if (cls.state == ca_dedicated)
		return true;

	scr_notifystring = text;
 
// draw a fresh screen
	scr_fullupdate = 0;
	scr_drawdialog = true;
	SCR_UpdateScreen ();
	scr_drawdialog = false;
	
	S_ClearBuffer ();		// so dma doesn't loop current sound

	do
	{
		key_count = -1;		// wait for a key down and up
		Sys_SendKeyEvents ();
	} while (key_lastpress != 'y' && key_lastpress != 'n' && key_lastpress != K_ESCAPE);

	scr_fullupdate = 0;
	SCR_UpdateScreen ();

	return key_lastpress == 'y';
}


//=============================================================================

/*
===============
SCR_BringDownConsole

Brings the console down and fades the palettes back to normal
================
*/
void SCR_BringDownConsole (void)
{
	int		i;
	
	scr_centertime_off = 0;
	
	for (i=0 ; i<20 && scr_conlines != scr_con_current ; i++)
		SCR_UpdateScreen ();

	cl.cshifts[0].percent = 0;		// no area contents palette on next frame
	VID_SetPalette (host_basepal);
}


/*
==================
SCR_UpdateScreen

This is called every frame, and can also be called explicitly to flush
text to the screen.

WARNING: be very careful calling this from elsewhere, because the refresh
needs almost the entire 256k of stack space!
==================
*/
#ifdef PS2_GS_WARP
static void SCR_ExpandMenuHud(void)
{
	int source_x = cl.gametype == GAME_DEATHMATCH ? 0 : (vid.width - 320) / 2;
	byte source[320];
	for (int y = vid.height - sb_lines; y < vid.height; ++y) {
		byte *row = vid.buffer + y * vid.rowbytes;
		memcpy(source, row + source_x, sizeof(source));
		for (int x = 0; x < vid.width; ++x)
			row[x] = source[x >> 1];
	}
}
#endif

void SCR_UpdateScreen (void)
{
#ifdef PS2_A306W
	extern int ps2_notify_height;
	ps2_notify_height = 0;
#endif
#ifdef PS2_GS_WARP
	static qboolean hud_menu_previous;
	qboolean hud_menu;
#endif
	static float	oldscr_viewsize;
	static float	oldlcd_x;
	vrect_t		vrect;
	#ifdef PS2_OTHER_PROFILE
	ps2_screen_start = Sys_FloatTime();
	#endif
	
	if (scr_skipupdate || block_drawing)
		return;

	scr_copytop = 0;
	scr_copyeverything = 0;

	if (scr_disabled_for_loading)
	{
		if (realtime - scr_disabled_time > 60)
		{
			scr_disabled_for_loading = false;
			Con_Printf ("load failed.\n");
		}
		else
			return;
	}

	if (cls.state == ca_dedicated)
		return;				// stdout only

	if (!scr_initialized || !con_initialized)
		return;				// not initialized yet

	if (scr_viewsize.value != oldscr_viewsize)
	{
		oldscr_viewsize = scr_viewsize.value;
		vid.recalc_refdef = 1;
	}
	
//
// check for vid changes
//
	if (oldfov != scr_fov.value)
	{
		oldfov = scr_fov.value;
		vid.recalc_refdef = true;
	}
	
	if (oldlcd_x != lcd_x.value)
	{
		oldlcd_x = lcd_x.value;
		vid.recalc_refdef = true;
	}
	
	if (oldscreensize != scr_viewsize.value)
	{
		oldscreensize = scr_viewsize.value;
		vid.recalc_refdef = true;
	}
	
	if (vid.recalc_refdef)
	{
	// something changed, so reorder the screen
		SCR_CalcRefdef ();
	}

//
// do 3D refresh drawing, and then update the screen
//
	D_EnableBackBufferAccess ();	// of all overlay stuff if drawing directly

	if (scr_fullupdate++ < vid.numpages)
	{	// clear the entire screen
		scr_copyeverything = 1;
		Draw_TileClear (0,0,vid.width,vid.height);
		Sbar_Changed ();
	}

	pconupdate = NULL;


	SCR_SetUpToDrawConsole ();
	SCR_EraseCenterString ();

	D_DisableBackBufferAccess ();	// for adapters that can't stay mapped in
									//  for linear writes all the time

	VID_LockBuffer ();

	#ifdef PS2_OTHER_PROFILE
	ps2_view_start = Sys_FloatTime();
	#ifdef PS2_RENDER_REST_PROFILE
	memset(ps2_render_rest_current, 0, sizeof(ps2_render_rest_current));
	#endif
	#endif
#ifdef PS2_DEMO_WARP_PROFILE
    float demo_view_start = CL_PS2_DemoWarpStart();
#endif
#ifdef PS2_GS_WARP
    PS2_GS_WarpBegin(
#ifdef PS2_DEMO_WARP_GS_AB
        CL_PS2_DemoWarpGS() &&
#endif
        key_dest == key_game &&
        !cl.intermission && !scr_drawdialog && !scr_drawloading &&
        !con_forcedup && !scr_con_current && !sb_showscores && !lcd_x.value &&
        vid.width == 640 && sb_lines > 0 && !scr_vrect.x && !scr_vrect.y &&
        scr_vrect.width == vid.width && scr_vrect.height == vid.height - sb_lines);
#endif
	V_RenderView ();
	AP_Stage(AP_HUD);
#ifdef PS2_DEMO_WARP_PROFILE
    if (r_frame_warped) CL_PS2_DemoWarpEnd(DEMO_WARP_VIEW, demo_view_start);
#endif
	#ifdef PS2_OTHER_PROFILE
	ps2_view_end = Sys_FloatTime();
	#endif

	VID_UnlockBuffer ();

	D_EnableBackBufferAccess ();	// of all overlay stuff if drawing directly
#ifdef PS2_GS_WARP
	hud_menu = key_dest == key_menu && vid.width == 640 && sb_lines > 0;
	if (hud_menu || hud_menu_previous)
		Sbar_Changed();
	hud_menu_previous = hud_menu;
#endif

	if (scr_drawdialog)
	{
		Sbar_Draw ();
		Draw_FadeScreen ();
		SCR_DrawNotifyString ();
		scr_copyeverything = true;
	}
	else if (scr_drawloading)
	{
		SCR_DrawLoading ();
		Sbar_Draw ();
	}
	else if (cl.intermission == 1 && key_dest == key_game)
	{
		Sbar_IntermissionOverlay ();
	}
	else if (cl.intermission == 2 && key_dest == key_game)
	{
		Sbar_FinaleOverlay ();
		SCR_CheckDrawCenterString ();
	}
	else if (cl.intermission == 3 && key_dest == key_game)
	{
		SCR_CheckDrawCenterString ();
	}
	else
	{
		SCR_DrawRam ();
		SCR_DrawNet ();
		SCR_DrawTurtle ();
		SCR_DrawPause ();
		SCR_CheckDrawCenterString ();
		Sbar_Draw ();
#ifdef PS2_GS_WARP
		if (hud_menu && scr_con_current < vid.height)
			SCR_ExpandMenuHud();
#endif
		SCR_DrawConsole ();
		M_Draw ();
	}

	D_DisableBackBufferAccess ();	// for adapters that can't stay mapped in
									//  for linear writes all the time
	if (pconupdate)
	{
		D_UpdateRects (pconupdate);
	}

#ifdef PS2_GS_WARP_NATIVE
	if (PS2_GS_WarpNativeScene()) {
		cshift_t *shift = &cl.cshifts[CSHIFT_CONTENTS];
		PS2_GS_WarpTint(shift->destcolor, shift->percent);
	}
#endif
	V_UpdatePalette ();

//
// update one of three areas
//

	if (scr_copyeverything)
	{
		vrect.x = 0;
		vrect.y = 0;
		vrect.width = vid.width;
		vrect.height = vid.height;
		vrect.pnext = 0;
	
		VID_Update (&vrect);
	}
	else if (scr_copytop)
	{
		vrect.x = 0;
		vrect.y = 0;
		vrect.width = vid.width;
		vrect.height = vid.height - sb_lines;
		vrect.pnext = 0;
	
		VID_Update (&vrect);
	}	
	else
	{
		vrect.x = scr_vrect.x;
		vrect.y = scr_vrect.y;
		vrect.width = scr_vrect.width;
		vrect.height = scr_vrect.height;
		vrect.pnext = 0;
	
		VID_Update (&vrect);
	}
}


/*
==================
SCR_UpdateWholeScreen
==================
*/
void SCR_UpdateWholeScreen (void)
{
	scr_fullupdate = 0;
	SCR_UpdateScreen ();
}
