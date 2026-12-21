"""Compile production sky capture, ray mapping, tile animation and packet submission."""
from pathlib import Path
import subprocess,os
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1]
s=(R/'source/d_edge.c').read_text(); gs=(R/'source/ps2_gs.c').read_text()
prefix=(R/'tools/test_unsupported_face_cull.py').read_text().split("c=r" + chr(39)*3)[1].split(chr(39)*3)[0]
prefix=prefix.replace('static struct{int skipped;}','static struct{int skipped,sky_triangles;}')
c='#define PS2_SKY_IMPLEMENTATION\n#include <stdint.h>\n#include <stdlib.h>\n#include <math.h>\n#include <string.h>\n#include "ps2_native_sky.h"\n'+prefix
c+=r"""
typedef unsigned char byte;typedef int fixed16_t;typedef uint32_t uint32;typedef uint64_t uint64;
#define SKYSIZE 128
#define SKYMASK 127
static float xscale=100,yscale=50,skytime,skyspeed=8;
static vec3_t vpn={0,0,1},vright={1,0,0},vup={0,1,0};
static struct{struct{int x,y,width,height;}vrect;}r_refdef={{0,0,640,200}};
static float VectorNormalize(vec3_t v){float n=sqrtf(DotProduct(v,v));for(int i=0;i<3;i++)v[i]/=n;return n;}
static struct {uint64_t before;ps2_sky_vertex_t data[PS2_SKY_MAX_TRIANGLES][3];uint64_t after;}guard;
static ps2_sky_vertex_t (*sky_triangles)[3]=guard.data;
static int sky_triangle_count,sky_frame_prepared,sky_texture_ready;
static uint32 sky_texture=8192;
static byte sky_tile[128*128],bottomsky[128*131],bottommask[128*131],newsky[128*256],*r_skysource;
"""
for name in ('static float PS2_GS_WorldClipDistance(', 'static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp(', 'static int PS2_GS_WorldClipNear(', 'static int PS2_GS_WorldClipPlane(', 'static int PS2_GS_ZeroSpanPolygonVisible(', 'static int PS2_GS_UnsupportedPolygonVisible('):c+='\n'+function(s,name)
for name in ('int PS2_GS_SkyAdd(', 'int PS2_GS_SkyTriangleCount('):c+='\n'+function(gs,name)
for name in ('static int D_PS2_CaptureSkyFace(', 'void D_PS2_CaptureWorldFace('):c+='\n'+function(s,name)
c+='\n'+function((R/'source/d_sky.c').read_text(),'void D_Sky_uv_To_st (')
for name in ('void R_InitSky (','void R_GenSkyTile ('):c+='\n'+function((R/'source/r_sky.c').read_text(),name)
c+=r"""
static int uploads;
#define GS_PSM_8 19
static void upload_image(uint32 address,int stride,int psm,int width,int height,void *pixels,int bytes){
 assert(address==sky_texture&&stride==128&&psm==GS_PSM_8&&width==128&&height==128&&bytes==sizeof(sky_tile));uploads++;
}
"""
c+='\n'+function(gs,'static int PS2_GS_SkyPreflight(')
c+=r"""
/* AD stream recording: fixed GIF sizes, texture/depth/coverage state and vertices. */
static uint64 gs_dma_buf[1024],trace[100000];static int ad_cur,ad_expected,trace_used,packets;
enum{frame_1,xyoffset_1,zbuf_1,test_1,texflush,texclut,tex1_1,tex0_1,clamp_1,prim,st,rgbaq,xyz2};
static uint32 frame_buffer[2]={4096,4096},frame_width=640,frame_psm=0,depth_buffer=16384,texture_clut=1024;
static int draw_buffer;
#define GS_WORLD_DEPTH_PSM 48
#define BEGIN_GS_PACKET(b) do{ad_cur=0;}while(0)
#define GIF_TAG_AD(b,n,a,c,d,e) do{ad_expected=(n);}while(0)
#define GIF_DATA_AD(b,r,v) do{assert(ad_cur<512);b[ad_cur*2]=(v);b[ad_cur*2+1]=(r);ad_cur++;}while(0)
#define SEND_GS_PACKET(b) do{assert(ad_cur==ad_expected);assert(trace_used+ad_cur*2<100000);memcpy(trace+trace_used,b,ad_cur*16);trace_used+=ad_cur*2;packets++;}while(0)
#define GS_FRAME(a,b,c,d) ((uint64)(d)<<32|(a))
#define GS_XYOFFSET(a,b) ((uint64)(b)<<32|(a))
#define GS_SET_ZBUF(a,b,c) ((uint64)(c)<<32|(a))
#define GS_SET_TEST(a,b,c,d,e,f,g,h) ((g)|((h)<<4))
#define GS_SET_TEXFLUSH(a) 0
#define GS_SET_TEXCLUT(a,b,c) 1
#define GS_SET_TEX1(a,b,c,d,e,f,g) 0
#define GS_SET_TEX0(a,b,c,d,e,f,g,h,i,j,k,l) ((uint64)(a)|((uint64)(h)<<32))
#define GS_SET_CLAMP(a,b,c,d,e,f) ((a)|((b)<<2))
#define GS_PRIM(a,b,c,d,e,f,g,h,i) ((a)|((c)<<4)|((e)<<6)|((g)<<8))
#define PRIM_TRI 3
#define GS_RGBAQ(a,b,c,d,e) ((uint64)(e)<<32|0x80808080u)
#define GS_XYZ2(a,b,c) ((uint64)(c)<<32|(uint32)(a)|((uint32)(b)<<16))
static uint32 float_bits(float x){uint32 bits;memcpy(&bits,&x,4);return bits;}
static uint64 pack_st(float s,float t){return (uint64)float_bits(t)<<32|float_bits(s);}
"""
c+='\n'+function(gs,'static uint32 world_depth(')+'\n'+function(gs,'static void draw_native_sky(')
c+=r"""
static void reset(void){sky_triangle_count=sky_frame_prepared=0;forced=reason=ordinary=water=gradients=0;guard.before=guard.after=0x12345678abcdefULL;}
static void safe(void){assert(guard.before==0x12345678abcdefULL&&guard.after==0x12345678abcdefULL);}
static ps2_sky_view_t view(void){ps2_sky_view_t v={0};memcpy(v.forward,vpn,12);memcpy(v.right,vright,12);memcpy(v.up,vup,12);v.cx=320;v.cy=112;v.ix=.01f;v.iy=.02f;v.right_edge=640;v.bottom=200;v.phase=skytime*skyspeed;return v;}
static void polygon(ps2_gs_poly_t*p,int n){memset(p,0,sizeof(*p));p->numverts=n;memset(r_origin,0,12);for(int i=0;i<n;i++){float a=6.2831853f*i/n;p->verts[i].position[0]=20*cosf(a);p->verts[i].position[1]=20*sinf(a);p->verts[i].position[2]=100;}memset(view_clipplanes,0,sizeof(view_clipplanes));view_clipplanes[0].normal[0]=1;view_clipplanes[1].normal[0]=-1;view_clipplanes[2].normal[1]=1;view_clipplanes[3].normal[1]=-1;for(int i=0;i<4;i++)view_clipplanes[i].normal[2]=1;}
int main(void){
 ps2_gs_poly_t p;plane_t plane={{0,0,1},100};texture_t tex={256,128,{0}};texinfo_t ti={&tex};msurface_t face={&p,SURF_DRAWSKY,&plane,&ti};
 for(int n=3;n<=24;n++)for(int winding=0;winding<2;winding++){
  polygon(&p,n);if(winding)for(int i=0;i<n;i++)p.verts[i].position[1]*=-1;
  reset();D_PS2_CaptureWorldFace(&face);assert(!forced&&sky_triangle_count>0&&!ordinary&&!gradients);safe();
  for(int i=0;i<sky_triangle_count;i++)for(int j=0;j<3;j++){ps2_sky_vertex_t*v=&sky_triangles[i][j];assert(fabsf(v->q-.01f)<1e-6&&v->x>=0&&v->x<=640&&v->y>=0&&v->y<=200);}
 }
 polygon(&p,4);p.verts[0].position[0]=p.verts[0].position[1]=0;p.verts[0].position[2]=4;reset();D_PS2_CaptureWorldFace(&face);assert(forced==1&&reason==WFR_SKY&&!sky_triangle_count);safe();
 polygon(&p,4);p.verts[0].position[0]=NAN;reset();D_PS2_CaptureWorldFace(&face);assert(forced==1&&!sky_triangle_count);
 polygon(&p,25);reset();D_PS2_CaptureWorldFace(&face);assert(forced==1&&!sky_triangle_count);
 polygon(&p,4);reset();sky_triangle_count=4095;D_PS2_CaptureWorldFace(&face);assert(forced==1&&sky_triangle_count==4095);safe();
 polygon(&p,4);for(int i=0;i<4;i++)p.verts[i].position[0]+=1000;reset();D_PS2_CaptureWorldFace(&face);assert(!forced&&!sky_triangle_count);
 polygon(&p,4);face.flags=SURF_DRAWBACKGROUND;reset();D_PS2_CaptureWorldFace(&face);assert(forced==1&&reason==WFR_BACKGROUND);face.flags=SURF_DRAWSKY;
 tex.width=128;polygon(&p,4);reset();D_PS2_CaptureWorldFace(&face);assert(forced==1&&!sky_triangle_count);tex.width=256;
 ps2_sky_view_t bad=view();ps2_sky_point_t simple[3]={{10,10,.01f},{20,10,.01f},{15,20,.01f}};
 reset();bad.phase=NAN;assert(!PS2_GS_SkyAdd(simple,3,&bad)&&!sky_triangle_count);safe();
 bad=view();bad.ix=INFINITY;assert(!PS2_GS_SkyAdd(simple,3,&bad)&&!sky_triangle_count);
 simple[0].q=.3f;bad=view();assert(!PS2_GS_SkyAdd(simple,3,&bad)&&!sky_triangle_count);safe();
 /* Sky rays match the original Software function at integer screen coordinates,
  * through yaw, pitch, viewport aspect and animation phases. */
 for(int angle=0;angle<40;angle++){
  float yaw=angle*.31f,pitch=angle*.08f;vpn[0]=cosf(pitch)*cosf(yaw);vpn[1]=cosf(pitch)*sinf(yaw);vpn[2]=sinf(pitch);
  vright[0]=-sinf(yaw);vright[1]=cosf(yaw);vright[2]=0;vup[0]=-sinf(pitch)*cosf(yaw);vup[1]=-sinf(pitch)*sinf(yaw);vup[2]=cosf(pitch);
  skytime=angle*.175f;ps2_sky_view_t v=view();
  for(int y=0;y<=200;y+=10)for(int x=0;x<=640;x+=16){fixed16_t a,b;ps2_sky_vertex_t sample={x,y,.01f,0,0};assert(ps2_sky_sample(&v,&sample));D_Sky_uv_To_st(x,y,&a,&b);assert(fabsf(sample.s*128-a/65536.0f)<.0002f&&fabsf(sample.t*128-b/65536.0f)<.0002f);}
 }
 /* Entire viewport: coverage area, affine depth and cell bound must survive
  * clipping/subdivision for either winding. No geometry extends into HUD. */
 for(int winding=0;winding<2;winding++){
  ps2_sky_point_t points[4]={{0,0,.01f},{640,0,.0164f},{640,200,.0204f},{0,200,.014f}};ps2_sky_view_t v=view();
  if(winding){ps2_sky_point_t tmp=points[1];points[1]=points[3];points[3]=tmp;}
  reset();assert(PS2_GS_SkyAdd(points,4,&v));assert(sky_triangle_count==1040);double area=0;
  for(int i=0;i<sky_triangle_count;i++){
   ps2_sky_vertex_t *a=sky_triangles[i],*b=a+1,*d=a+2;area+=fabs((b->x-a->x)*(d->y-a->y)-(d->x-a->x)*(b->y-a->y))*.5;
   float minx=1000,miny=1000,maxx=0,maxy=0;
   for(int j=0;j<3;j++){ps2_sky_vertex_t*p=&sky_triangles[i][j];assert(fabsf(p->q-(.01f+.00001f*p->x+.00002f*p->y))<1e-6);assert(p->x>=0&&p->x<=640&&p->y>=0&&p->y<=200);if(p->x<minx)minx=p->x;if(p->x>maxx)maxx=p->x;if(p->y<miny)miny=p->y;if(p->y>maxy)maxy=p->y;}
   assert(maxx-minx<=16&&maxy-miny<=16);
  }
  assert(fabs(area-128000)<.01);safe();
  int before=sky_triangle_count;assert(!ps2_sky_tessellate(points,4,&v,sky_triangles,&sky_triangle_count,before+1)&&sky_triangle_count==before);safe();
 }
 /* Actual sky tile follows masked foreground and backing layer at every texel,
  * including wraps and changing frame phases. */
 struct{texture_t texture;byte pixels[32768];}source;memset(&source,0,sizeof(source));source.texture.offsets[0]=(byte*)source.pixels-(byte*)&source;
 for(int y=0;y<128;y++)for(int x=0;x<128;x++){source.pixels[y*256+x]=(x%3)?(x+y)%255+1:0;source.pixels[y*256+x+128]=(x*7+y*3)%256;}
 R_InitSky(&source.texture);
 for(int phase=0;phase<20;phase++){
  skytime=phase*3.1f;sky_texture_ready=1;uploads=0;sky_frame_prepared=0;
  assert(PS2_GS_SkyPreflight()&&uploads==1&&sky_frame_prepared);
  int shift=(int)(skytime*skyspeed);
  for(int y=0;y<128;y++)for(int x=0;x<128;x++){byte fg=source.pixels[((y+shift)&127)*256+((x+shift)&127)];byte bg=source.pixels[y*256+x+128];assert(sky_tile[y*128+x]==(fg?fg:bg));}
 }
 sky_texture_ready=0;uploads=0;assert(!PS2_GS_SkyPreflight()&&!uploads&&!sky_frame_prepared);
 sky_triangle_count=0;assert(PS2_GS_SkyPreflight()&&!uploads&&!sky_frame_prepared);
 /* Actual submission uses repeat ST, Q=1 for screen-space UV, actual BSP Z,
  * opaque color and shared writable GEQUAL depth. Every packet size is bounded. */
 ps2_sky_point_t points[4]={{0,0,.01f},{640,0,.01f},{640,200,.01f},{0,200,.01f}};ps2_sky_view_t v=view();reset();assert(PS2_GS_SkyAdd(points,4,&v));sky_frame_prepared=1;trace_used=packets=0;draw_native_sky();
 assert(packets==1+(sky_triangle_count+23)/24);assert(trace_used==20+sky_triangle_count*18);
 assert(trace[0]==(frame_buffer[0]>>11)&&trace[1]==frame_1);assert(trace[4]==(depth_buffer>>11)&&trace[5]==zbuf_1);
 assert(trace[6]==33&&trace[7]==test_1);assert(trace[16]==0&&trace[17]==clamp_1);
 for(int i=0;i<sky_triangle_count;i++)for(int j=0;j<3;j++){
  ps2_sky_vertex_t *p=&sky_triangles[i][j];int o=20+(i*3+j)*6;
  assert(trace[o]==pack_st(p->s,p->t)&&trace[o+1]==st);assert(trace[o+2]==GS_RGBAQ(128,128,128,128,float_bits(1.0f))&&trace[o+3]==rgbaq);
  assert(trace[o+4]==GS_XYZ2((unsigned short)((p->x+2048)*16+.5f),(unsigned short)((p->y+2048)*16+.5f),world_depth(p->q))&&trace[o+5]==xyz2);
 }
 safe();puts("PASS: production sky capture/cell clipping, affine depth/viewport coverage, ray mapping, animated tile, queue rollback/canaries, resource rejection and complete AD packets");
}
"""
b=R/'build/tests';b.mkdir(parents=True,exist_ok=True);src=b/'native_sky.c';exe=b/'native_sky.exe';src.write_text(c)
subprocess.run([os.environ.get('CC','gcc'),'-std=gnu17','-O2','-DPS2_GS_NATIVE_SKY','-DPS2_GS_UNSUPPORTED_FACE_CULL','-DPS2_GS_NATIVE_WORLD_Z32','-I'+str(R/'source'),str(src),'-lm','-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
# Presentation and lifecycle ordering must preserve the existing atomic gates.
assert gs.index('if (!PS2_GS_SkyPreflight())') < gs.index('texture_stats.world_frame_ready = 1;',gs.index('void PS2_GS_WorldFrameFinalize'))
begin=function(gs,'void PS2_GS_TextureCacheBeginFrame(');assert 'sky_triangle_count=sky_frame_prepared=0' in begin
start=gs.index('static void draw_world_batch(void)');end=gs.index('static void draw_entity_overlay',start) if 'static void draw_entity_overlay' in gs[start:] else start+15000
assert gs.index('clear_world_depth();',start)<gs.index('if(draw_colour) draw_native_sky();',start)<gs.index('draw_world_surface_pair(surface',start)
assert 'if (direct_scene && PS2_GS_WorldFrameColourReady())' in gs
print('PASS: sky reset on recovery, preflight before promotion, shared depth clear/sky/world order, atomic presentation gate')
