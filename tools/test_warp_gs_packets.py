"""Verify the production warp packets cover the view exactly once."""
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
gs = (root / "source/ps2_gs.c").read_text()
warp = gs[gs.index("static int gs_warp_enabled"):gs.index("\n#endif\n\nvoid put_image8")]
code = r'''
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../../source/ps2_gs.h"
#include "../../source/ps2_warp.h"
#define GS_PSM_8 19
#define GS_PSM_32 0
#define GS_WORLD_DEPTH_PSM 0
#define GS_ALIAS_TEXTURE_WIDTH 512
#define GS_REG_UV 3
#define GS_REG_XYZ2 5
#define GS_SET_UV(u,v) ((uint64)(u) | ((uint64)(v) << 16))
#define GS_SET_ZBUF GS_ZBUF
#define GS_SET_TEST(...) 0
#define GS_SET_TEXFLUSH(...) 0
#define GS_SET_TEXCLUT(...) 0
#define GS_SET_TEX0(...) 0
#define GS_SET_TEX1(...) 0
#define GS_SET_CLAMP(...) 0
#define GS_DMA_PACKET_ITEMS 160
DECLARE_GS_PACKET(gs_dma_buf, GS_DMA_PACKET_ITEMS);
static int indexed_presenter_ready=1, alias_texture_clut_ready=1, depth_buffer_ready=1;
static int warp_clut=0x2000;
static unsigned char alias_texture_upload_data[512*256], covered[176][640];
static int draw_buffer, frame_width=640, frame_psm, max_x=639, max_y=223;
static unsigned alias_texture, depth_buffer=0x80000, frame_buffer[2]={0x4000,0};
static int packets, sprites_seen, uploads, expect_local_copy;
static int expect_tint;
static void upload_image(unsigned dst, unsigned stride, unsigned fmt,
    unsigned w, unsigned h, void *data, unsigned bytes)
{
    assert(stride==512 && fmt==19 && w==320 && h==200 && bytes==64000);
    assert(data==alias_texture_upload_data);
    ++uploads;
}
static void check_packet(void)
{
    int loops = gs_dma_buf[0] & 0x7fff;
    assert(gs_dma_buf_dma_size * 2 == gs_dma_buf_cur);
    int packet = packets++;
    if (expect_tint) {
        assert(loops==7 && gs_dma_buf_dma_size==8);
        assert(gs_dma_buf[3]==alpha_1 && gs_dma_buf[2]==GS_ALPHA(0,1,0,1,0));
        assert(gs_dma_buf[4]==GS_PRIM(PRIM_SPRITE,0,0,0,1,0,0,0,0));
        assert(gs_dma_buf[6]==GS_RGBAQ(130,80,50,64,0));
        assert(gs_dma_buf[8]==0 && gs_dma_buf[10]==GS_XYZ2(640*16,176*16,0));
        assert(gs_dma_buf[12]==GS_PRIM(PRIM_SPRITE,0,1,0,0,0,1,0,0));
        assert(gs_dma_buf[14]==GS_RGBAQ(128,128,128,128,0));
        expect_tint=0;
        return;
    }
    if (expect_local_copy && packet == 0) {
        assert(loops == 4 && gs_dma_buf_dma_size == 5);
        assert(gs_dma_buf[3] == bitbltbuf);
        assert(gs_dma_buf[2] == GS_BITBLTBUF(0x4000 >> 6, 10, 0, 0x80000 >> 6, 5, 0));
        assert(gs_dma_buf[5] == trxpos && gs_dma_buf[4] == 0);
        assert(gs_dma_buf[7] == trxreg && gs_dma_buf[6] == GS_TRXREG(320,88));
        assert(gs_dma_buf[9] == trxdir && gs_dma_buf[8] == GS_TRXDIR(XDIR_GS_GS));
        return;
    }
    if (packet == expect_local_copy) {
        assert(loops == 12 && gs_dma_buf_dma_size == 13);
        return;
    }
    assert((gs_dma_buf[0] >> 58) == 17 && gs_dma_buf[1] == 0x5353);
    assert(loops > 0 && loops <= GS_DMA_PACKET_ITEMS/2);
    assert(gs_dma_buf_dma_size == 1 + 2 * loops);
    for (int i=0; i<loops; ++i) {
        const uint64 *vert = &gs_dma_buf[2 + i*4];
        int x0=(vert[1]&65535)/16, y0=((vert[1]>>16)&65535)/16;
        int x1=(vert[3]&65535)/16, y1=((vert[3]>>16)&65535)/16;
        assert(x0<x1 && x1<=640 && y0<y1 && y1<=176);
        assert((vert[0]&65535)<320*16 && (vert[2]&65535)<=320*16);
        assert((vert[0]>>16)<88*16 && (vert[2]>>16)<=88*16);
        for (int y=y0; y<y1; ++y)
            for (int x=x0; x<x1; ++x) assert(++covered[y][x]==1);
        ++sprites_seen;
    }
}
#undef SEND_GS_PACKET
#define SEND_GS_PACKET(name) check_packet()
''' + warp + r'''
int main(void)
{
    int sine[768];
    for (int i=0; i<768; ++i) sine[i] = (int)(3 + 3*sin(i*3.14159*2/128));
    PS2_GS_WarpBegin(0);
    assert(!PS2_GS_WarpBuffer() && !PS2_GS_WarpQueue(0,0,640,176,0,0,320,88,sine,6));
    PS2_GS_WarpBegin(1);
    assert(PS2_GS_WarpBuffer()==alias_texture_upload_data);
    assert(!PS2_GS_WarpQueue(0,0,640,176,0,0,321,88,sine,6));
    assert(PS2_GS_WarpQueue(0,0,640,176,0,0,320,88,sine+127,6));
    assert(gs_warp_pending);
    draw_warp_pass();
    assert(packets>2 && sprites_seen>160 && uploads==1);
    for (int y=0; y<176; ++y)
        for (int x=0; x<640; ++x) assert(covered[y][x]==1);
#ifdef PS2_GS_WARP_NATIVE
    PS2_GS_WarpBegin(1);
    assert(PS2_GS_WarpCanRenderScene());
    assert(PS2_GS_WarpQueue(0,0,640,176,0,0,320,88,sine+127,6));
    PS2_GS_WarpUseNativeScene();
    assert(PS2_GS_WarpNativeScene());
    memset(covered,0,sizeof(covered));
    expect_local_copy=1;
    packets=sprites_seen=0;
    draw_warp_pass();
    assert(packets>3 && sprites_seen>160 && uploads==1);
    int water[3]={130,80,50};
    PS2_GS_WarpTint(water,128);
    expect_tint=1;
    draw_warp_tint();
    assert(!expect_tint);
    PS2_GS_WarpBegin(1);
    assert(!gs_warp_tint);
    for (int y=0; y<176; ++y)
        for (int x=0; x<640; ++x) assert(covered[y][x]==1);
#endif
    PS2_GS_WarpBegin(0);
    assert(!gs_warp_pending);
    puts("PASS: warp packet sizes, upload, UV bounds, and complete single coverage");
}
'''
out = root / "build/test-warp-gs-packets"
out.mkdir(parents=True, exist_ok=True)
(out / "test.c").write_text(code)
cc = Path("C:/msys64/mingw64/bin/gcc.exe")
env = dict(os.environ, PATH=str(cc.parent) + os.pathsep + os.environ["PATH"])
for flags in ([], ["-DPS2_GS_WARP_NATIVE"]):
    subprocess.run([str(cc), "-std=c99", "-O2", *flags, str(out / "test.c"),
                    "-o", str(out / "test.exe")], env=env, check=True)
    subprocess.run([str(out / "test.exe")], env=env, check=True)
