"""Replay DualShock packets through the production PS2 pad and movement code."""
import os
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
src = (root / "source/in_ps2.c").read_text()
sdk = (root / ".cache/ps2dev/ps2sdk/ee/include/libpad.h").read_text()
code = r'''
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <assert.h>
#include <stdbool.h>
typedef int qboolean;
#include "../../source/keys.h"
#define PS2_GS_WARP
#define PS2_SCENE_BENCH
enum {PITCH,YAW};
typedef struct {float forwardmove,sidemove;} usercmd_t;
typedef struct {char *name,*initial;int archive;float value;} cvar_t;
static cvar_t cl_forwardspeed={.value=200},cl_backspeed={.value=200},cl_movespeedkey={.value=2};
static struct {int state;} in_speed;
static struct {float viewangles[3],driftmove;int paused,intermission;} cl;
static struct {int demoplayback;} cls;
static double host_frametime;
static int ButtonDown,l3_test_mode_down,cheats,bench,connected=1;
static int down[256],presses[256];
keydest_t key_dest=key_game;
static void V_StopPitchDrift(void){}
static void IN_PS2EnableTestMode(void){++cheats;}
static void Cbuf_AddText(const char *s){++bench;}
void Key_Event(int key,int held){
 assert(held!=down[key]);down[key]=held;
 if(held) presses[key]++;
 if(key==K_ESCAPE&&held) key_dest=key_dest==key_game?key_menu:key_game;
}
''' + '\n'.join(line for line in sdk.splitlines() if line.startswith('#define PAD_')) + '\n'
code += sdk[sdk.index('struct padButtonStatus'):sdk.index('\n}',sdk.index('struct padButtonStatus'))+2]
code += r'''
;
static struct padButtonStatus packet;
static int padGetState(int p,int slot){return connected?PAD_STATE_STABLE:PAD_STATE_DISCONN;}
static int padRead(int p,int slot,struct padButtonStatus *out){*out=packet;return 1;}
''' + src[src.index("static struct padButtonStatus"):src.index("float   mouse_x")]
code += '\nstatic void input(unsigned mask){packet.btns=0xffff^mask;\n'
code += src[src.index("/* One sample for both buttons"):]
code += r'''
static usercmd_t run(unsigned buttons){
 usercmd_t cmd={0}; input(buttons);IN_Move(&cmd);return cmd;
}
static void center(void){packet.ljoy_h=packet.ljoy_v=packet.rjoy_h=packet.rjoy_v=127;}
int main(void){
 packet.mode=0x73;center();host_frametime=1./60;
 move_deadzone.value=14;look_deadzone.value=12;look_speed.value=5;
 for(int h=0;h<256;h++)for(int v=0;v<256;v++){
  stick_t s=ReadStick(h,v,14,0),t=ReadStick(255-h,255-v,14,0);
  assert(s.x*s.x+s.y*s.y<=1.00001f && s.x==-t.x && s.y==-t.y);
 }
 for(int i=118;i<=137;i++){
  packet.ljoy_h=packet.ljoy_v=packet.rjoy_h=packet.rjoy_v=i;
  usercmd_t cmd=run(0);
  assert(!cmd.sidemove&&!cmd.forwardmove&&!cl.viewangles[0]&&!cl.viewangles[1]);
 }
 center();packet.ljoy_h=191;packet.ljoy_v=64;
 usercmd_t cmd=run(0);assert(cmd.sidemove>50&&cmd.sidemove<140&&cmd.forwardmove==cmd.sidemove);
 assert(!cl.viewangles[0]&&!cl.viewangles[1]);
 packet.ljoy_h=255;packet.ljoy_v=0;in_speed.state=1;
 cmd=run(0);assert(fabsf(hypotf(cmd.forwardmove,cmd.sidemove)-320)<.01f);
 in_speed.state=0;
 for(int hz=15;hz<=60;hz*=2){
  center();packet.rjoy_h=255;host_frametime=1./hz;cl.viewangles[1]=0;
  for(int i=0;i<hz;i++){cmd=run(0);assert(!cmd.sidemove&&!cmd.forwardmove);}
  assert(fabsf(cl.viewangles[1]+240)<.001f);
 }
 center();
 for(int h=128;h<=255;h++){
  stick_t s=ReadStick(h,127,12,1),t=ReadStick(255-h,127,12,1);
  assert(s.x==-t.x && s.x>=ReadStick(h-1,127,12,1).x);
 }
 for(int hz=15;hz<=60;hz*=2){
  host_frametime=1./hz;
  for(int side=-1;side<=1;side+=2){
   packet.rjoy_h=side>0?144:111;cl.viewangles[1]=0;
   for(int i=0;i<hz;i++)run(0);
   float expected=ReadStick(packet.rjoy_h,127,12,1).x*240;
   assert(fabsf(cl.viewangles[1]+expected)<.001f&&expected*side>0);
  }
 }
 center();packet.rjoy_v=0;run(0);assert(cl.viewangles[0]<0);
 look_invert.value=1;for(int i=0;i<60;i++)run(0);assert(cl.viewangles[0]==80);
 look_invert.value=0;for(int i=0;i<60;i++)run(0);assert(cl.viewangles[0]==-70);
 center();packet.rjoy_h=255;packet.ljoy_v=0;
 cl.viewangles[1]=0;packet.mode=0x41;assert(!run(0).forwardmove&&!cl.viewangles[1]);
 packet.mode=0x79;cls.demoplayback=1;assert(!run(0).forwardmove&&!cl.viewangles[1]);
 cls.demoplayback=0;cl.paused=1;assert(!run(0).forwardmove&&!cl.viewangles[1]);cl.paused=0;
 assert(run(PAD_R1|PAD_CROSS|PAD_CIRCLE).forwardmove==200);
 run(PAD_R1|PAD_CIRCLE);assert(down[K_MOUSE1]&&down[K_SHIFT]&&!down[K_ENTER]);
 connected=0;assert(!run(0).forwardmove&&!down[K_MOUSE1]&&!down[K_SHIFT]);connected=1;
 run(PAD_L3);assert(!cheats);run(PAD_SELECT|PAD_L3);run(PAD_SELECT|PAD_L3);assert(cheats==1);
 run(0);run(PAD_SELECT|PAD_R3);run(PAD_SELECT|PAD_R3);assert(bench==1&&!down[K_TAB]);
 run(0);float yaw=cl.viewangles[1];
 run(PAD_START);run(PAD_START);run(0);
 assert(key_dest==key_menu&&!presses[K_UPARROW]&&yaw==cl.viewangles[1]);
 center();run(0);packet.ljoy_v=0;run(0);run(0);assert(presses[K_UPARROW]==1);
 center();run(0);assert(!down[K_UPARROW]);run(PAD_START);run(0);
 assert(key_dest==key_game&&presses[K_ESCAPE]==2);
 puts("PASS DualShock: 65536 positions, dead zones, diagonals, 15/30/60 Hz, pitch, menus, chords, disconnect");
}
'''
out = root / "build/test-ps2-pad"
out.mkdir(exist_ok=True, parents=True)
(out / "test.c").write_text(code)
cc = Path("C:/msys64/mingw64/bin/gcc.exe")
env = dict(os.environ, PATH=str(cc.parent)+os.pathsep+os.environ["PATH"])
subprocess.run([cc, "-std=c99", "-O2", out/"test.c", "-o", out/"test.exe"], env=env, check=True)
subprocess.run([out/"test.exe"], env=env, check=True)
