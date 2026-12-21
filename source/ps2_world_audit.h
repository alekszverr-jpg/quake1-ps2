#ifndef PS2_WORLD_AUDIT_H
#define PS2_WORLD_AUDIT_H
#ifdef PS2_WORLD_STAGE_AUDIT
enum { WA_WALK,WA_CAPTURE,WA_CLIP,WA_PROJECT,WA_QUEUE,WA_PREFLIGHT,
 WA_LIGHT,WA_SKY,WA_RESIDENCY,WA_WORLD,WA_COVER,WA_GEOMETRY,WA_MATERIAL,
 WA_PACKET,WA_UPLOAD,WA_SEND,WA_WAIT,WA_PRESENT,WA_BUCKETS };
typedef struct { double ms[WA_BUCKETS]; unsigned calls[WA_BUCKETS],errors; } ps2_world_audit_t;
void PS2_WABegin(int bucket);
void PS2_WAEnd(void);
void PS2_WAFinishFrame(void);
const ps2_world_audit_t *PS2_WAGet(void);
#ifdef PS2_WORLD_AUDIT_IMPLEMENTATION
extern float Sys_FloatTime(void);
static ps2_world_audit_t wa_current,wa_last;
static int wa_stack[16],wa_depth,wa_overflow;
static double wa_mark;
static void wa_elapsed(double now) {
 if(wa_depth && now>=wa_mark) wa_current.ms[wa_stack[wa_depth-1]]+=(now-wa_mark)*1000.0;
 wa_mark=now;
}
void PS2_WABegin(int bucket) {
 double now=Sys_FloatTime();
 if(wa_depth==16 || wa_overflow || bucket<0 || bucket>=WA_BUCKETS) {
  wa_overflow++;wa_current.errors++;return;
 }
 wa_elapsed(now);wa_stack[wa_depth++]=bucket;wa_current.calls[bucket]++;
}
void PS2_WAEnd(void) {
 double now=Sys_FloatTime();
 if(wa_overflow) {wa_overflow--;return;}
 if(!wa_depth) {wa_current.errors++;return;}
 wa_elapsed(now);wa_depth--;
}
void PS2_WAFinishFrame(void) {
 if(wa_depth || wa_overflow) wa_current.errors++;
 wa_last=wa_current;memset(&wa_current,0,sizeof(wa_current));
 wa_depth=wa_overflow=0;
}
const ps2_world_audit_t *PS2_WAGet(void) {return &wa_last;}
#endif
#endif
#endif
