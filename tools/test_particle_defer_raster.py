"""Actual particle simulation/raster/journal comparison, including failed capture."""
import argparse, os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function

ROOT=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sprites',action='store_true',help='verify the A232S widened gate')
args=parser.parse_args()
part=(ROOT/'source/r_part.c').read_text()
draw=(ROOT/'source/d_part.c').read_text()
main=(ROOT/'source/r_main.c').read_text()
gs=(ROOT/'source/ps2_gs.c').read_text()
code=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define PS2_GS_PARTICLE_DEFER_RASTER
#define PS2_GS_PARTICLE_DIRECT
#define PS2_GS_PARTICLE_DIRECT_FRAME_FIX
#define PS2_GS_EXCLUSIVE_OWNERSHIP
#define PARTICLE_Z_CLIP 8
typedef unsigned char byte;
typedef float vec3_t[3];
enum {pt_static,pt_fire,pt_explode,pt_explode2,pt_blob,pt_blob2,pt_grav,pt_slowgrav};
typedef struct particle_s {vec3_t org,vel;float color,die,ramp;int type;struct particle_s *next;} particle_t;
typedef struct {vec3_t org;float color;} particle_draw_snapshot_t;
static particle_draw_snapshot_t snapshots[64],*particle_draw_snapshots=snapshots;
static int particle_draw_count,r_numparticles=64,r_particle_capture_only,r_particle_software_only;
static particle_t pool[64],original[64],after[64],*active_particles,*free_particles;
static struct {float time,oldtime;int viewentity;} cl={10,9.9f,0};
typedef struct {int type;} model_t;
typedef struct {model_t *model;} entity_t;
enum {mod_alias,mod_sprite,mod_brush};
static entity_t cl_entities[1],entity,*cl_visedicts[1];
static int key_dest,key_game=1,cl_numvisedicts,mode;
static struct {int value;} r_drawentities;
static int PS2_GS_WorldDebugMode(void){return mode;}
static struct {float value;} sv_gravity={800};
static vec3_t vright={1,0,0},vup={0,1,0},vpn={0,0,1},r_pright,r_pup,r_ppn,r_origin;
static float xscaleshrink=1,yscaleshrink=1,xcenter=16,ycenter=16;
static int ramp1[8]={1,2,3,4,5,6,7,8},ramp2[8]={11,12,13,14,15,16,17,18},ramp3[8]={21,22,23,24,25,26,27,28};
static byte pixels[1024],saved_pixels[1024],mask[1024],saved_mask[1024],*d_viewbuffer=pixels;
static short depth[1024],saved_depth[1024],*d_pzbuffer=depth;
static int d_zwidth=32,screenwidth=32,d_scantable[32],d_vrectbottom_particle=21,d_vrectright_particle=25,d_vrecty=0,d_vrectx=0;
static int d_pix_shift=8,d_pix_min=1,d_pix_max=5,d_y_aspect_shift,r_dowarp,r_drawpolys;
static int attempts,failed,capture_failure;
#define VectorCopy(a,b) memcpy(b,a,sizeof(vec3_t))
#define VectorScale(a,s,b) do{for(int v=0;v<3;v++)(b)[v]=(a)[v]*(s);}while(0)
#define VectorSubtract(a,b,c) do{for(int v=0;v<3;v++)(c)[v]=(a)[v]-(b)[v];}while(0)
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
static void Sys_Error(const char *msg){puts(msg);abort();}
static void PS2_LazyForeground(int pixel){assert(pixel>=0 && pixel<1024);mask[pixel]=1;}
static void D_StartParticles(void){}
static void D_EndParticles(void){}
static int PS2_GS_ParticleCapture(int x,int y,int w,int h,float q,int color){
 assert(x>=0 && y>=0 && w>0 && h>0 && q>0 && color>=0 && color<=255);
 attempts++;if(capture_failure && attempts>=capture_failure){failed=1;return 0;}return 1;
}
'''
for src,sig in [(draw,'void D_DrawParticle (particle_t *pparticle)'),
                (part,'int R_ParticlesCanDefer(void)'),
                (part,'void R_BeginParticleDefer(int enabled)'),
                (part,'static void R_SaveParticleDraw(particle_t *particle)'),
                (part,'void R_ReplayDeferredParticles(void)'),
                (part,'void R_DrawParticles (void)'),
                (main,'static int R_AliasCanDeferFrame(void)')]:
    code+='\n'+function(src,sig)
code+=r'''
static void seed_buffers(int t){
 for(int i=0;i<1024;i++){pixels[i]=(i+t)%256;depth[i]=(i*43+t*17)%32768;mask[i]=0;}
}
int main(void){
 for(int i=0;i<32;i++)d_scantable[i]=i*32;
 for(int t=0;t<2048;t++){
  memset(pool,0,sizeof(pool));
  for(int i=0;i<64;i++){
   pool[i].org[0]=(i%9-4)*10;pool[i].org[1]=(i%11-5)*10;
   pool[i].org[2]=2+(i*13+t)%100;pool[i].color=(i+t)%256;
   pool[i].vel[0]=i;pool[i].vel[1]=-i;pool[i].vel[2]=2*i;
   pool[i].type=(i+t)%8;pool[i].ramp=(i%6)*0.5f;
   pool[i].die=(i+t)%7?20:9;pool[i].next=i<63?&pool[i+1]:NULL;
  }
  memcpy(original,pool,sizeof(pool));active_particles=pool;free_particles=NULL;
  d_y_aspect_shift=t&1;seed_buffers(t);
  R_BeginParticleDefer(0);r_particle_software_only=1;attempts=0;
  R_DrawParticles();assert(!attempts);
  memcpy(after,pool,sizeof(pool));memcpy(saved_pixels,pixels,sizeof(pixels));
  memcpy(saved_depth,depth,sizeof(depth));memcpy(saved_mask,mask,sizeof(mask));
  particle_t *expected_active=active_particles,*expected_free=free_particles;
  memcpy(pool,original,sizeof(pool));active_particles=pool;free_particles=NULL;
  seed_buffers(t);byte before_pixels[1024];short before_depth[1024];
  memcpy(before_pixels,pixels,sizeof(pixels));memcpy(before_depth,depth,sizeof(depth));
  attempts=failed=0;capture_failure=t%5;
  R_BeginParticleDefer(1);R_DrawParticles();r_particle_capture_only=0;
  assert(attempts>0 && (!capture_failure || failed));
  assert(!memcmp(pixels,before_pixels,sizeof(pixels)) && !memcmp(depth,before_depth,sizeof(depth)));
  assert(!memcmp(pool,after,sizeof(pool)) && active_particles==expected_active && free_particles==expected_free);
  int capture_attempts=attempts;
  R_ReplayDeferredParticles();
  assert(attempts==capture_attempts && !r_particle_capture_only && !r_particle_software_only && !particle_draw_count);
  assert(!memcmp(pool,after,sizeof(pool)) && active_particles==expected_active && free_particles==expected_free);
  assert(!memcmp(pixels,saved_pixels,sizeof(pixels)) && !memcmp(depth,saved_depth,sizeof(depth)) && !memcmp(mask,saved_mask,sizeof(mask)));
 }
 model_t alias={mod_alias},sprite={mod_sprite};
 for(int t=0;t<64;t++){
  key_dest=t&1;r_dowarp=(t>>1)&1;r_drawentities.value=(t>>2)&1;mode=(t>>3)&1;
  cl_numvisedicts=1;cl_visedicts[0]=&entity;entity.model=(t&16)?&sprite:&alias;
  particle_draw_snapshots=(t&32)?NULL:snapshots;
  assert(R_AliasCanDeferFrame()==(key_dest==1 && !r_dowarp && r_drawentities.value && !mode && !(t&48)));
  entity.model=NULL;assert(!R_AliasCanDeferFrame());
 }
 particle_draw_snapshots=NULL;assert(!R_ParticlesCanDefer());
 puts("PASS: 2048 actual particle passes plus 64 gate cases; identical simulation/removal and recovered colour/Z/masks, no capture-only writes or replay capture");
}
'''
if args.sprites:
    code=code.replace('#define PS2_GS_PARTICLE_DEFER_RASTER','#define PS2_GS_SPRITE_DEFER_RASTER\n#define PS2_GS_PARTICLE_DEFER_RASTER')
    code=code.replace('&& !(t&48)','&& !(t&32)')
out=ROOT/('build/test-particle-defer-sprites' if args.sprites else 'build/test-particle-defer-raster');out.mkdir(exist_ok=True)
(out/'test.c').write_text(code)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
render=function(main,'void R_RenderView_ (void)')
assert render.count('R_DrawParticles ();')==1
assert render.index('R_AliasResolveDeferredEntities(')<render.index('D_PS2_LazyResolve()')<render.index('r_viewmodel_software_only = 1;')<render.index('R_ReplayDeferredParticles();')
capture=function(gs,'int PS2_GS_ParticleCapture(')
assert 'alias_probe_frame_failed = 1;' in capture
present=function(gs,'void PS2_GS_FinishFrame(') if 'void PS2_GS_FinishFrame(' in gs else gs[gs.index('if (direct_scene && PS2_GS_WorldFrameColourReady())'):]
assert present.index('PS2_GS_ParticleDirectDraw();')<present.index('PS2_GS_AliasViewModelDirectDraw();')
print('PASS: single simulation pass, atomic particle failure and alias/world/weapon/particle recovery order')
