#ifndef PS2_PAGE_AUDIT_H
#define PS2_PAGE_AUDIT_H
#ifdef PS2_GS_PAGE_AUDIT
#include <string.h>
enum { PA_WORLD, PA_PLAN, PA_FILL, PA_PAGE_BUILD, PA_PAGE_CACHE, PA_PAGE_DMA,
    PA_OTHER_UPLOAD, PA_PACKET_CACHE, PA_PACKET_DMA, PA_VSYNC, PA_STATE_CACHE, PA_STATE_SEND, PA_STATE_WAIT,
    PA_GEOMETRY, PA_BASE_MATERIAL, PA_LIGHT_MATERIAL, PA_TEXTURE_PREP, PA_GROUP,
    PA_RESAMPLE, PA_EMPTY, PA_PROBE, PA_BUCKETS };
enum { PC_TOUCH, PC_HIT, PC_MISS, PC_REFRESH, PC_INVALID, PC_EVICT,
    PC_POT, PC_INPUT_BYTES, PC_OUTPUT_BYTES, PC_BASE_UPLOAD, PC_BUCKETS };
typedef struct { double ms[PA_BUCKETS]; unsigned calls[PA_BUCKETS], errors;
    unsigned cache[PC_BUCKETS]; } ps2_page_audit_t;
extern int ps2_pa_world_active, ps2_pa_page_transfer;
extern float Sys_FloatTime(void);
double PS2_PANow(void);
double PS2_PAMark(int bucket, double started);
double PS2_PAChildTime(void);
void PS2_PAEndGeometry(double started, double children_before);
double PS2_PAWorkChildren(void);
void PS2_PAEndScope(int bucket, double started, double children_before);
void PS2_PAProbe(void);
void PS2_PACacheCount(int counter, unsigned value);
void PS2_PAFinishFrame(void);
const ps2_page_audit_t *PS2_PAGet(void);
#ifdef PS2_PAGE_AUDIT_IMPLEMENTATION
static ps2_page_audit_t ps2_pa_current, ps2_pa_last;
int ps2_pa_world_active, ps2_pa_page_transfer;
double PS2_PANow(void) { return Sys_FloatTime(); }
double PS2_PAMark(int bucket, double started)
{
    double ended = PS2_PANow();
    if (bucket < 0 || bucket >= PA_BUCKETS || ended < started) ps2_pa_current.errors++;
    else {
        ps2_pa_current.ms[bucket] += (ended - started) * 1000.0;
        ps2_pa_current.calls[bucket]++;
    }
    return ended;
}
double PS2_PAChildTime(void)
{
    return ps2_pa_current.ms[PA_PACKET_CACHE] + ps2_pa_current.ms[PA_PACKET_DMA] +
        ps2_pa_current.ms[PA_STATE_CACHE] + ps2_pa_current.ms[PA_STATE_SEND] +
        ps2_pa_current.ms[PA_STATE_WAIT];
}
void PS2_PAEndGeometry(double started, double children_before)
{
    double ended = PS2_PANow();
    double elapsed = (ended - started) * 1000.0 - (PS2_PAChildTime() - children_before);
    if (ended < started || elapsed < -0.001) ps2_pa_current.errors++;
    else {
        ps2_pa_current.ms[PA_GEOMETRY] += elapsed > 0.0 ? elapsed : 0.0;
        ps2_pa_current.calls[PA_GEOMETRY]++;
    }
}
#if defined(PS2_GS_WORLD_MATERIAL_AUDIT) || defined(PS2_GS_CACHE_PREP_AUDIT)
double PS2_PAWorkChildren(void)
{
    return PS2_PAChildTime() + ps2_pa_current.ms[PA_GEOMETRY] +
        ps2_pa_current.ms[PA_PLAN] + ps2_pa_current.ms[PA_FILL] +
        ps2_pa_current.ms[PA_PAGE_BUILD] + ps2_pa_current.ms[PA_PAGE_CACHE] +
        ps2_pa_current.ms[PA_PAGE_DMA] + ps2_pa_current.ms[PA_OTHER_UPLOAD] +
        ps2_pa_current.ms[PA_BASE_MATERIAL] + ps2_pa_current.ms[PA_LIGHT_MATERIAL] +
        ps2_pa_current.ms[PA_TEXTURE_PREP] + ps2_pa_current.ms[PA_GROUP] + ps2_pa_current.ms[PA_RESAMPLE];
}
void PS2_PAEndScope(int bucket, double started, double children_before)
{
    double ended = PS2_PANow();
    double elapsed = (ended - started) * 1000.0 - (PS2_PAWorkChildren() - children_before);
    if (bucket < PA_BASE_MATERIAL || bucket > PA_EMPTY || ended < started || elapsed < -0.001)
        ps2_pa_current.errors++;
    else {
        ps2_pa_current.ms[bucket] += elapsed > 0.0 ? elapsed : 0.0;
        ps2_pa_current.calls[bucket]++;
    }
}
void PS2_PAProbe(void)
{
    int i;
    double probe_started = PS2_PANow();
    /* Outside WORLD; measure a complete empty scope, not an estimated correction. */
    for (i = 0; i < 64; ++i) {
        double children = PS2_PAWorkChildren();
        double started = PS2_PANow();
        PS2_PAEndScope(PA_EMPTY, started, children);
    }
    PS2_PAMark(PA_PROBE, probe_started);
}
#endif
#ifdef PS2_GS_CACHE_PREP_AUDIT
void PS2_PACacheCount(int counter, unsigned value)
{
    if (!ps2_pa_world_active) return;
    if (counter < 0 || counter >= PC_BUCKETS) ps2_pa_current.errors++;
    else ps2_pa_current.cache[counter] += value;
}
#endif
void PS2_PAFinishFrame(void)
{
    if (ps2_pa_world_active || ps2_pa_page_transfer) ps2_pa_current.errors++;
    ps2_pa_last = ps2_pa_current;
    memset(&ps2_pa_current, 0, sizeof(ps2_pa_current));
    ps2_pa_world_active = ps2_pa_page_transfer = 0;
}
const ps2_page_audit_t *PS2_PAGet(void) { return &ps2_pa_last; }
#endif
#endif
#endif
