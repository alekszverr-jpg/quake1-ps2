"""Exercise production audit wrappers and completed-frame lifecycle with deterministic hooks."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1]
s=(R/'source/ps2_gs.c').read_text();h=(R/'source/ps2_gs_texture.h').read_text()
a=h.index('typedef struct ps2_upload_audit_s');b=h.index('} ps2_upload_audit_t;',a)+len('} ps2_upload_audit_t;')
c=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
typedef uint32_t uint32;typedef uint16_t uint16;typedef struct {uint64_t q[2];} qword_t;
#define PS2_GS_UPLOAD_AUDIT
#define PS2_GS_WORLD_PACKET_BATCH
static float now;static float Sys_FloatTime(void){now+=0.001f;return now;}
static int events[16],nevents;static uint32 seen_dest,seen_pitch,seen_psm;static int seen_w,seen_h;static void *seen_data;
static void event(int n){assert(nevents<16);events[nevents++]=n;}
static void flush_world_pair_packet(void){event(1);}
static qword_t texture_upload_packet[64];
static qword_t *draw_texture_transfer(qword_t *q,void *data,int w,int h,int psm,int dst,int pitch){event(2);seen_dest=dst;seen_pitch=pitch;seen_psm=psm;seen_w=w;seen_h=h;seen_data=data;return q+1;}
static qword_t *draw_texture_flush(qword_t *q){event(3);return q+1;}
static void ps2_flush_cache(int n){assert(n==0);event(4);}
#define DMA_CHANNEL_GIF 2
static void dma_channel_send_chain(int ch,qword_t *q,int n,int a,int b){assert(ch==2&&q==texture_upload_packet&&n==2&&a==0&&b==0);event(5);}
static void dma_channel_wait(int ch,int n){assert(ch==2&&n==0);event(6);}
'''+h[a:b]+r'''
static ps2_upload_audit_t upload_audit,upload_audit_last;
static struct {int hits,evictions;} texture_stats;
static int lightmap_cache_frame_hits,lightmap_cache_slot_count;
'''
for sig in ['static void upload_image(', 'static void upload_image_classified(', 'static void PS2_GS_UploadAuditBeginSegment(', 'void PS2_GS_UploadAuditFinishFrame(', 'const ps2_upload_audit_t *PS2_GS_GetUploadAudit(']:c+=function(s,sig)+'\n'
c+='\n#define upload_image(...) upload_image_classified(3, __VA_ARGS__)\n'
c+=r'''
static unsigned char scratch[65536];
#define texture_resample_pixels scratch
static int texture_log2(uint32 n){int k=0;while((1u<<k)<n)k++;return k;}
'''+function(s,'static const unsigned char *texture_upload_pixels(')
c+=r'''
typedef struct {int id;} gs_world_batch_surface_t;
static int light_calls;static void build_lightmap_probe(const gs_world_batch_surface_t *s){assert(s->id==7);light_calls++;}
'''+function(s,'static void build_lightmap_audited(')
c+=r'''
typedef struct {int id;} ps2_sky_point_t;typedef struct {int id;} ps2_sky_view_t;
#define PS2_SKY_MAX_TRIANGLES 4096
static int sky_triangles[4096][3],sky_triangle_count,tess_calls,tess_result;
static int ps2_sky_tessellate(const ps2_sky_point_t *p,int n,const ps2_sky_view_t *v,int t[4096][3],int *used,int limit){assert(p->id==8&&n==4&&v->id==9&&t==sky_triangles&&used==&sky_triangle_count&&limit==4096);tess_calls++;return tess_result;}
'''+function(s,'int PS2_GS_SkyAdd(')
c+=r'''
int main(void){
 unsigned char pixels[65536];memset(pixels,0x7c,sizeof(pixels));
 unsigned expected_calls[9]={0},expected_bytes[9]={0};
 PS2_GS_UploadAuditBeginSegment();
 for(int i=0;i<1000;i++){
  int kind=i%9,w=1+i%512,h=1+i%128;unsigned bytes=w*h*(kind==1?4:1);
  nevents=0;
  if(kind==3)upload_image(8192+i,512,19,w,h,pixels,bytes);
  else upload_image_classified(kind,8192+i,512,19,w,h,pixels,bytes);
  expected_calls[kind]++;expected_bytes[kind]+=bytes;
  assert(nevents==6);for(int k=0;k<6;k++)assert(events[k]==k+1);
  assert(seen_dest==8192u+i&&seen_pitch==512&&seen_psm==19&&seen_w==w&&seen_h==h&&seen_data==pixels);
 }
 for(int k=0;k<9;k++){assert(upload_audit.calls[k]==expected_calls[k]);assert(upload_audit.bytes[k]==expected_bytes[k]);assert(fabs(upload_audit.ms[k]-expected_calls[k])<0.02);}
 int w,h;assert(texture_upload_pixels(pixels,256,128,&w,&h)==pixels);assert(upload_audit.npot_calls==0);
 assert(texture_upload_pixels(pixels,288,64,&w,&h)==scratch&&w==512&&h==64);assert(upload_audit.npot_calls==1&&upload_audit.npot_ms>0);
 for(int i=0;i<w*h;i++)assert(scratch[i]==0x7c);
 gs_world_batch_surface_t lm={7};build_lightmap_audited(&lm);assert(light_calls==1&&upload_audit.light_builds==1&&upload_audit.light_ms>0);
 ps2_sky_point_t p={8};ps2_sky_view_t v={9};tess_result=0;assert(PS2_GS_SkyAdd(&p,4,&v)==0);tess_result=1;assert(PS2_GS_SkyAdd(&p,4,&v)==1);assert(tess_calls==2&&upload_audit.sky_builds==2&&upload_audit.sky_ms>0);
 texture_stats.hits=87;texture_stats.evictions=3;lightmap_cache_frame_hits=12;lightmap_cache_slot_count=8;
 PS2_GS_UploadAuditFinishFrame();ps2_upload_audit_t saved=*PS2_GS_GetUploadAudit();
 assert(saved.base_hits==87&&saved.base_evictions==3&&saved.light_hits==12&&saved.light_slots==8);
 PS2_GS_UploadAuditBeginSegment();assert(!memcmp(&saved,PS2_GS_GetUploadAudit(),sizeof(saved)));
 ps2_upload_audit_t zero={0};assert(!memcmp(&zero,&upload_audit,sizeof(zero)));
 PS2_GS_UploadAuditFinishFrame();assert(PS2_GS_GetUploadAudit()->calls[0]==0);
 puts("PASS: 1000 transfers across nine classes preserve complete flush/transfer/send/wait trace and arguments; byte/count/time accounting, POT bypass, NPOT, light/sky preparation, completed-frame latch survives reset");
}
'''
out=R/'build/test-upload-audit';out.mkdir(parents=True,exist_ok=True);(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
subprocess.run([str(cc),'-std=c99','-O2',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
v=(R/'source/vid_ps2.c').read_text();u=v[v.index('void\tVID_Update'):]
assert u.index('put_image8(')<u.index('PS2_GS_UploadAuditFinishFrame();')
assert u.index('VID_DrawMetrics();')<u.index('put_image8(')
assert 'gs_set_metrics_overlay(vid.width, 106, vid.buffer);' in u
assert 'PS2_GS_UploadAuditBeginSegment();' in function(s,'void PS2_GS_TextureCacheBeginFrame(')
print('PASS: overlay reads the previous completed segment; finish runs after presenter, begin clears current only')
