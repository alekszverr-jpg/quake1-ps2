"""Compare production GS alias packets and resident texture at every draw."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
body = function(source, 'static void PS2_GS_AliasDirectDrawPass(int viewmodel_pass)\n{')
prefix = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef struct {const unsigned char *skin_pixels; unsigned short skin_width,skin_height,first_triangle; unsigned char is_viewmodel;} gs_alias_probe_model_t;
static gs_alias_probe_model_t alias_probe_models[128];
typedef struct {float x,y,s,t;int inverse_z,light;} ps2_gs_alias_probe_vertex_t;
static ps2_gs_alias_probe_vertex_t alias_probe_vertices[6144];
static unsigned char alias_probe_viewmodel[2048],alias_probe_model_index[2048];
static int alias_probe_triangle_count,alias_probe_model_count,alias_texture_ready=1;
static int alias_probe_current_model=-1;
static struct {int alias_models,alias_triangles,alias_viewmodel_triangles,alias_dropped;} texture_stats;
#define PS2_GS_ALIAS_PROBE
#define PS2_GS_ALIAS_DIRECT
#define GS_ALIAS_TEXTURE_WIDTH 64
#define GS_ALIAS_TEXTURE_HEIGHT 64
#define GS_ALIAS_PROBE_MAX_MODELS 128
#define GS_ALIAS_PROBE_MAX_TRIANGLES 2048
static int frame_buffer[2]={0,1},draw_buffer,frame_width=640,frame_psm,max_x=639,max_y=223;
static int depth_buffer,alias_texture=128,texture_clut=256,alias_texture_clut=512;
static unsigned char alias_texture_upload_data[4096],resident[4096],skins[8][4096];
static uint64_t packets[200000],reference[200000],packet[1024];
static int packet_len,packet_count,uploads,ref_uploads,resident_len,gs_dma_buf;
static uint64_t mix(uint64_t a,uint64_t b){return (a^b)*1099511628211ULL;}
static uint64_t values(const uint64_t *v,int n){uint64_t h=7;for(int i=0;i<n;i++)h=mix(h,v[i]);return h;}
#define VALUE(...) values((const uint64_t[]){__VA_ARGS__},sizeof((const uint64_t[]){__VA_ARGS__})/sizeof(uint64_t))
#define GS_FRAME(...) VALUE(__VA_ARGS__)
#define GS_XYOFFSET(...) VALUE(__VA_ARGS__)
#define GS_SCISSOR(...) VALUE(__VA_ARGS__)
#define GS_SET_ZBUF(...) VALUE(__VA_ARGS__)
#define GS_SET_TEST(...) VALUE(__VA_ARGS__)
#define GS_SET_TEXFLUSH(...) VALUE(__VA_ARGS__)
#define GS_SET_TEXCLUT(...) VALUE(__VA_ARGS__)
#define GS_SET_TEX1(...) VALUE(__VA_ARGS__)
#define GS_SET_TEX0(...) VALUE(__VA_ARGS__)
#define GS_SET_CLAMP(...) VALUE(__VA_ARGS__)
#define GS_PRIM(...) VALUE(__VA_ARGS__)
#define GS_RGBAQ(...) VALUE(__VA_ARGS__)
#define GS_SET_UV(...) VALUE(__VA_ARGS__)
#define GS_XYZ2(...) VALUE(__VA_ARGS__)
#define GS_WORLD_DEPTH_PSM 0
#define GS_PSM_8 1
#define GS_PSM_32 2
#define PRIM_TRI 3
#define BEGIN_GS_PACKET(b) (packet_len=0)
#define GIF_TAG_AD(b,n,...) (packet[packet_len++]=(n))
#define GIF_DATA_AD(b,reg,v) (packet[packet_len++]=mix((v),sizeof(#reg)))
static void send(void){
 uint64_t h=values(packet,packet_len);
 /* Model state and geometry must see the same skin, even after skipped uploads. */
 if(packet[0]!=5)h=mix(h,values((uint64_t[]){resident_len},1));
 if(packet[0]!=5)for(int i=0;i<resident_len;i++)h=mix(h,resident[i]);
 assert(packet_count<200000);packets[packet_count++]=h;
}
#define SEND_GS_PACKET(b) send()
#define PS2_GS_VIEWMODEL_PACKET_BATCH
#define PS2_GS_ALIAS_PACKET_BATCH
#define PS2_GS_ALIAS_LIGHTING_FIX
#define PS2_GS_ALIAS_TEXEL_CENTER
#define PS2_GS_ALIAS_VISIBILITY_MASK
#define GS_VIEWMODEL_PACKET_TRIANGLES 7
static void flush_alias_triangle_packet(int n,int pass){packet[0]=n*9;send();}
static void clear_world_depth(void){packets[packet_count++]=12345;}
static int alias_depth(int z,int pass){return z+pass;}
static int texture_log2(int x){int n=0;while(x>1){n++;x>>=1;}return n;}
static void upload_image(int address,int stride,int psm,int w,int h,void *pixels,int bytes){
 assert(address==alias_texture && stride>=w && psm==GS_PSM_8 && bytes==w*h);
 memcpy(resident,pixels,bytes);resident_len=bytes;uploads++;
}
'''
extent = function(source, 'static int alias_texture_extent(int size, int minimum)\n{')
main = r'''
static unsigned seed=225;
static unsigned rnd(void){seed=seed*1664525u+1013904223u;return seed>>8;}
static void reset(void){packet_count=uploads=resident_len=0;memset(resident,0,sizeof(resident));}
int main(void){
 int checks=0,saved=0;
 for(int k=0;k<8;k++)for(int p=0;p<4096;p++)skins[k][p]=(k*31+p)%256;
 for(int scene=0;scene<1000;scene++){
  alias_probe_model_count=1+rnd()%128;alias_probe_triangle_count=0;
  for(int m=0;m<alias_probe_model_count;m++){
   gs_alias_probe_model_t *model=&alias_probe_models[m];
   model->skin_pixels=skins[(scene%3==0)?0:rnd()%8];
   model->skin_width=16<<(rnd()%2);model->skin_height=16<<(rnd()%2);
   model->first_triangle=alias_probe_triangle_count;model->is_viewmodel=(rnd()>>20)&1;
   int n=rnd()%16;
   for(int j=0;j<n;j++){
    int t=alias_probe_triangle_count++;
    alias_probe_model_index[t]=m;alias_probe_viewmodel[t]=model->is_viewmodel;
    for(int v=0;v<3;v++){
     int b=t*3+v;alias_probe_vertices[b].x=rnd()%640;alias_probe_vertices[b].y=rnd()%224;
     alias_probe_vertices[b].s=rnd()%65536;alias_probe_vertices[b].t=rnd()%65536;
     alias_probe_vertices[b].light=rnd()%16384;alias_probe_vertices[b].inverse_z=rnd()%32768;
    }
   }
  }
  for(int pass=0;pass<2;pass++){
   reset();Legacy(pass);int count=packet_count;ref_uploads=uploads;memcpy(reference,packets,count*sizeof(*packets));
   reset();Optimized(pass);
   assert(count==packet_count && memcmp(reference,packets,count*sizeof(*packets))==0);
   assert(uploads<=ref_uploads);saved+=ref_uploads-uploads;checks++;
   /* External overlays overwrite shared VRAM: each invocation must reload its first skin. */
   memset(resident,0xAA,sizeof(resident));resident_len=4096;packet_count=uploads=0;
   Optimized(pass);
   assert(count==packet_count && memcmp(reference,packets,count*sizeof(*packets))==0);
  }
 }
 assert(saved>0);
 alias_probe_model_count=alias_probe_triangle_count=0;
 ps2_gs_alias_probe_vertex_t capacity_vertices[3]={{0}};
 assert(PS2_GS_AliasProbeBeginModel(0,skins[0],32,32));
 for(int t=0;t<2048;t++)assert(PS2_GS_AliasProbeTriangle(capacity_vertices,0));
 assert(!PS2_GS_AliasProbeTriangle(capacity_vertices,0));
 PS2_GS_AliasProbeAbortModel();
 assert(alias_probe_model_count==0 && alias_probe_triangle_count==0);
 for(int m=0;m<256;m++){
  assert(PS2_GS_AliasProbeBeginModel(m&1,skins[0],32,32));
  PS2_GS_AliasProbeCommitModel();
  assert(alias_probe_model_count==0 && alias_probe_triangle_count==0);
 }
 for(int m=0;m<128;m++){
  assert(PS2_GS_AliasProbeBeginModel(0,skins[0],32,32));
  assert(PS2_GS_AliasProbeTriangle(capacity_vertices,0));
  PS2_GS_AliasProbeCommitModel();
 }
 assert(alias_probe_model_count==128 && alias_probe_triangle_count==128 && alias_probe_model_index[127]==127);
 assert(!PS2_GS_AliasProbeBeginModel(0,skins[0],32,32));
 /* The production capture API must maintain contiguous ranges after rollback,
    rejected models, empty models and triangle/model capacity failures. */
 for(int scene=0;scene<1000;scene++){
  alias_probe_model_count=alias_probe_triangle_count=0;alias_probe_current_model=-1;
  for(int m=0;m<150;m++){
   int old_models=alias_probe_model_count,old_triangles=alias_probe_triangle_count;
   int vm=rnd()%2,valid=rnd()%8!=0;
   int begun=PS2_GS_AliasProbeBeginModel(vm,valid?skins[rnd()%8]:NULL,32,32);
   if(!begun){assert(old_models==alias_probe_model_count && old_triangles==alias_probe_triangle_count);continue;}
   ps2_gs_alias_probe_vertex_t vertices[3]={{0}};
   int n=rnd()%35;
   for(int j=0;j<n;j++)PS2_GS_AliasProbeTriangle(vertices,vm);
   if(rnd()%4==0){PS2_GS_AliasProbeAbortModel();assert(old_models==alias_probe_model_count && old_triangles==alias_probe_triangle_count);}
   else PS2_GS_AliasProbeCommitModel();
  }
  for(int m=0;m<alias_probe_model_count;m++){
   int end=m+1<alias_probe_model_count?alias_probe_models[m+1].first_triangle:alias_probe_triangle_count;
   assert(alias_probe_models[m].first_triangle<end);
   for(int t=alias_probe_models[m].first_triangle;t<end;t++){
    assert(alias_probe_model_index[t]==m && alias_probe_viewmodel[t]==alias_probe_models[m].is_viewmodel);
   }
  }
 }
 printf("PASS: %d production pass comparisons; %d redundant uploads removed; 1000 capture/rollback scenes and capacity boundaries match\n",checks,saved);
}
'''
capture = [function(source, signature) for signature in (
    'int PS2_GS_AliasProbeBeginModel(int is_viewmodel, const void *skin_pixels,',
    'int PS2_GS_AliasProbeTriangle(\n',
    'void PS2_GS_AliasProbeAbortModel(void)\n{',
    'void PS2_GS_AliasProbeCommitModel(void)\n{')]
parts = [prefix, *capture, extent, body.replace('PS2_GS_AliasDirectDrawPass','Legacy'),
         '#define PS2_GS_ALIAS_MODEL_REUSE', body.replace('PS2_GS_AliasDirectDrawPass','Optimized'), main]
out = ROOT / 'build/test-alias-model-reuse'
out.mkdir(exist_ok=True)
(out / 'test.c').write_text('\n'.join(parts))
env = os.environ.copy()
env['PATH'] = 'C:/msys64/mingw64/bin;' + env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2','-Wall',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
