"""Compare actual native visibility/capture clipping and queued vertices."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1]
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(R/'tools/test_native_world_vertex_limit.py')],check=True,env=env)
edge=(R/'source/d_edge.c').read_text()
# Build from the already validated surface harness, replacing mock clipping.
code=(R/'build/test-world-surface/surface.c').read_text().split('static int capture(')[0]
for sig in ['static int PS2_GS_WorldClipNear','static int PS2_GS_WorldClipPlane']:
 code=code.replace(function(code,sig),'')
code=code.replace('static int PS2_GS_WorldBatchAdd(int slot,...){batch_calls++;return accepted;}',r"""
static ps2_gs_screen_vertex_t queued[PS2_GS_WORLD_PROBE_MAX_VERTS];
static int queued_count,queued_clip,queued_depth;
static int PS2_GS_WorldBatchAdd(int slot,...){
 va_list ap;va_start(ap,slot);
 (void)va_arg(ap,const void*);(void)va_arg(ap,int);(void)va_arg(ap,int);
 (void)va_arg(ap,const unsigned char*);(void)va_arg(ap,int);(void)va_arg(ap,int);
 (void)va_arg(ap,void*);(void)va_arg(ap,unsigned char*);(void)va_arg(ap,int*);
 (void)va_arg(ap,int);(void)va_arg(ap,int);(void)va_arg(ap,msurface_t*);
 ps2_gs_screen_vertex_t *v=va_arg(ap,ps2_gs_screen_vertex_t*);
 queued_count=va_arg(ap,int);queued_clip=va_arg(ap,int);queued_depth=va_arg(ap,int);
 memset(queued,0,sizeof(queued));memcpy(queued,v,queued_count*sizeof(*v));
 va_end(ap);batch_calls++;return accepted;
}
""")
code=code.replace('#include <assert.h>','#include <assert.h>\n#include <stdarg.h>\n#define PS2_GS_WORLD_CLIP_REUSE\n#define PS2_GS_WORLD_NEAR_POLYGONS\n#define PS2_NATIVE_WORLD_VERTEX_LIMIT')
code=code.replace('static void TransformVector(const vec3_t a,vec3_t b){memcpy(b,a,sizeof(vec3_t));}', 'static int transforms;static void TransformVector(const vec3_t a,vec3_t b){transforms++;memcpy(b,a,sizeof(vec3_t));}')
prep=edge[edge.index('typedef struct {\n ps2_gs_world_clip_vertex_t vertices'):edge.index('#endif',edge.index('typedef struct {\n ps2_gs_world_clip_vertex_t vertices'))]
clips='static struct {vec3_t normal;float dist;} view_clipplanes[4];\nstatic vec3_t r_origin;\n'+prep
for sig in ['static float PS2_GS_WorldClipDistance(', 'static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp(', 'static int PS2_GS_WorldClipNear(', 'static int PS2_GS_WorldClipPlane(', 'static int PS2_GS_ZeroSpanPolygonVisible(']:
 clips+=function(edge,sig)+'\n'
code=code.replace('static int PS2_GS_ConsiderWorldSurface(',clips+'static int PS2_GS_ConsiderWorldSurface(',1)
reference = function(edge, 'static int PS2_GS_ZeroSpanPolygonVisible(').replace(
    'PS2_GS_ZeroSpanPolygonVisible(', 'reference_visible(').replace('#ifdef PS2_A318B', '#if 0')
code = code.replace('static vec3_t r_origin;', """static vec3_t r_origin;
static vec3_t vpn={0,0,1};
#define DotProduct(x,y) (x[0]*y[0]+x[1]*y[1]+x[2]*y[2])""")
code += reference + '\n'
code+=r"""
static int capture(msurface_t *face,int brush){
 surf_t draw={0};texture_t texture={0};unsigned char pixels[16]={0};
 return PS2_GS_ConsiderWorldSurface(&draw,face,&texture,0,brush,r_origin,&texture,4,4,pixels);
}
int main(void){
 ps2_gs_poly_t poly;msurface_t face={0};face.ps2_gs_poly=&poly;
#ifdef PS2_A312C
 /* Trim just one corner (24 -> 25), then keep the opposite half.
  * The intermediate exceeds the packet limit, the final polygon fits. */
 memset(&poly,0,sizeof(poly));poly.numverts=24;
 for(int i=0;i<24;i++){
  float t=6.2831853f*i/24;
  poly.verts[i].position[0]=cosf(t);
  poly.verts[i].position[1]=sinf(t);
  poly.verts[i].position[2]=10;
 }
 ps2_gs_prepared_clip_t scratch;ps2_gs_capture_clip=&scratch;
 view_clipplanes[0].normal[0]=1;view_clipplanes[0].dist=-.99f;
 view_clipplanes[1].normal[0]=-1;view_clipplanes[1].dist=-2;
 assert(PS2_GS_ZeroSpanPolygonVisible(&face)==-1);
 view_clipplanes[1].dist=-.1f;
 assert(PS2_GS_ZeroSpanPolygonVisible(&face)==1);
 assert(scratch.count==16 && capture(&face,0) && queued_count==16);
 view_clipplanes[1].dist=2;
 assert(PS2_GS_ZeroSpanPolygonVisible(&face)==0);
 puts("PASS: A312C temporary growth, visible/empty results and final limit");
 ps2_gs_capture_clip=0;
#ifndef PS2_A318B
 return 0;
#endif
#endif
 for(int trial=0;trial<2400;trial++){
  memset(&poly,0,sizeof(poly));poly.numverts=3+trial%22;
  for(int i=0;i<poly.numverts;i++){
   float angle=6.2831853f*i/poly.numverts;
   poly.verts[i].position[0]=cosf(angle)*(1+trial%10);
   poly.verts[i].position[1]=sinf(angle)*(1+trial%6);
   poly.verts[i].position[2]=3+(trial%15)+cosf(angle)*4;
   poly.verts[i].texcoord[0]=poly.verts[i].position[0]*(trial%13==0?20.0f:.2f);
   poly.verts[i].texcoord[1]=poly.verts[i].position[1]*.3f;
   poly.verts[i].lightmapcoord[0]=.2f+i*.01f;
   poly.verts[i].lightmapcoord[1]=.6f-i*.01f;
  }
  for(int i=0;i<4;i++){memset(&view_clipplanes[i],0,sizeof(view_clipplanes[i]));view_clipplanes[i].normal[i/2]=(i%2)?-1:1;view_clipplanes[i].dist=-(trial%9);}
  accepted=trial%7!=0;world_surface_failure=0;ps2_gs_capture_clip=0;
  transforms=0;int visible=PS2_GS_ZeroSpanPolygonVisible(&face);
  int ok=visible>0?capture(&face,0):0,reason=world_surface_failure,legacy_transforms=transforms;
  ps2_gs_screen_vertex_t expected[PS2_GS_WORLD_PROBE_MAX_VERTS];memcpy(expected,queued,sizeof(expected));
  int count=queued_count,clip=queued_clip,depth=queued_depth;
  ps2_gs_prepared_clip_t prepared;ps2_gs_capture_clip=&prepared;world_surface_failure=0;transforms=0;
#ifdef PS2_A318B
  ps2_gs_prepared_clip_t ref;
  ps2_gs_capture_clip=&ref;
  assert(reference_visible(&face)==visible);
  ps2_gs_capture_clip=&prepared;
  transforms=0;
#endif
  int reused_visible=PS2_GS_ZeroSpanPolygonVisible(&face);
#ifdef PS2_A318B
  if(reused_visible>0){
   assert(ref.count==prepared.count && ref.near_clipped==prepared.near_clipped);
   assert(ref.frustum_clipped==prepared.frustum_clipped);
   assert(!memcmp(ref.vertices,prepared.vertices,ref.count*sizeof(ref.vertices[0])));
  }
#endif
  int reused_ok=reused_visible>0?capture(&face,0):0;
  ps2_gs_capture_clip=0;
  assert(reused_visible==visible && reused_ok==ok && reason==world_surface_failure);
  if(visible>0){
   assert(transforms==legacy_transforms-poly.numverts);
   assert(count==queued_count && clip==queued_clip && depth==queued_depth);
   assert(!memcmp(expected,queued,sizeof(expected)));
   /* A brush must ignore the prepared BSP clip even if the pointer is set. */
   ps2_gs_capture_clip=0;world_surface_failure=0;int brush=capture(&face,1),br=world_surface_failure;
   ps2_gs_capture_clip=&prepared;world_surface_failure=0;assert(capture(&face,1)==brush && world_surface_failure==br);
   ps2_gs_capture_clip=0;
  }
 }
 poly.numverts=25;assert(PS2_GS_ZeroSpanPolygonVisible(&face)==-1);
 poly.numverts=2;assert(PS2_GS_ZeroSpanPolygonVisible(&face)==-1);
 face.ps2_gs_poly=0;assert(PS2_GS_ZeroSpanPolygonVisible(&face)==-1);
 puts("PASS: 2400 actual clips, exact queued vertex bytes/flags, absence/error/queue rejection, brush isolation and transform reduction");
}
"""
out=R/'build/test-world-clip-reuse';out.mkdir(exist_ok=True);(out/'test.c').write_text(code)
subprocess.run(['gcc','-std=c99','-O2',str(out/'test.c'),'-lm','-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
subprocess.run(['gcc','-std=c99','-O2','-DPS2_A312C',str(out/'test.c'),'-lm','-o',str(out/'a312c.exe')],check=True,env=env)
subprocess.run([str(out/'a312c.exe')],check=True,env=env)
subprocess.run(['gcc','-std=c99','-O2','-DPS2_A312C','-DPS2_A318B',str(out/'test.c'),'-lm','-o',str(out/'a318b.exe')],check=True,env=env)
subprocess.run([str(out/'a318b.exe')],check=True,env=env)
capture=function(edge,'void D_PS2_CaptureWorldFace(msurface_t *face)')
assert capture.count('ps2_gs_capture_clip = NULL;')==2
assert 'if (visible < 0) PS2_WORLD_FORCE(WFR_CLIP)' in capture
assert capture.index('ps2_gs_capture_clip = NULL;')<capture.index('PS2_WORLD_FORCE(WFR_PLANE)')
print('PASS: actual caller clears prepared clip before all early exits and after queue submission')
