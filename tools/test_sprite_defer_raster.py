"""Actual sprite clipping/projection/dispatch comparisons and GS policy checks."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function

ROOT=Path(__file__).resolve().parents[1]
sprite=(ROOT/'source/r_sprite.c').read_text()
gs=(ROOT/'source/ps2_gs.c').read_text()
main=(ROOT/'source/r_main.c').read_text()
code=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PS2_GS_SPRITE_DIRECT
#define PS2_GS_SPRITE_DEFER_RASTER
#define PS2_GS_EXCLUSIVE_OWNERSHIP
#define MAXWORKINGVERTS 64
#define NEAR_CLIP 0.01f
typedef float vec3_t[3];
typedef float vec5_t[5];
typedef struct {float u,v,s,t,zi;} emitpoint_t;
typedef struct {float x,y,s,t,inverse_z;} ps2_gs_sprite_vertex_t;
typedef struct {vec3_t normal;float dist;} clipplane_t;
typedef struct {float right,up,left,down;unsigned char pixels[512];} frame_t;
static frame_t frame={8,8,-8,-8,{0}};
static struct {vec3_t vpn,vright,vup;frame_t *pspriteframe;float nearzi;int nump;emitpoint_t *pverts;} r_spritedesc={{0,0,-1},{1,0,0},{0,1,0},&frame};
static int clip_current,sprite_width=16,sprite_height=16;
static vec5_t clip_verts[2][MAXWORKINGVERTS];
static clipplane_t view_clipplanes[4]={{{1,0,0},-10},{{-1,0,0},-10},{{0,1,0},-10},{{0,-1,0},-10}};
static vec3_t modelorg={0,0,1},r_entorigin={0,0,20},r_origin;
static float xscale=100,yscale=100,xcenter=320,ycenter=112;
static int r_dowarp,r_drawpolys,r_alias_capture_only,r_alias_software_only;
static int captures,writes,audits,visible,fail,gs_count,sw_count;
static ps2_gs_sprite_vertex_t captured[64];
static emitpoint_t raster[64];
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
#define VectorScale(a,s,b) do{for(int k=0;k<3;k++)(b)[k]=(a)[k]*(s);}while(0)
#define VectorSubtract(a,b,c) do{for(int k=0;k<3;k++)(c)[k]=(a)[k]-(b)[k];}while(0)
#define Q_memcpy memcpy
static void Sys_Error(const char *msg){puts(msg);abort();}
static void TransformVector(vec3_t a,vec3_t b){memcpy(b,a,sizeof(vec3_t));}
static int R_GSSpriteVisible(const emitpoint_t *v,int n){audits++;return visible;}
static int PS2_GS_SpriteCapture(const unsigned char *pixels,int w,int h,const ps2_gs_sprite_vertex_t *v,int n){
 assert(pixels==frame.pixels && w==sprite_width && h==sprite_height && n>=3);
 captures++;gs_count=n;memcpy(captured,v,n*sizeof(*v));return !fail;
}
static void D_DrawSprite(void){writes++;sw_count=r_spritedesc.nump;memcpy(raster,r_spritedesc.pverts,sw_count*sizeof(*raster));}
'''
code+='\n'+function(sprite,'int R_ClipSpriteFace (int nump, clipplane_t *pclipplane)')
code+='\n'+function(sprite,'void R_SetupAndDrawSprite ()')
code+=r'''
int main(void){
 for(int test=0;test<4096;test++){
  r_entorigin[0]=(test%41)-20;r_entorigin[1]=((test/41)%41)-20;
  r_entorigin[2]=test%7?20.0f:0.005f;
  frame.up=2+(test%11);frame.down=-frame.up;frame.right=3+test%13;frame.left=-frame.right;
  sprite_width=16+(test%8);sprite_height=16+((test/8)%8);
  modelorg[2]=test%19?1:-1;
  r_dowarp=0;r_drawpolys=1;r_alias_capture_only=r_alias_software_only=0;
  captures=writes=audits=0;fail=0;
  R_SetupAndDrawSprite();
  ps2_gs_sprite_vertex_t expected[64];int expected_count=captures?gs_count:0;
  memcpy(expected,captured,sizeof(expected));
  assert(!writes && !audits);
  /* Native: ignore CPU audit, capture failure still never writes software. */
  r_drawpolys=0;r_alias_capture_only=1;visible=0;fail=test&1;
  captures=writes=audits=0;
  R_SetupAndDrawSprite();
  assert(!writes && !audits && captures==(expected_count>0));
  if(expected_count)assert(gs_count==expected_count && !memcmp(expected,captured,gs_count*sizeof(*captured)));
  /* Recovery: full original sprite raster, no GS recapture or CPU probe. */
  r_alias_capture_only=0;r_alias_software_only=1;captures=writes=audits=0;
  R_SetupAndDrawSprite();
  assert(!captures && !audits && writes==(expected_count>0));
  if(expected_count){assert(sw_count==expected_count);for(int i=0;i<sw_count;i++){
   assert(raster[i].u==expected[i].x && raster[i].v==expected[i].y && raster[i].s==expected[i].s && raster[i].t==expected[i].t && raster[i].zi==expected[i].inverse_z);
  }}
  /* Ordinary/warp path must retain software ownership when not captured. */
  r_alias_software_only=0;r_dowarp=test&1;visible=0;captures=writes=audits=0;
  R_SetupAndDrawSprite();
  assert(!captures && writes==(expected_count>0));
 }
 puts("PASS: 4096 actual clipped/projected sprite cases, native geometry equality, failure deferral, complete software dispatch and no replay recapture");
}
'''
out=ROOT/'build/test-sprite-defer-raster';out.mkdir(exist_ok=True)
(out/'test.c').write_text(code)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
capture=function(gs,'int PS2_GS_SpriteCapture(')
assert 'alias_probe_frame_failed = 1;' in capture and '!alias_texture_ready' in capture
native=function(gs,'void PS2_GS_SpriteDirectDraw(void)')
assert 'GS_SET_TEST(1, 6, 0, 0, 0, 0, 1, 2)' in native
assert 'GS_SET_ZBUF(depth_buffer >> 11, GS_WORLD_DEPTH_PSM, 0)' in native
assert 'world_depth(q)' in native and 'vertex->s / texture_width * q' in native
assert 'i == 255 ? 0x00 : 0x80' in gs
resolve=function(main,'static void R_AliasResolveDeferredEntities(')
assert resolve.index('r_alias_software_only = 1')<resolve.index('R_DrawEntitiesOnList()')<resolve.index('r_alias_software_only = 0')
print('PASS: production atomic failure, unchanged alpha/Z/ST policies and full entity replay guard')
