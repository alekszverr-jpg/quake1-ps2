#ifndef PS2_A305P_H
#define PS2_A305P_H
#ifdef PS2_A305P
enum {
    AP_GAME, AP_SETUP, AP_BSP, AP_BRUSH, AP_SCAN, AP_ENTITIES, AP_MODEL,
    AP_PARTICLES, AP_WARP, AP_ADMIT, AP_RESOLVE, AP_HUD, AP_BASE, AP_WORLD,
    AP_WATER, AP_MODELS, AP_OVERLAY, AP_FINISH, AP_TAIL,
    AP_CLIP, AP_PROJECT, AP_TEXTURE, AP_GEOM, AP_UPLOAD, AP_DMA, AP_CACHE,
    AP_DEPTH, AP_ALIAS, AP_LAZY, AP_DIRECT, AP_RECOVERY, AP_REASON, AP_FIRST,
    AP_SURFACE, AP_WATER_FAIL, AP_FACES, AP_DROPPED, AP_REJECTED, AP_ALIAS_FAIL,
#ifdef PS2_A307P
    AP_TREE, AP_FACE, AP_WARP_LIST, AP_REPLAY, AP_GRAD, AP_PREPROJECT,
    AP_BSP_PROJECT, AP_BATCH, AP_WATER_FACE, AP_SKY_FACE,
    AP_NODES, AP_LEAVES, AP_TESTED, AP_CALLS, AP_CULLED, AP_VERTICES,
    AP_WATER_CALLS, AP_SW_CALLS, AP_SW_FACE,
#endif
    AP_COUNT
};
extern unsigned *ap_row, ap_mark, ap_stage;
static inline unsigned AP_Now(void)
{
    unsigned ticks;
    __asm__ volatile("mfc0 %0, $9\n\tsync.p" : "=r"(ticks) : : "memory");
    return ticks;
}
static inline void AP_Stage(unsigned next)
{
    unsigned now = AP_Now();
    ap_row[ap_stage] += now - ap_mark;
    ap_mark = now;
    ap_stage = next;
}
#define AP_TIME(bucket, statement) do { unsigned ap_t = AP_Now(); statement; \
    ap_row[bucket] += AP_Now() - ap_t; } while (0)
#else
#define AP_Stage(next) ((void)0)
#endif
#endif
