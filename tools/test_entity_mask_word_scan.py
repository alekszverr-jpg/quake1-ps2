"""Compare production entity capture across moving/disappearing frame sequences."""
from pathlib import Path
import os
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
src = (ROOT/'source/vid_ps2.c').read_text()
prefix = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char byte;typedef uint32_t uint32;
#define CAP (640*224)
#define PS2_GS_ENTITY_OVERLAY_SPARSE
#define PS2_GS_ALIAS_WRITE_MASK
#define PS2_GS_SPRITE_OVERLAY_ATOMIC_FIX
static byte framebuffer[648*224],entity_overlay[CAP];
static struct {int width,height,rowbytes;byte *buffer;} vid;
static int entity_overlay_active,entity_overlay_previous_min,entity_overlay_previous_max;
static int entity_overlay_initialized,ps2_alias_write_bounds_active;
static int ps2_alias_write_min,ps2_alias_write_max,finalized;
static byte *ps2_alias_write_mask;
static void PS2_GS_SpriteFrameFinalize(int active) {finalized=active;}
typedef struct {
 byte pixels[CAP];int active,lo,hi,initialized,bounds,wlo,whi,finalized;
} state_t;
static state_t ref,opt;
static void load(const state_t *s) {
 memcpy(entity_overlay,s->pixels,CAP);entity_overlay_active=s->active;
 entity_overlay_previous_min=s->lo;entity_overlay_previous_max=s->hi;
 entity_overlay_initialized=s->initialized;ps2_alias_write_bounds_active=s->bounds;
 ps2_alias_write_min=s->wlo;ps2_alias_write_max=s->whi;finalized=s->finalized;
 ps2_alias_write_mask=NULL;
}
static void save(state_t *s) {
 memcpy(s->pixels,entity_overlay,CAP);s->active=entity_overlay_active;
 s->lo=entity_overlay_previous_min;s->hi=entity_overlay_previous_max;
 s->initialized=entity_overlay_initialized;s->bounds=ps2_alias_write_bounds_active;
 s->wlo=ps2_alias_write_min;s->whi=ps2_alias_write_max;s->finalized=finalized;
 assert(!ps2_alias_write_mask);
}
'''
begin = function(src,'void VID_PS2_EntityCaptureBegin(void)')
end = function(src,'void VID_PS2_EntityCaptureEnd(void)')
parts=[prefix,begin,'#undef PS2_ENTITY_MASK_WORD_SCAN',end.replace('VID_PS2_EntityCaptureEnd','Reference'),
       '#define PS2_ENTITY_MASK_WORD_SCAN',end.replace('VID_PS2_EntityCaptureEnd','Optimized')]
parts.append(r'''
static void mark(int offset) {
 assert(offset>=0 && offset<vid.width*vid.height);
 ps2_alias_write_mask[offset]=1;
 if(offset<ps2_alias_write_min) ps2_alias_write_min=offset;
 if(offset>ps2_alias_write_max) ps2_alias_write_max=offset;
}
static void run(int trial,int frame,int optimized,state_t *s) {
 int i,n=vid.width*vid.height;
 load(s);VID_PS2_EntityCaptureBegin();
 switch(frame%8) {
 case 0:break; /* disappearance */
 case 1:mark((trial+frame)%n);break;
 case 2:mark(0);mark(n-1);break; /* large empty union */
 case 3:for(i=0;i<n;i++) mark(i);break; /* dense markers */
 case 4:for(i=(trial+frame)%8;i<n;i+=17) mark(i);break; /* holes */
 case 5:for(i=0;i<7;i++) mark((n-1-i));break; /* short tail */
 case 6:for(i=0;i<33;i++) mark((trial*91+frame+i)%n);break;
 case 7:for(i=0;i<19;i++) mark((trial*101+frame*37+i*11)%n);break;
 }
 if(optimized) Optimized();else Reference();save(s);
}
int main(void) {
 int t,f,i,frames=0;
 vid.buffer=framebuffer;
 for(t=0;t<60;t++) {
  vid.width=t%3==0?640:t%3==1?320:37;
  vid.height=t%2?31:224;vid.rowbytes=vid.width+(t%2?8:0);
  memset(&ref,0,sizeof(ref));ref.hi=-1;
  memset(ref.pixels,73,CAP);memcpy(&opt,&ref,sizeof(ref));
  for(f=0;f<64;f++) {
   for(i=0;i<vid.rowbytes*vid.height;i++) framebuffer[i]=
       i%17==0?255:(byte)(i*31+t*7+f);
   run(t,f,0,&ref);run(t,f,1,&opt);
   assert(!memcmp(&ref,&opt,sizeof(ref)));
   frames++;
  }
 }
 printf("PASS: %d frame pairs, exact overlay/state/finalization, movement/disappearance, sparse/dense masks, row padding, edge alignment and palette 255\n",frames);
}
''')
out=ROOT/'build/test-entity-mask-word-scan'
out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2','-Wall',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
