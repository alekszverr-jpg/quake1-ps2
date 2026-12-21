#ifndef PS2_WARP_H
#define PS2_WARP_H

enum { GS_WARP_WIDTH = 320, GS_WARP_HEIGHT = 200 };
void PS2_GS_WarpBegin(int enabled);
unsigned char *PS2_GS_WarpBuffer(void);
int PS2_GS_WarpQueued(void);
void PS2_GS_WarpPalette(const unsigned char *pal);
#ifdef PS2_GS_WARP_NATIVE
int PS2_GS_WarpCanRenderScene(void);
void PS2_GS_WarpUseNativeScene(void);
int PS2_GS_WarpNativeScene(void);
void PS2_GS_WarpTint(const int rgb[3], int percent);
void D_FinishNativeWarp(int native);
#endif
int PS2_GS_WarpQueue(int x, int y, int w, int h, int sx, int sy, int sw, int sh,
    const int *sine, int amplitude);

#endif
