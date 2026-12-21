"""Host regression for HUD composition and native underwater fallback."""
import os
from pathlib import Path
import subprocess
import sys

from test_viewmodel_full_capture import function

root = Path(__file__).resolve().parents[1]
screen = (root / "source/screen.c").read_text()
setup = (root / "source/r_misc.c").read_text()
renderer = (root / "source/r_main.c").read_text()
pad = (root / "source/in_ps2.c").read_text()

code = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../source/ps2_warp.h"
#define PS2_GS_WARP_NATIVE
#define PS2_NATIVE_BRUSH_POLYGONS
#define PAD_START 8
#define PAD_TRIANGLE 16
#define K_ESCAPE 27
enum { false, true, key_game, key_menu, GAME_DEATHMATCH };
typedef int qboolean;
typedef unsigned char byte;
static byte pixels[224][648];
static struct {int width,height,rowbytes; byte *buffer;} vid={640,224,648,&pixels[0][0]};
#define CSHIFT_CONTENTS 0
static struct {int gametype; struct {int percent;} cshifts[1];} cl;
static struct {int contents;} leaf, *r_viewleaf=&leaf;
static void V_SetContentsColor(int contents){
    cl.cshifts[CSHIFT_CONTENTS].percent=contents==-3 ? 128 : 0;
}
static int key_dest=key_game, sb_lines=48, ButtonDown, redraws, presses;
static int r_dowarp, r_native_warp_view, r_native_warp_water_visible, gs_ready=1;
static int r_world_native_attempt, r_world_scan_status, alias_ready=1, retries;
static int resets, forces, setups, lazy, depth;
static float vpn[3];
static struct {struct {int x,y,width,height;} vrect;} r_refdef={{0,0,320,88}};
static int PS2_GS_WarpCanRenderScene(void){return gs_ready;}
static int R_AliasCanDeferFrame(void){return alias_ready;}
static void PS2_GS_WorldFrameForceSoftware(void){++forces;}
static void PS2_GS_TextureCacheBeginFrame(void){++resets;}
static void D_SetupFrame(void){++setups; assert(r_dowarp && !r_native_warp_view);}
static void D_PS2_LazyBegin(void){++lazy;}
static void D_PS2_DepthBegin(int arg){assert(arg==0); ++depth;}
static void Sbar_Changed(void){++redraws;}
static void Key_Event(int key,int down)
{
    assert(key==K_ESCAPE);
    if (down) {
        ++presses;
        key_dest=key_dest==key_game ? key_menu : key_game;
    }
}
'''


def block(source, start, end):
    offset = source.index(start)
    return source[offset:source.index(end, offset)]


code += function(screen, "static void SCR_ExpandMenuHud(void)")
code += "\nstatic int hud_needs_expansion(void) {\n"
code += "static qboolean hud_menu_previous; qboolean hud_menu;\n"
code += block(screen, "\thud_menu = key_dest", "\n#endif")
code += "\nreturn hud_menu;\n}\n"
code += "\nstatic void send_pad(int buttons) { ButtonDown=buttons;\n"
code += block(pad, "{\n    static qboolean menu_key_down;", "\n#endif")
code += "\n}\n"
code += "\nstatic void select_warp(void) {\n"
code += block(setup, "\tr_native_warp_water_visible = false;", "\n#endif")
code += "\n}\n"
code += "\nstatic void try_scene(void) {\n"
start = renderer.index("\tif (r_world_native_attempt && (!R_AliasCanDeferFrame()")
end = renderer.index("\n\t#endif", renderer.index("goto ps2_world_restart;", start))
code += renderer[start:end] + "\nreturn;\nps2_world_restart: ++retries;\n}\n"
code += r'''
#define SURF_DRAWTURB 16
typedef struct { int flags; } msurface_t;
typedef struct { int key; } mleaf_t;
static int r_currentkey, captures, draws, visible;
static int D_WarpWaterVisible(msurface_t *face) { return visible; }
static void D_PS2_CaptureWorldFace(msurface_t *face) {
    assert(!(face->flags & SURF_DRAWTURB));
    ++captures;
}
static void R_RenderFace(msurface_t *face, int flags) {
    assert(flags == draws);
    if (++draws != 2) ++r_currentkey; /* second face clipped */
}
'''
bsp = (root / "source/r_bsp.c").read_text()
code += block(bsp, "static struct { void *item; int key, flags; } warp_list", "\n#endif")
code += r'''
int main(void)
{
    msurface_t wall={0}, water={SURF_DRAWTURB};
    mleaf_t leaf_event={0};
    warp_valid=1;
    R_WarpRecord(&wall,0);
    R_WarpRecord(&water,1);
    r_currentkey=2;
    R_WarpRecord(&leaf_event,-1);
    R_WarpRecord(&wall,2);
    warp_end=4;
    R_WarpListCapture();
    assert(captures==2 && !r_native_warp_water_visible);
    R_WarpReplay();
    assert(draws==3 && leaf_event.key==3 && r_currentkey==6 && !warp_valid);
    R_WarpListReset();
    visible=warp_valid=1;
    R_WarpRecord(&water,0);
    assert(r_native_warp_water_visible);
    r_native_warp_water_visible=0;
    for (int i=0;i<2048;++i) R_WarpRecord(&wall,0);
    R_WarpListCapture();
    assert(!warp_valid && r_native_warp_water_visible && captures==2);
    R_WarpListReset();
    assert(!warp_count && !warp_valid);
    puts("PASS: warp face order, clipped keys, water rejection and overflow");
    memset(pixels,213,sizeof(pixels));
    for (int game=0; game<2; ++game) {
        cl.gametype=game ? GAME_DEATHMATCH : 0;
        int source_x=game ? 0 : 160;
        for (int y=176; y<224; ++y)
            for (int x=0; x<320; ++x) pixels[y][source_x+x]=1+x%254;
        int previous=redraws;
        assert(!hud_needs_expansion() && redraws==previous);
        send_pad(PAD_START);
        send_pad(PAD_START); /* Held Start generates one press. */
        assert(key_dest==key_menu && hud_needs_expansion());
        SCR_ExpandMenuHud();
        for (int y=176; y<224; ++y) {
            for (int x=0; x<640; ++x) assert(pixels[y][x]==1+(x/2)%254);
            for (int x=640; x<648; ++x) assert(pixels[y][x]==213);
        }
        assert(pixels[175][639]==213);
        assert(hud_needs_expansion() && redraws==previous+2);
        send_pad(0);
        send_pad(PAD_START);
        send_pad(0);
        assert(key_dest==key_game && !hud_needs_expansion() && redraws==previous+3);
        assert(!hud_needs_expansion() && redraws==previous+3);
    }
    assert(presses==4);
    vpn[2]=1;
    r_dowarp=r_native_warp_water_visible=1;
    select_warp();
    assert(r_dowarp && !r_native_warp_view && !r_native_warp_water_visible);
    vpn[2]=0;
    gs_ready=0;
    select_warp();
    assert(r_dowarp && !r_native_warp_view);
    gs_ready=1;
    leaf.contents=-3;
    vpn[2]=-0.6f;
    select_warp();
    assert(!r_dowarp && r_native_warp_view && cl.cshifts[0].percent==128);
    r_dowarp=1;
    leaf.contents=0;
    select_warp();
    assert(!r_dowarp && r_native_warp_view);
    r_world_native_attempt=r_native_warp_water_visible=1;
    try_scene();
    assert(retries==1 && forces==1 && setups==1 && resets==1 && lazy==1 && depth==1);
    assert(r_world_scan_status==2 && !r_native_warp_view && r_dowarp);
    select_warp();
    assert(!r_dowarp && r_native_warp_view && !r_native_warp_water_visible);
    r_world_native_attempt=1;
    try_scene();
    assert(retries==1 && r_native_warp_view && !r_dowarp);
    puts("PASS: held Start, full-width HUD pixels, HUD redraw on close, underwater fallback");
}
'''

out = root / "build/test-underwater-menu"
out.mkdir(parents=True, exist_ok=True)
(out / "test.c").write_text(code)
cc = Path("C:/msys64/mingw64/bin/gcc.exe")
env = dict(os.environ, PATH=str(cc.parent) + os.pathsep + os.environ["PATH"])
subprocess.run([str(cc), "-std=c99", "-O2", str(out / "test.c"), "-o", str(out / "test.exe")],
               env=env, check=True)
subprocess.run([str(out / "test.exe")], env=env, check=True)
if "--suite" in sys.argv[1:]:
    for name in ("test_ps2_pad.py", "test_water_near_fallback.py", "test_warp_gs_packets.py",
                 "test_turbulent_spans.py", "test_benchmark_presentation.py"):
        subprocess.run([sys.executable, str(root / "tools" / name)], check=True)
