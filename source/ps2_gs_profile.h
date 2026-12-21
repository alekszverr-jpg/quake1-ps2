#ifndef PS2_GS_PROFILE_H
#define PS2_GS_PROFILE_H
#ifdef PS2_GS_PROFILE
enum { GP_BASE, GP_WORLD, GP_WATER_TILE, GP_WATER_UPLOAD, GP_WATER_DRAW,
GP_ENTITIES, GP_OVERLAYS, GP_VSYNC, GP_REST, GP_UPLOAD, GP_TOTAL,
#ifdef PS2_GS_SYNC_PROFILE
GP_PACKET_CACHE, GP_PACKET_SEND, GP_PACKET_WAIT,
GP_TEXTURE_CACHE, GP_TEXTURE_SEND, GP_TEXTURE_WAIT, GP_FINISH,
#endif
GP_BUCKETS };
enum { GP_DIRECT, GP_WATER, GP_SOFTWARE, GP_WARP, GP_HELD,
#ifdef PS2_GS_SYNC_PROFILE
GP_PACKETS, GP_TRANSFERS, GP_TRANSFER_QWORDS,
#endif
GP_COUNTS };
extern double ps2_gp_current[GP_BUCKETS], ps2_gp_seconds[GP_BUCKETS];
extern unsigned ps2_gp_flags[GP_COUNTS], ps2_gp_counts[GP_COUNTS];
extern float Sys_FloatTime(void);
void PS2_GPBegin(void);
void PS2_GPStage(int bucket);
void PS2_GPEnd(void);
#define GP_STAGE(b) PS2_GPStage(b)
#else
#define GP_STAGE(b) ((void)0)
#endif
#endif
