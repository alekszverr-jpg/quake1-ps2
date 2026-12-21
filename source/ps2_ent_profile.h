#ifndef PS2_ENT_PROFILE_H
#define PS2_ENT_PROFILE_H
#ifdef PS2_ENT_PROFILE
enum { ENT_OTHER, ENT_ALIAS, ENT_RASTER, ENT_CAPTURE, ENT_MASK,
#ifdef PS2_ENT_PROFILE_DETAIL
ENT_VERTEX, ENT_TRIANGLES,
#endif
ENT_BUCKETS };
extern double ps2_ent_seconds[ENT_BUCKETS];
extern unsigned ps2_ent_samples;
void PS2_EntReset(void);
void PS2_EntStart(void);
void PS2_EntStop(void);
int PS2_EntEnter(int bucket);
void PS2_EntLeave(int previous);
#endif
#endif
