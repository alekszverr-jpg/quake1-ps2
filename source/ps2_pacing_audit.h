#ifndef PS2_PACING_AUDIT_H
#define PS2_PACING_AUDIT_H
#ifdef PS2_PACING_AUDIT
typedef struct {
 double frame_ms, work_ms, wait_ms, gap_ms, ee_ms, gs_ms;
 double filter_input_ms, input_ms, sim_ms;
 unsigned rejected, accepted, vsync, finish_waits, valid;
} ps2_pacing_audit_t;
extern float Sys_FloatTime(void);
extern ps2_pacing_audit_t ps2_pacing_current;
void PS2_PacingAccepted(double now, double input, double simulation);
void PS2_PacingWait(double elapsed, int uncapped);
void PS2_PacingFinish(double now, double video_start, double gs_start);
const ps2_pacing_audit_t *PS2_PacingGet(void);
#ifdef PS2_PACING_AUDIT_IMPLEMENTATION
#include <string.h>
ps2_pacing_audit_t ps2_pacing_current;
static ps2_pacing_audit_t ps2_pacing_last;
static double ps2_pacing_start, ps2_pacing_end;
static int ps2_pacing_have_end;
void PS2_PacingAccepted(double now, double input, double simulation)
{
 ps2_pacing_start = now;
 ps2_pacing_current.accepted++;
 ps2_pacing_current.input_ms = input * 1000.0;
 ps2_pacing_current.sim_ms = simulation * 1000.0;
}
void PS2_PacingWait(double elapsed, int uncapped)
{
 ps2_pacing_current.wait_ms += elapsed * 1000.0;
 if (uncapped) ps2_pacing_current.finish_waits++; else ps2_pacing_current.vsync++;
}
void PS2_PacingFinish(double now, double video_start, double gs_start)
{
 ps2_pacing_current.frame_ms = (now - ps2_pacing_end) * 1000.0;
 ps2_pacing_current.gap_ms = (ps2_pacing_start - ps2_pacing_end) * 1000.0;
 ps2_pacing_current.work_ms = (now - ps2_pacing_start) * 1000.0 - ps2_pacing_current.wait_ms;
 ps2_pacing_current.ee_ms = (video_start - ps2_pacing_start) * 1000.0;
 ps2_pacing_current.gs_ms = (now - gs_start) * 1000.0 - ps2_pacing_current.wait_ms;
 ps2_pacing_current.valid = ps2_pacing_have_end && ps2_pacing_current.accepted == 1 &&
  ps2_pacing_current.vsync + ps2_pacing_current.finish_waits == 1 &&
  ps2_pacing_current.gap_ms >= 0 && ps2_pacing_current.work_ms >= 0 &&
  ps2_pacing_current.ee_ms >= 0 && ps2_pacing_current.gs_ms >= 0;
 ps2_pacing_last = ps2_pacing_current;
 memset(&ps2_pacing_current, 0, sizeof(ps2_pacing_current));
 ps2_pacing_end = now; ps2_pacing_have_end = 1;
}
const ps2_pacing_audit_t *PS2_PacingGet(void) { return &ps2_pacing_last; }
#endif
#endif
#endif
