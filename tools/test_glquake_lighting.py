"""Execute production lightmap builder against GLQuake 8.8 reference math."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
code = function((ROOT / 'source/ps2_gs.c').read_text(), 'static void build_lightmap_probe')
harness = r'''
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
typedef uint32_t uint32;
typedef struct {int lightmap_width,lightmap_height,lightmap_dynamic,ambient_light;
 void *lightmap_surface;const unsigned char *lightmap_samples;
 unsigned char lightmap_styles[4];int lightmap_scales[4];} gs_world_batch_surface_t;
static uint32 lightmap_rgba[1024],dynamic_lightmap[1024];
static int fullbright,dynamic_value;
static int PS2_GS_WorldFullbright(void){return fullbright;}
static void R_AddDynamicSurfaceLights(void *s,uint32 *d){(void)s;for(int i=0;i<6;i++)d[i]=dynamic_value;}
/* BUILDER */
int main(void){
 unsigned char samples[24];gs_world_batch_surface_t s={0};
 s.lightmap_width=3;s.lightmap_height=2;s.lightmap_samples=samples;
 for(int trial=0;trial<4096;trial++){
  int maps=trial%4+1;s.ambient_light=trial%17;
  s.lightmap_dynamic=trial%2;s.lightmap_surface=&s;dynamic_value=(trial%89)*256;
  for(int m=0;m<4;m++){
   s.lightmap_styles[m]=m<maps?m:255;s.lightmap_scales[m]=(trial*17+m*31)%769;
   for(int i=0;i<6;i++)samples[m*6+i]=(trial*13+i*29+m*7)%256;
  }
  build_lightmap_probe(&s);
  for(int i=0;i<6;i++){
   int sum=s.ambient_light*256+(s.lightmap_dynamic?dynamic_value:0);
   for(int m=0;m<maps;m++)sum+=samples[m*6+i]*s.lightmap_scales[m];
   int value=sum>>7;if(value>255)value=255;
   assert(lightmap_rgba[i]==(uint32)((255-value)*128/255)<<24);
  }
 }
 s.lightmap_samples=NULL;s.lightmap_dynamic=0;s.ambient_light=0;
 build_lightmap_probe(&s);for(int i=0;i<6;i++)assert(lightmap_rgba[i]==0x80000000u);
 fullbright=1;build_lightmap_probe(&s);
 for(int i=0;i<6;i++)assert(lightmap_rgba[i]==0);
 puts("PASS: 24576 texels, multi-style final rounding, saturation, dynamic/ambient, missing samples and fullbright");
}
'''
out = ROOT / 'build/test-glquake-lighting'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(harness.replace('/* BUILDER */', code))
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', '-DPS2_GS_DYNAMIC_LIGHTMAPS',
                '-DPS2_GS_GLQUAKE_LIGHTING', str(cfile), '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
optimized = out / 'a321r.exe'
subprocess.run([str(cc), '-std=c99', '-O2', '-DPS2_A321R',
                '-DPS2_GS_DYNAMIC_LIGHTMAPS', '-DPS2_GS_GLQUAKE_LIGHTING',
                str(cfile), '-o', str(optimized)], check=True, env=env)
subprocess.run([str(optimized)], check=True, env=env)
