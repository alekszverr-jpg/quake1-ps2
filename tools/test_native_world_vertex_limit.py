"""A240V boundary admission and actual clipping capacity/canary checks."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];out=R/'build/test-native-world-limit';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(R/'tools/test_world_surface_profile.py')],check=True,env=env)
edge=(R/'source/d_edge.c').read_text()
code=(R/'build/test-world-surface/surface.c').read_text().split('static int capture(')[0]
for sig in ['static int PS2_GS_WorldClipNear','static int PS2_GS_WorldClipPlane']:
 code=code.replace(function(code,sig),'')
code=code.replace('static int PS2_GS_ConsiderWorldSurface(','''static struct {vec3_t normal;float dist;} view_clipplanes[4];
'''+function(edge,'static float PS2_GS_WorldClipDistance(')+'\n'+function(edge,'static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp(')+'\n'+function(edge,'static int PS2_GS_WorldClipNear(')+'\n'+function(edge,'static int PS2_GS_WorldClipPlane(')+'\nstatic int PS2_GS_ConsiderWorldSurface(')
code+=r"""
static int capture(msurface_t *face,int brush){
 surf_t draw={0};texture_t texture={0};vec3_t origin={0};unsigned char pixels[16]={0};
 return PS2_GS_ConsiderWorldSurface(&draw,face,&texture,0,brush,origin,&texture,4,4,pixels);
}
static void polygon(ps2_gs_poly_t *p,int n){
 memset(p,0,sizeof(*p));p->numverts=n;
 for(int i=0;i<n;i++){
  float angle=6.2831853f*i/n;
  p->verts[i].position[0]=cosf(angle);p->verts[i].position[1]=sinf(angle);
  p->verts[i].position[2]=10;p->verts[i].texcoord[0]=i*.01f;
 }
 for(int i=0;i<4;i++){memset(&view_clipplanes[i],0,sizeof(view_clipplanes[i]));view_clipplanes[i].dist=-2;}
 world_surface_failure=0;
}
int main(void){
 assert(MAXVERTS==16 && PS2_GS_WORLD_PROBE_MAX_VERTS==24);
 ps2_gs_poly_t poly;msurface_t face={0};face.ps2_gs_poly=&poly;
 const int sizes[]={16,17,24,25};
 for(int i=0;i<4;i++){
  polygon(&poly,sizes[i]);int before=batch_calls;
  int ok=capture(&face,0);
  #ifdef PS2_NATIVE_WORLD_VERTEX_LIMIT
  assert(ok==(sizes[i]<=24));
  #else
  assert(ok==(sizes[i]<=16));
  #endif
  assert(batch_calls-before==ok);
  if(!ok)assert(world_surface_failure==WSR_MESH);
  polygon(&poly,sizes[i]);assert(capture(&face,1)==(sizes[i]<=16));assert(!world_surface_failure);
 }
 #ifdef PS2_NATIVE_WORLD_VERTEX_LIMIT
 // A single excluded convex vertex can grow a 24-gon to 25 vertices.
 polygon(&poly,24);poly.verts[0].position[2]=0;int before=batch_calls;
 assert(!capture(&face,0) && world_surface_failure==WSR_NEAR_CLIP && batch_calls==before);
 polygon(&poly,23);poly.verts[0].position[2]=0;
 assert(capture(&face,0) && !world_surface_failure);
 polygon(&poly,24);view_clipplanes[0].normal[0]=1;view_clipplanes[0].dist=-.999f;
 before=batch_calls;assert(!capture(&face,0) && world_surface_failure==WSR_FRUSTUM_CLIP && batch_calls==before);
 #endif
 // Actual near and frustum clip writers must stop before a 25th output.
 ps2_gs_world_clip_vertex_t input[24];
 struct {unsigned before;ps2_gs_world_clip_vertex_t v[24];unsigned after;} output;
 memset(input,0,sizeof(input));for(int i=0;i<24;i++){input[i].view_z=10;input[i].x=1;}
 input[0].view_z=0;output.before=0x12345678;output.after=0x87654321;
 int clipped=0;assert(PS2_GS_WorldClipNear(input,24,output.v,&clipped,24)==-1);
 assert(output.before==0x12345678 && output.after==0x87654321);
 input[0].view_z=10;input[0].x=-1;view_clipplanes[0].normal[0]=1;view_clipplanes[0].dist=0;
 assert(PS2_GS_WorldClipPlane(input,24,output.v,0,&clipped,24)==-1);
 assert(output.before==0x12345678 && output.after==0x87654321);
 puts("PASS: real 16/17/24/25 limits; Software/brush limits preserved; actual clip growth rejects before queue; canaries intact");
}
"""
(out/'limits.c').write_text(code)
for enabled in [False,True]:
 args=['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-DPS2_GS_WORLD_NEAR_POLYGONS',str(out/'limits.c'),'-lm','-o',str(out/'limits.exe')]
 if enabled:args.append('-DPS2_NATIVE_WORLD_VERTEX_LIMIT')
 subprocess.run(args,check=True,env=env);subprocess.run([str(out/'limits.exe')],check=True,env=env)
# Result-screen title must identify the corrective build even with diagnostics.
profile=(R/'build/test-world-surface/profile.c').read_text().replace('#define PS2_WORLD_SURFACE_PROFILE','#define PS2_WORLD_SURFACE_PROFILE\n#define PS2_NATIVE_WORLD_VERTEX_LIMIT').replace('assert(strstr(s,"A239S"))','assert(strstr(s,"A240V"))')
(out/'profile.c').write_text(profile)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(R/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
