#ifndef PS2_SCENE_BENCH_H
#define PS2_SCENE_BENCH_H

int PS2_SceneBenchActive(void);
int PS2_SceneBenchWorldOnly(void);
int PS2_SceneBenchSkipLightmaps(void);
int PS2_SceneBenchUseLightmapCache(void);
void PS2_SceneBenchCacheSample(int hit);
void PS2_SceneLightmapCacheReset(void);
void PS2_SceneTextureCacheReset(void);
int PS2_SceneBenchUseTextureCache(void);
#ifdef PS2_DEMO1_BENCHMARK
#define PS2_BENCHMARK_STRINGIFY_(n) #n
#define PS2_BENCHMARK_STRINGIFY(n) PS2_BENCHMARK_STRINGIFY_(n)
#ifndef PS2_BENCHMARK_DEMO
#define PS2_BENCHMARK_DEMO 1
#endif
#define PS2_BENCHMARK_DEMO_NUMBER PS2_BENCHMARK_STRINGIFY(PS2_BENCHMARK_DEMO)
#define PS2_BENCHMARK_COMMAND "timedemo demo" PS2_BENCHMARK_DEMO_NUMBER "\n"
int CL_PS2_DemoNpotEnabled(void);
enum { DEMO_NPOT_NATIVE, DEMO_NPOT_SOFTWARE, DEMO_NPOT_HELD,
    DEMO_NPOT_HIT, DEMO_NPOT_CHANGED, DEMO_NPOT_FULL, DEMO_NPOT_EVENTS };
void CL_PS2_DemoNpotCount(int event);
void CL_PS2_DemoFrameBegin(void);
void CL_PS2_DemoFrameEnd(void);
#ifdef PS2_DEMO_WARP_PROFILE
enum { DEMO_WARP_VIEW, DEMO_WARP_EFFECT, DEMO_WARP_PRESENT, DEMO_WARP_PHASES };
float CL_PS2_DemoWarpStart(void);
void CL_PS2_DemoWarpEnd(int phase, float start);
#ifdef PS2_DEMO_WARP_GS_AB
int CL_PS2_DemoWarpGS(void);
void CL_PS2_DemoWarpPresentedGS(void);
#endif
#endif
extern float ps2_demo_world_recovery;
#ifdef PS2_WATER_QUEUE_AB
enum { DEMO_WATER_BASE_LIMIT = PS2_WATER_QUEUE_AB, DEMO_WATER_HIGH_LIMIT = 192 };
int CL_PS2_DemoWaterLimit(void);
extern unsigned ps2_demo_water_peak;
#endif
#endif
void PS2_SceneBrushTextureRevision(unsigned revision);
int PS2_SceneBenchAuditNpot(void);
int PS2_SceneTextureCached(const void *key, int brush, int width, int height);
void PS2_SceneBenchNpotSample(const void *key, int brush, int width, int height,
    unsigned bytes, unsigned ticks, int outcome);
enum { SCENE_NPOT_BUILD, SCENE_NPOT_HIT, SCENE_NPOT_REJECT };
void PS2_SceneTextureCacheStats(unsigned *used, unsigned *capacity,
    unsigned *entries, unsigned *entry_limit);
int PS2_SceneBenchFrame(void);
void PS2_SceneBenchPresent(int native);
int PS2_SceneBenchDraw(void);

enum { SCENE_PREP, SCENE_SUBMIT, SCENE_FINISH, SCENE_PHASE_COUNT };
float PS2_SceneBenchPhaseStart(void);
void PS2_SceneBenchPhaseEnd(int phase, float start);

enum {
    SCENE_PREP_TOTAL, SCENE_BSP, SCENE_CAPTURE, SCENE_CLIP,
    SCENE_PROJECT, SCENE_BRUSH, SCENE_ADMIT, SCENE_LM_BUILD, SCENE_LM_COPY,
    SCENE_PREP_COUNT
};
/* Diagnostic metadata only. Compare the same staging position across frames. */
void PS2_SceneBenchLightmap(const void *surface, const void *samples,
    unsigned width, unsigned height, int ambient, int dynamic, int fullbright,
    const unsigned char styles[4], const int scales[4]);
extern int ps2_scene_prep_active;
extern unsigned ps2_scene_prep_ticks[SCENE_PREP_COUNT];

enum {
    SCENE_SUBMIT_TOTAL, SCENE_SUBMIT_GEOM, SCENE_SUBMIT_STATE,
    SCENE_SUBMIT_PLAN, SCENE_SUBMIT_FILL, SCENE_SUBMIT_TEXTURE,
    SCENE_SUBMIT_CACHE, SCENE_SUBMIT_SEND, SCENE_SUBMIT_WAIT,
    SCENE_SUBMIT_COUNT
};
extern int ps2_scene_submit_active;
extern unsigned ps2_scene_submit_ticks[SCENE_SUBMIT_COUNT];
extern unsigned ps2_scene_submit_packets[2];
int PS2_SceneBenchProfileSubmit(void);

enum {
    SCENE_TEX_LOOKUP, SCENE_TEX_RESAMPLE_MISS, SCENE_TEX_RESAMPLE_REFRESH,
    SCENE_TEX_CHAIN, SCENE_TEX_TIMINGS
};
enum {
    SCENE_TEX_HIT, SCENE_TEX_MISS, SCENE_TEX_REFRESH,
    SCENE_TEX_NPOT_MISS, SCENE_TEX_NPOT_REFRESH, SCENE_TEX_REUSED,
    SCENE_TEX_BRUSH_BUILD, SCENE_TEX_BRUSH_REUSED, SCENE_TEX_BRUSH_CHANGED,
    SCENE_TEX_POOL_BYTES_REJECT, SCENE_TEX_POOL_SLOTS_REJECT,
    SCENE_TEX_EVENTS
};
extern unsigned ps2_scene_tex_ticks[SCENE_TEX_TIMINGS];
extern unsigned ps2_scene_tex_events[SCENE_TEX_EVENTS];

/* Use the EE Count register without resetting it. Unsigned subtraction
 * handles wrap, and parent wall time sets the scale for each frame. */
#ifdef _EE
static inline unsigned PS2_SceneBenchReadCount(void)
{
    unsigned count;
    __asm__ volatile("mfc0 %0, $9\n\tsync.p" : "=r"(count) : : "memory");
    return count;
}
#else
unsigned PS2_SceneBenchReadCount(void);
#endif

static inline unsigned PS2_ScenePrepStart(void)
{
    return ps2_scene_prep_active ? PS2_SceneBenchReadCount() : 0;
}

static inline void PS2_ScenePrepEnd(int phase, unsigned start)
{
    if (ps2_scene_prep_active)
        ps2_scene_prep_ticks[phase] += PS2_SceneBenchReadCount() - start;
}

typedef struct {
    unsigned tick, io;
} ps2_scene_submit_scope_t;

static inline unsigned PS2_SceneSubmitIO(void)
{
    return ps2_scene_submit_ticks[SCENE_SUBMIT_CACHE] +
        ps2_scene_submit_ticks[SCENE_SUBMIT_SEND] + ps2_scene_submit_ticks[SCENE_SUBMIT_WAIT];
}

static inline ps2_scene_submit_scope_t PS2_SceneSubmitStart(void)
{
    if (!ps2_scene_submit_active) return (ps2_scene_submit_scope_t){0, 0};
    return (ps2_scene_submit_scope_t){PS2_SceneBenchReadCount(), PS2_SceneSubmitIO()};
}

static inline void PS2_SceneSubmitEnd(int phase, ps2_scene_submit_scope_t start)
{
    if (!ps2_scene_submit_active) return;
    unsigned ticks = PS2_SceneBenchReadCount() - start.tick;
    unsigned io = PS2_SceneSubmitIO() - start.io;
    ps2_scene_submit_ticks[phase] += ticks - io;
}

#endif
