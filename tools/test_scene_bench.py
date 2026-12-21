"""Check actual scene benchmark sequencing with deterministic rendering and time."""
import os
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
screen = (root / "source/screen.c").read_text()
efrags = (root / "source/r_efrag.c").read_text()
store_start = efrags.index("void R_StoreEfrags (")
store_end = efrags.index("\n}", store_start) + 2
start = screen.index("#define SCENE_WARMUP")
end = screen.index("\n#endif\n\n/*\n==================\nSCR_Init", start)
gs = (root / "source/ps2_gs.c").read_text()
probe_start = gs.index("static void build_lightmap_probe(")
probe_end = gs.index("\n#ifdef PS2_WORLD_STAGE_AUDIT", probe_start)
cache_start = gs.index("#define SCENE_LM_CACHE_SLOTS")
cache_end = gs.index("\n#endif", cache_start)
npot_start = gs.index("static unsigned char scene_npot_pixels")
npot_end = gs.index("\n}\n#endif\n#endif", npot_start) + 2
resample_start = gs.index("static int texture_log2(")
resample_end = gs.index("\n#ifdef PS2_GS_WIDE_TEXTURE_SLOT", resample_start)
pixels_start = gs.index("static const unsigned char *texture_upload_pixels(")
pixels_end = gs.rindex("\n#ifdef PS2_SCENE_BENCH", pixels_start, npot_start)
surf = (root / "source/d_surf.c").read_text()
surf_start = surf.index("surfcache_t *D_CacheSurface (")
surf_end = surf.index("\n}", surf_start) + 2
revision_source = r"""
typedef unsigned char pixel_t;
typedef struct { int id; } texture_t;
typedef struct surfcache_s {
    struct surfcache_s **owner;
    texture_t *texture;
    int dlight, lightadj[4];
    float mipscale;
    unsigned texture_revision;
    pixel_t data[64];
} surfcache_t;
typedef struct {
    struct { texture_t *texture; } *texinfo;
    int styles[4], dlightframe, extents[2];
    surfcache_t *cachespots[4];
} msurface_t;
static struct {
    texture_t *texture;
    int lightadj[4], surfmip, surfwidth, rowbytes, surfheight;
    pixel_t *surfdat;
    msurface_t *surf;
} r_drawsurf;
static float surfscale;
static int c_surf, d_lightstylevalue[4];
static surfcache_t recycled;
static texture_t animations[2];
static int animation_frame;
static texture_t *R_TextureAnimation(texture_t *texture) { return texture + animation_frame; }
static surfcache_t *D_SCAlloc(int width, int size) {
    assert(width==8 && size==64);
    return &recycled;
}
static void R_DrawSurface(void) { memset(r_drawsurf.surfdat, c_surf, 64); }
""" + surf[surf_start:surf_end] + r"""
static void test_surface_revision(void)
{
    msurface_t face={.extents={8,8}};
    __typeof__(*face.texinfo) info={animations};
    face.texinfo=&info;
    surfcache_t *cache=D_CacheSurface(&face,0);
    unsigned stamp=cache->texture_revision;
    assert(stamp && D_CacheSurface(&face,0)->texture_revision==stamp);
    animation_frame=1;
    assert(D_CacheSurface(&face,0)->texture_revision > stamp);
    stamp=cache->texture_revision;
    d_lightstylevalue[0]=256;
    assert(D_CacheSurface(&face,0)->texture_revision > stamp);
    stamp=cache->texture_revision;
    face.dlightframe=r_framecount;
    assert(D_CacheSurface(&face,0)->texture_revision > stamp);
    stamp=cache->texture_revision;
    ++r_framecount;
    assert(D_CacheSurface(&face,0)->texture_revision > stamp);
    stamp=cache->texture_revision;
    face.cachespots[0]=NULL;
    assert(D_CacheSurface(&face,0)==cache && cache->texture_revision > stamp);
}
"""
cache_source = r"""
#include <stdint.h>
#define PS2_GS_GLQUAKE_LIGHTING
#define PS2_GS_DYNAMIC_LIGHTMAPS
typedef uint32_t uint32;
typedef struct {
    const void *lightmap_surface;
    const unsigned char *lightmap_samples;
    int lightmap_width, lightmap_height, ambient_light, lightmap_dynamic;
    unsigned char lightmap_styles[4];
    int lightmap_scales[4];
} gs_world_batch_surface_t;
static uint32 lightmap_rgba[1024];
static unsigned dynamic_lightmap[1024];
static int fullbright, dynamic_brightness;
static int PS2_GS_WorldFullbright(void) { return fullbright; }
static void R_AddDynamicSurfaceLights(const void *surface, unsigned *lights) {
    lights[0] = dynamic_brightness;
}
""" + gs[probe_start:probe_end] + "\n" + gs[cache_start:cache_end] + r"""

static void assert_payload(const gs_world_batch_surface_t *surface, int expected_hit) {
    int hit;
    const uint32 *pixels = scene_lightmap_payload(surface, &hit);
    uint32 actual[1024];
    size_t bytes = surface->lightmap_width * surface->lightmap_height * sizeof(*pixels);
    memcpy(actual, pixels, bytes);
    assert(hit == expected_hit);
    build_lightmap_probe(surface);
    assert(!memcmp(actual, lightmap_rgba, bytes));
}

static void test_lightmap_cache(void) {
    unsigned char samples[16] = {23, 54, 75, 96};
    unsigned char alternate[16] = {10, 65, 17, 81};
    gs_world_batch_surface_t surface = {
        .lightmap_surface = &level,
        .lightmap_samples = samples,
        .lightmap_width = 4,
        .lightmap_height = 2,
        .lightmap_styles = {0, 255, 255, 255},
        .lightmap_scales = {128, 128, 0, 0}
    };
    scene_lm_cache.value = 1;
    assert_payload(&surface, 0);
    assert_payload(&surface, 1);
    surface.lightmap_scales[0] = 192;
    assert_payload(&surface, 0);
    surface.ambient_light = 12;
    assert_payload(&surface, 0);
    surface.lightmap_styles[1] = 1;
    assert_payload(&surface, 0);
    surface.lightmap_width = 2;
    surface.lightmap_height = 4;
    assert_payload(&surface, 0);
    surface.lightmap_samples = alternate;
    assert_payload(&surface, 0);
    fullbright = 1;
    assert_payload(&surface, 0);
    assert_payload(&surface, 1);
    fullbright = 0;
    assert_payload(&surface, 0);
    surface.lightmap_dynamic = 1;
    dynamic_brightness = 4096;
    assert_payload(&surface, 0);
    dynamic_brightness = 8192;
    assert_payload(&surface, 0);
    surface.lightmap_dynamic = 0;
    assert_payload(&surface, 1);
    PS2_SceneLightmapCacheReset();
    assert_payload(&surface, 0);
    scene_lm_cache.value = 0;
    assert_payload(&surface, 0);
}
"""
source = r"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define MAX_QPATH 64
#define PS2_GS_WORLD_BATCH_MAX_SURFACES 800
#define SIGNONS 4
#define true 1
#define key_game 1
#define VectorCopy(a,b) memcpy((b),(a),sizeof(vec3_t))
#define Con_Printf(...) ((void)0)
#define Sys_Printf(...) ((void)0)
typedef int qboolean;
typedef float vec3_t[3];
typedef struct { const char *name, *string; float value; } cvar_t;
static struct { int active; } sv = {1};
static struct { int signon, demoplayback; } cls = {SIGNONS,0};
static struct { const char *name; } level = {"maps/start.bsp"};
static struct { int maxclients, intermission, paused; __typeof__(level) *worldmodel; double time, oldtime; } cl = {1,0,0,&level,10,9.95};
static struct { int gate,reason,first,resource,scene_reject,entity_failure,entity_used,entity_limit; const char *entity_model; } ps2_hall_audit = {0,2,0,0,3};
static struct { vec3_t vieworg, viewangles; } r_refdef = {{1,2,3},{4,5,6}};
static struct { int width, height, recalc_refdef; } vid = {320,224};
static struct { float value; } scr_viewsize={90}, scr_fov={110}, lcd_x={1};
static void Cvar_SetValue(const char *name,float value) {
    if (!strcmp(name,"viewsize")) scr_viewsize.value=value;
    else if (!strcmp(name,"fov")) scr_fov.value=value;
    else { assert(!strcmp(name,"lcd_x")); lcd_x.value=value; }
}
static int key_dest, scr_con_current, con_forcedup, renders, hold, software;
enum { mod_alias, mod_brush, mod_sprite };
typedef struct { int type; } model_t;
typedef struct { model_t *model; int visframe; } entity_t;
typedef struct efrag_s { entity_t *entity; struct efrag_s *leafnext; } efrag_t;
#define MAX_VISEDICTS 256
static model_t alias_model = {mod_alias};
static entity_t dynamic_entity = {&alias_model}, temp_entity = {&alias_model}, flame = {&alias_model};
static efrag_t flame_fragment = {&flame}, repeated_fragment = {&flame, &flame_fragment};
static efrag_t *visible_fragments = &repeated_fragment;
static entity_t *cl_visedicts[MAX_VISEDICTS] = {&dynamic_entity, &temp_entity, &flame};
static int r_framecount = 1, cl_numvisedicts = 3, cl_scene_base_visedicts = 2;
#define Sys_Error(...) assert(0)
static double host_frametime = .05;
static float tick;
static int world_arg, invalid_submit, invalid_tex, mixed_native;
static int Cmd_Argc(void) { return world_arg ? 2 : 1; }
static void PS2_GS_LightmapPageStats(unsigned *,unsigned *,unsigned *);
static const char *Cmd_Argv(int index) {
    assert(index==1);
    if (world_arg==5) return "npot";
    if (world_arg==6) return "npotdetail";
    if (world_arg==7) return "npotfull";
    if (world_arg==4) return "submit";
    return world_arg==3 ? "cache" : world_arg==2 ? "lightmaps" : "world";
}
static float Sys_FloatTime(void) { return tick; }
static int PS2_GS_WorldDebugMode(void) { return 0; }
static void Con_ClearNotify(void) {}
static void Draw_Fill(int a,int b,int c,int d,int e) { assert(c==320 && d==106); }
static unsigned npot_rows, fallback_rows;
static void Draw_String(int a,int b,const char *c) {
    assert(a==4 && b<=97 && strlen(c)<=39);
    if (!strcmp(c,"NPOT MAP BUILDS 360 / 360")) npot_rows |= 1;
    if (!strcmp(c,"NPOT BRUSH BUILDS 360 / 1080")) npot_rows |= 2;
    if (!strcmp(c,"POOL 0.0/128K  SLOTS 0/2")) npot_rows |= 4;
    if (!strcmp(c,"REJECT BYTES 180 SLOTS 0")) npot_rows |= 8;
    if (!strcmp(c,"HITS 720 BRUSH 720 CHANGED 0")) npot_rows |= 16;
    if (!strcmp(c,"ON SW #1 ENTITY REJECTED")) fallback_rows |= 1;
    if (!strcmp(c,"OFF SW #1 SURFACE REJECTED")) fallback_rows |= 2;
    if (!strcmp(c,"ENTITY E8 Q128/128 ogre.mdl")) fallback_rows |= 4;
    if (!strcmp(c,"GATE 0 R5 F8 RES3")) fallback_rows |= 8;
}
static void SCR_UpdateScreen(void);
""" + efrags[store_start:store_end] + "\n" + (root / "source/ps2_scene_bench.h").read_text() + screen[start:end] + r"""
static void PS2_GS_LightmapPageStats(unsigned *pages,unsigned *draws,unsigned *fallbacks) {
    *pages = *fallbacks = 0;
    *draws = PS2_SceneBenchSkipLightmaps() ? 0 : 7;
}
static unsigned ee_count;
unsigned PS2_SceneBenchReadCount(void) { return ee_count; }
static void SCR_UpdateScreen(void) {
    assert(cl_numvisedicts==2 && cl_visedicts[0]==&dynamic_entity && cl_visedicts[1]==&temp_entity);
    ++r_framecount;
    R_StoreEfrags(&visible_fragments);
    assert(cl_numvisedicts==3 && cl_visedicts[2]==&flame);
    assert(scr_viewsize.value==100 && scr_fov.value==90 && lcd_x.value==0);
    assert(cl.time==cl.oldtime);
    assert(cl.paused && host_frametime == 0 && PS2_SceneBenchActive());
    assert(r_refdef.vieworg[0] == 1 && r_refdef.viewangles[0] == 4);
    r_refdef.vieworg[0] = 99; r_refdef.viewangles[0] = 99;
    if (scene_compare_cache) {
        assert(!PS2_SceneBenchSkipLightmaps() && !ps2_scene_prep_active);
        assert(PS2_SceneBenchUseLightmapCache() == !(scene_run & 1));
        PS2_SceneBenchCacheSample(PS2_SceneBenchUseLightmapCache());
    }
    if (world_arg==7) assert(!PS2_SceneBenchWorldOnly() && !PS2_SceneBenchSkipLightmaps());
    if ((PS2_SceneBenchWorldOnly() || world_arg==7) && !scene_compare_lightmaps && !scene_compare_cache) {
        assert(ps2_scene_prep_active == !scene_profile_submit);
        if (ps2_scene_prep_active) {
            ps2_scene_prep_ticks[SCENE_PREP_TOTAL]=1000;
            ps2_scene_prep_ticks[SCENE_BSP]=600;
            ps2_scene_prep_ticks[SCENE_CAPTURE]=500;
            ps2_scene_prep_ticks[SCENE_CLIP]=180;
            ps2_scene_prep_ticks[SCENE_PROJECT]=140;
            ps2_scene_prep_ticks[SCENE_BRUSH]=100;
            ps2_scene_prep_ticks[SCENE_ADMIT]=200;
            ps2_scene_prep_ticks[SCENE_LM_BUILD]=70;
            ps2_scene_prep_ticks[SCENE_LM_COPY]=20;
            const unsigned char styles[4]={0,255,255,255};
            int scales[4]={256,0,0,0};
            PS2_SceneBenchLightmap(&level, NULL, 4, 8, 0, 0, 0, styles, scales);
            PS2_SceneBenchLightmap(&level, NULL, 4, 8, 0, 1, 0, styles, scales);
            scales[0] += scene_frame & 1;
            PS2_SceneBenchLightmap(&level, NULL, 4, 8, 0, 0, 0, styles, scales);
        }
        assert(PS2_SceneBenchProfileSubmit() == (scene_profile_submit && scene_frame >= SCENE_WARMUP));
        if (PS2_SceneBenchProfileSubmit()) {
            assert(ps2_scene_submit_ticks[SCENE_SUBMIT_GEOM] == 0);
            assert(ps2_scene_submit_packets[0] == 0);
            assert(ps2_scene_tex_ticks[SCENE_TEX_LOOKUP] == 0);
            assert(ps2_scene_tex_events[SCENE_TEX_MISS] == 0);
            ps2_scene_submit_active = 1;
            ee_count = (unsigned)-10;
            ps2_scene_submit_scope_t geometry = PS2_SceneSubmitStart();
            ee_count += 400;
            ps2_scene_submit_ticks[SCENE_SUBMIT_CACHE] = 50;
            ps2_scene_submit_ticks[SCENE_SUBMIT_SEND] = 25;
            ps2_scene_submit_ticks[SCENE_SUBMIT_WAIT] = 125;
            PS2_SceneSubmitEnd(SCENE_SUBMIT_GEOM, geometry);
            ps2_scene_submit_ticks[SCENE_SUBMIT_TOTAL] = invalid_submit ? 399 : 900;
            ps2_scene_submit_ticks[SCENE_SUBMIT_TEXTURE] = 300;
            ps2_scene_tex_ticks[SCENE_TEX_LOOKUP] = 10;
            ps2_scene_tex_ticks[SCENE_TEX_RESAMPLE_MISS] = 160;
            ps2_scene_tex_ticks[SCENE_TEX_RESAMPLE_REFRESH] = 100;
            ps2_scene_tex_ticks[SCENE_TEX_CHAIN] = 20;
            ps2_scene_tex_events[SCENE_TEX_HIT] = 15;
            ps2_scene_tex_events[SCENE_TEX_MISS] = 6;
            ps2_scene_tex_events[SCENE_TEX_REFRESH] = 4;
            ps2_scene_tex_events[SCENE_TEX_NPOT_MISS] = invalid_tex ? 7 : 5;
            if (PS2_SceneBenchUseTextureCache()) {
                ps2_scene_tex_events[SCENE_TEX_REUSED] = 4;
                ps2_scene_tex_events[SCENE_TEX_BRUSH_REUSED] = 4;
                ps2_scene_tex_events[SCENE_TEX_NPOT_MISS] = 1;
                ps2_scene_tex_ticks[SCENE_TEX_RESAMPLE_MISS] = 20;
                ps2_scene_submit_ticks[SCENE_SUBMIT_TEXTURE] = 160;
            }
            ps2_scene_tex_events[SCENE_TEX_NPOT_REFRESH] = 3;
            ps2_scene_tex_events[SCENE_TEX_BRUSH_BUILD] = PS2_SceneBenchUseTextureCache() ? 2 : 6;
            if (PS2_SceneBenchUseTextureCache())
                ps2_scene_tex_events[SCENE_TEX_POOL_BYTES_REJECT] = 1;
            ps2_scene_submit_packets[0] = 40;
            ps2_scene_submit_packets[1] = 3;
            if (PS2_SceneBenchAuditNpot()) {
                int enabled = PS2_SceneBenchUseTextureCache();
                PS2_SceneBenchNpotSample(&level, 1, 48, 48, 6400, enabled ? 0 : 80,
                    enabled ? SCENE_NPOT_HIT : SCENE_NPOT_BUILD);
                PS2_SceneBenchNpotSample(&sv, 1, 96, 64, 14336, enabled ? 0 : 150,
                    enabled ? SCENE_NPOT_REJECT : SCENE_NPOT_BUILD);
            }
            ps2_scene_submit_active = 0;
        }
        const float durations[] = {.005f, .009f, .002f};
        for (int phase = 0; phase < SCENE_PHASE_COUNT; ++phase) {
            float started = PS2_SceneBenchPhaseStart();
            tick += durations[phase];
            PS2_SceneBenchPhaseEnd(phase, started);
        }
    }
    tick += (scene_frame < SCENE_WARMUP ? .08f : (PS2_SceneBenchSkipLightmaps() ? .03f : .04f));
    int native = !software && !(mixed_native && !(scene_frame % 4) &&
        (mixed_native == 1 || !(scene_run & 1)));
    if (world_arg==7 && !native) {
        int off = scene_run & 1;
        ps2_hall_audit.gate = off ? 0 : 8;
        ps2_hall_audit.reason = off ? 5 : 2;
        ps2_hall_audit.first = off ? 8 : 6;
        ps2_hall_audit.resource = off ? 3 : 0;
        ps2_hall_audit.scene_reject = scene_frame == SCENE_WARMUP ? (off ? 1 : 2) : 3;
        ps2_hall_audit.entity_failure = scene_frame == SCENE_WARMUP ? 8 : 9;
        ps2_hall_audit.entity_used = ps2_hall_audit.entity_limit = 128;
        ps2_hall_audit.entity_model = scene_frame == SCENE_WARMUP ? "progs/ogre.mdl" : "progs/other.mdl";
    }
    if (!hold) PS2_SceneBenchPresent(native);
    ++renders;
}
""" + cache_source + r"""
#define PS2_SCENE_BENCH
#define PS2_GS_NPOT_SHIFT_RESAMPLE
static int scene_tex_active, scene_tex_refresh, scene_tex_brush, scene_tex_cache_enabled;
static unsigned scene_tex_revision;
static unsigned char texture_resample_pixels[65536];
""" + gs[resample_start:resample_end] + gs[pixels_start:pixels_end] + gs[npot_start:npot_end] + r"""

static void test_npot_cache(void)
{
    static unsigned char source[256 * 192], staged[256 * 192], expected[65536];
    for (unsigned i = 0; i < sizeof(source); ++i) source[i] = (unsigned char)(i * 13 + i / 43);
    memcpy(staged, source, sizeof(staged));
    int w, h;
    PS2_SceneTextureCacheReset();
    scene_tex_active = scene_tex_cache_enabled = scene_tex_brush = 1;
    scene_tex_revision = 1;
    assert(scene_npot_upload_pixels(source, source, 240, 16, &w, &h) == texture_resample_pixels);
    assert(scene_npot_count == 0);
    const unsigned char *pixels = scene_npot_upload_pixels(source, source, 256, 192, &w, &h);
    assert(w == 256 && h == 256 && pixels == texture_resample_pixels);
    memcpy(expected, pixels, sizeof(expected));
    unsigned reused = ps2_scene_tex_events[SCENE_TEX_BRUSH_REUSED];
    pixels = scene_npot_upload_pixels(source, staged, 256, 192, &w, &h);
    assert(pixels != texture_resample_pixels && !((uintptr_t)pixels & 63));
    assert(!memcmp(pixels, expected, sizeof(expected)));
    assert(ps2_scene_tex_events[SCENE_TEX_BRUSH_REUSED] == reused + 1);

    staged[0] ^= 255;
    scene_tex_revision = 2;
    unsigned changed = ps2_scene_tex_events[SCENE_TEX_BRUSH_CHANGED];
    pixels = scene_npot_upload_pixels(source, staged, 256, 192, &w, &h);
    assert(pixels == texture_resample_pixels && pixels[0] == staged[0]);
    assert(ps2_scene_tex_events[SCENE_TEX_BRUSH_CHANGED] == changed + 1 && scene_npot_count == 1);
    memcpy(expected, pixels, sizeof(expected));
    pixels = scene_npot_upload_pixels(source, staged, 256, 192, &w, &h);
    assert(pixels != texture_resample_pixels && !memcmp(pixels, expected, sizeof(expected)));

    scene_tex_revision = 0;
    assert(scene_npot_upload_pixels(source, source, 256, 192, &w, &h)[0] == source[0]);
    scene_tex_revision = 3;
    scene_npot_upload_pixels(staged, source, 256, 192, &w, &h);
    unsigned used, capacity, entries, entry_limit;
    PS2_SceneTextureCacheStats(&used, &capacity, &entries, &entry_limit);
    assert(used == capacity && used == 128 * 1024 && entries == 2 && entry_limit == 2);
    unsigned rejected = ps2_scene_tex_events[SCENE_TEX_POOL_BYTES_REJECT];
    assert(scene_npot_upload_pixels(expected, source, 256, 192, &w, &h) == texture_resample_pixels);
    assert(ps2_scene_tex_events[SCENE_TEX_POOL_BYTES_REJECT] == rejected + 1);
    PS2_SceneTextureCacheReset();
    assert(scene_npot_upload_pixels(source, source, 256, 192, &w, &h) == texture_resample_pixels);
}

""" + revision_source + r"""
int main(void) {
    con_forcedup=1; SCR_SceneBench_f(); assert(!PS2_SceneBenchActive());
    con_forcedup=0; SCR_SceneBench_f(); assert(PS2_SceneBenchActive()&&key_dest==key_game);
    while (PS2_SceneBenchActive()) {
        assert(PS2_SceneBenchFrame()); assert(!cl.paused && host_frametime == .05 && cl.oldtime == 9.95);
        assert(PS2_SceneBenchDraw());
    }
    assert(scr_viewsize.value==90 && scr_fov.value==110 && lcd_x.value==1 && vid.recalc_refdef);
    assert(renders==216 && !PS2_SceneBenchFrame() && cl_numvisedicts==3);
    for(int i=0;i<3;i++) {
        assert(fabs(scene_seconds[i]-2.4)<.001);
        assert(scene_native_samples[i]==60);
    }
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    SCR_SceneBench_f(); hold=1;
    assert(PS2_SceneBenchFrame() && !PS2_SceneBenchActive() && scene_error && PS2_SceneBenchDraw());
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    assert(!PS2_SceneBenchWorldOnly());
    world_arg=1; SCR_SceneBench_f(); hold=0; software=1;
    assert(PS2_SceneBenchWorldOnly());
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!PS2_SceneBenchWorldOnly());
    assert(scene_frame==SCENE_WARMUP && scene_seconds[0]==0 && scene_reject==3 && scene_reason==2);
    assert(PS2_SceneBenchDraw());
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    SCR_SceneBench_f(); key_dest=0;
    assert(!PS2_SceneBenchFrame() && !PS2_SceneBenchActive());
    assert(scr_viewsize.value==90 && scr_fov.value==110 && lcd_x.value==1);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    world_arg=2; software=0; SCR_SceneBench_f();
    assert(PS2_SceneBenchWorldOnly() && scene_run_count==6);
    while (PS2_SceneBenchActive()) {
        assert(PS2_SceneBenchSkipLightmaps()==(scene_run%2));
        assert(PS2_SceneBenchFrame());
    }
    assert(!PS2_SceneBenchSkipLightmaps() && PS2_SceneBenchDraw());
    for(int i=0;i<6;i++) {
        assert(fabs(scene_seconds[i]-(i%2 ? 1.8 : 2.4))<.001);
        assert(scene_native_samples[i]==60);
    }
    assert(scene_lightmap_draws[0]==1260 && scene_lightmap_draws[1]==0);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    world_arg=1; SCR_SceneBench_f();
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!scene_error && PS2_SceneBenchDraw());
    assert(fabs(scene_phase_seconds[SCENE_PREP]-.9)<.002);
    assert(fabs(scene_phase_seconds[SCENE_SUBMIT]-1.62)<.002);
    assert(fabs(scene_phase_seconds[SCENE_FINISH]-.36)<.002);
    assert(fabs(scene_seconds[0]-3.36)<.002);
    assert(!ps2_scene_prep_active);
    assert(fabs(scene_prep_ms[SCENE_BSP]/180-3.0)<.002);
    assert(fabs(scene_prep_ms[SCENE_CLIP]/180-.9)<.002);
    assert(fabs(scene_prep_ms[SCENE_LM_BUILD]/180-.35)<.002);
    assert(fabs(scene_prep_ms[SCENE_LM_COPY]/180-.1)<.002);
    assert(scene_lm_total==540 && scene_lm_total_hits==180 && scene_lm_total_dynamic==180);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    world_arg=3; SCR_SceneBench_f();
    assert(scene_run_count==6);
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!scene_error && PS2_SceneBenchDraw() && !PS2_SceneBenchUseLightmapCache());
    assert(scene_cache_requests[0]==180 && scene_cache_requests[1]==180);
    assert(scene_cache_hits[0]==180 && scene_cache_hits[1]==0);
    assert(scene_lightmap_draws[0]==1260 && scene_lightmap_draws[1]==1260);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    world_arg=4; SCR_SceneBench_f();
    assert(PS2_SceneBenchWorldOnly() && scene_run_count==3);
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!scene_error && PS2_SceneBenchDraw() && !ps2_scene_submit_active);
    assert(fabs(scene_submit_ms[SCENE_SUBMIT_GEOM]/180 - 2.0)<.002);
    assert(fabs(scene_submit_ms[SCENE_SUBMIT_WAIT]/180 - 1.25)<.002);
    assert(scene_submit_packets[0]==7200 && scene_submit_packets[1]==540 && scene_lm_total==0);
    assert(fabs(scene_tex_ms[SCENE_TEX_RESAMPLE_MISS]/180 - 1.6)<.002);
    assert(fabs(scene_tex_ms[SCENE_TEX_RESAMPLE_REFRESH]/180 - 1.0)<.002);
    assert(scene_tex_events[SCENE_TEX_REFRESH]==720 && scene_tex_events[SCENE_TEX_NPOT_REFRESH]==540);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    invalid_submit=1; SCR_SceneBench_f();
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!strcmp(scene_error, "INVALID SUBMIT COUNTERS") && PS2_SceneBenchDraw());
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    invalid_submit=0; invalid_tex=1; SCR_SceneBench_f();
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!strcmp(scene_error, "INVALID TEX COUNTERS") && PS2_SceneBenchDraw());
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    invalid_tex=0; world_arg=5; SCR_SceneBench_f();
    assert(scene_run_count==6);
    while (PS2_SceneBenchActive()) {
        assert(PS2_SceneBenchUseTextureCache() == !(scene_run & 1));
        assert(PS2_SceneBenchFrame());
    }
    assert(!scene_error && PS2_SceneBenchDraw() && !PS2_SceneBenchUseTextureCache());
    assert(scene_npot_events[0][SCENE_TEX_REUSED]==720 && scene_npot_events[1][SCENE_TEX_REUSED]==0);
    assert(scene_npot_events[0][SCENE_TEX_BRUSH_BUILD]==360 && scene_npot_events[1][SCENE_TEX_BRUSH_BUILD]==1080);
    assert(scene_npot_events[0][SCENE_TEX_POOL_BYTES_REJECT]==180 && scene_npot_events[1][SCENE_TEX_POOL_BYTES_REJECT]==0);
    assert(npot_rows==31);
    assert(fabs(scene_npot_tex_ms[0]/180 - 1.6)<.002 && fabs(scene_npot_tex_ms[1]/180 - 3.0)<.002);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    world_arg=6; SCR_SceneBench_f();
    assert(scene_npot_row_count==0 && !PS2_SceneBenchAuditNpot());
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!scene_error && PS2_SceneBenchDraw() && scene_npot_row_count==2);
    assert(scene_npot_rows[0].hits==180);
    assert(scene_npot_rows[1].rejects==180 && scene_npot_rows[1].bytes==14336);
    assert(fabs(scene_npot_rows[1].off_ms/180 - 1.5)<.002);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    world_arg=7; mixed_native=1; SCR_SceneBench_f();
    assert(!PS2_SceneBenchWorldOnly() && scene_run_count==6);
    while (PS2_SceneBenchActive()) {
        assert(PS2_SceneBenchUseTextureCache() == !(scene_run & 1));
        assert(PS2_SceneBenchFrame());
    }
    assert(!scene_error && PS2_SceneBenchDraw());
    for (int i=0; i<6; ++i) {
        assert(scene_native_samples[i]==45);
        assert(fabs(scene_seconds[i]-3.36)<.003);
    }
    assert(fabs(scene_npot_tex_ms[0]/180 - 1.2)<.002);
    assert(fallback_rows==15);
    assert(scene_first_software[0].reject==2 && scene_first_software[1].reject==1);
    r_refdef.vieworg[0]=1; r_refdef.viewangles[0]=4;
    software=1; SCR_SceneBench_f();
    assert(!scene_first_software[0].frame && !scene_first_software[1].frame);
    while (PS2_SceneBenchActive()) assert(PS2_SceneBenchFrame());
    assert(!scene_error && PS2_SceneBenchDraw());
    for (int i=0; i<6; ++i) assert(!scene_native_samples[i]);
    assert(scene_first_software[0].frame==1 && scene_first_software[1].frame==1);
    test_lightmap_cache();
    test_npot_cache();
    test_surface_revision();
    puts("PASS: benchmark sequencing, timing, lightmap payloads and NPOT A/B cache");
}
"""
out = root / "build/test-scene-bench"
out.mkdir(parents=True, exist_ok=True)
(out / "test.c").write_text(source)
cc = Path("C:/msys64/mingw64/bin/gcc.exe")
env = dict(os.environ, PATH=str(cc.parent) + os.pathsep + os.environ["PATH"])
subprocess.run([str(cc), "-std=gnu17", "-O2", str(out / "test.c"), "-o", str(out / "test.exe")], check=True, env=env)
subprocess.run([str(out / "test.exe")], check=True, env=env)
