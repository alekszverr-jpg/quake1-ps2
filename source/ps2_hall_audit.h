#ifndef PS2_HALL_AUDIT_H
#define PS2_HALL_AUDIT_H
#if (defined(PS2_SCENE_BENCH) && defined(PS2_DEMO1_BENCHMARK)) || defined(PS2_A305P)
enum {
    WATER_FAIL_UNSET, WATER_FAIL_NEAR, WATER_FAIL_MESH, WATER_FAIL_CLIP,
    WATER_FAIL_PROJECT, WATER_FAIL_STQ, WATER_FAIL_UV, WATER_FAIL_INPUT,
    WATER_FAIL_TEXTURE, WATER_FAIL_SURFACES, WATER_FAIL_SPANS, WATER_FAIL_SPAN_BOUNDS,
    WATER_FAIL_SPAN_Q, WATER_FAIL_COUNT
};
#ifdef PS2_A305P
#include "ps2_a305p.h"
#define ps2_demo_water_failure ap_row[AP_WATER_FAIL]
#else
extern unsigned ps2_demo_water_failure;
#endif
#define PS2_WATER_FAILURE(reason) do { \
    if (!ps2_demo_water_failure) ps2_demo_water_failure = (reason); \
} while (0)
#else
#define PS2_WATER_FAILURE(reason) ((void)0)
#endif
#ifdef PS2_START_HALL_AUDIT
typedef struct {
 int sky_triangles, skipped, sampled, gate, ready, reason, first, surface, mask;
 int dropped, rejected, depth_skipped;
#ifdef PS2_SCENE_BENCH
 int scene_reject;
 unsigned short entity_failure, entity_used, entity_limit;
 const char *entity_model;
#endif
#ifdef PS2_HALL_RESOURCE_AUDIT
 int resource, width, height, lightmaps, stage_texels;
#endif
} ps2_hall_audit_t;
extern ps2_hall_audit_t ps2_hall_audit;
#ifdef PS2_SCENE_BENCH
enum {
    ENTITY_FAIL_NONE, ENTITY_FAIL_SPRITE_INPUT, ENTITY_FAIL_SPRITE_MODELS,
    ENTITY_FAIL_SPRITE_VERTICES, ENTITY_FAIL_SPRITE_OVERLAY, ENTITY_FAIL_PARTICLE_INPUT,
    ENTITY_FAIL_PARTICLE_QUEUE, ENTITY_FAIL_ALIAS_SKIN, ENTITY_FAIL_ALIAS_MODELS,
    ENTITY_FAIL_ALIAS_TARGET, ENTITY_FAIL_ALIAS_TRIANGLES, ENTITY_FAIL_ALIAS_TEXTURE,
    ENTITY_FAIL_SPRITE_TEXTURE
};
#endif
extern int r_world_scan_status;
#ifdef PS2_HALL_RESOURCE_AUDIT
static const char *PS2_HallResourceName(int n)
{
 static const char *names[]={"NONE","CACHE","BASE/ATLAS","LM-SOURCE","LM-SIZE",
  "DYNAMIC","STAGE","REPLAY","RESIDENCY"};
 return n>=0&&n<9?names[n]:"INVALID";
}
#endif
static const char *PS2_HallFirstName(int n)
{
 static const char *names[] = {"NONE","BATCH","STAGE","SKY","BACKGROUND",
  "MESH","CLIP","PLANE","SURFACE","WATER","REPLAY","GENERIC"};
 return n >= 0 && n < 12 ? names[n] : "INVALID";
}
static const char *PS2_HallSurfaceName(int n)
{
 static const char *names[] = {"NONE","MESH","UV","NEAR","FRUSTUM",
  "NEAR-GUARD","DEPTH","XY","BATCH","SPANS","PROBE","OTHER"};
 return n >= 0 && n < 12 ? names[n] : "INVALID";
}
#endif
#endif
