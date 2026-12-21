"""Execute production zero-span clipping and dispatch, including rejected classes."""
from pathlib import Path
import os, subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/d_edge.c').read_text()
prefix=(ROOT/'tools/test_water_polygons.py').read_text().split("c=r'''",1)[1].split("'''+",1)[0]
prefix=prefix.replace('typedef struct {ps2_gs_poly_t *ps2_gs_poly;} msurface_t;', 'typedef struct {int width,height,offsets[4];} texture_t; typedef struct {texture_t *texture;} texinfo_t; typedef struct {ps2_gs_poly_t *ps2_gs_poly; texinfo_t *texinfo;} msurface_t;')
a=s.index('if (!s->spans)',s.index('void D_DrawSurfaces'));a=s.index('if (!s->spans)',a+1)
block=function(s[a:],'if (!s->spans)')
c=prefix+r'''
#define PS2_GS_WORLD_ZERO_SPAN_FACES
#define SURF_DRAWSKY 1
#define SURF_DRAWBACKGROUND 2
#define SURF_DRAWTURB 4
typedef struct {void *spans;int insubmodel,flags;msurface_t *data;float d_zistepu,d_zistepv,d_ziorigin;} surf_t;
static int r_dowarp,miplevel,ordinary,water;static float d_zistepu,d_zistepv,d_ziorigin,d_sdivzorigin,d_sdivzstepu,d_sdivzstepv,d_tdivzorigin,d_tdivzstepu,d_tdivzstepv;static int sadjust,tadjust;
static void D_CalcGradients(msurface_t *face){assert(face);}
static texture_t *R_TextureAnimation(texture_t *t){return t;}
#define PS2_GS_QueueWaterPolygon(...) water++
#define PS2_GS_ConsiderWorldSurface(...) ordinary++
'''+''.join(function(s,sig) for sig in ['static float PS2_GS_WorldClipDistance','static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp','static int PS2_GS_WorldClipNear','static int PS2_GS_WorldClipPlane','static int PS2_GS_ZeroSpanPolygonVisible'])
c+='\nstatic void dispatch(surf_t *s){msurface_t *pface;for(int i=0;i<1;i++){'+block+'}}\n'
c+=r'''
int main(void){
 for(int i=0;i<4;i++)view_clipplanes[i].dist=-10000;
 ps2_gs_poly_t poly={.numverts=4};texture_t texture={64,64,{0}};texinfo_t info={&texture};msurface_t face={&poly,&info};surf_t surface={.data=&face};
 /* Thin face at depth, height << one native pixel: still a GS polygon. */
 for(int i=0;i<4;i++){poly.verts[i].position[0]=(i==1||i==2)?1:-1;poly.verts[i].position[1]=i>=2?.001f:0;poly.verts[i].position[2]=1000;}
 assert(PS2_GS_ZeroSpanPolygonVisible(&face));dispatch(&surface);assert(ordinary==1);
 surface.flags=SURF_DRAWTURB;dispatch(&surface);assert(water==1);
 for(int flags=1;flags<=2;flags++){surface.flags=flags;dispatch(&surface);}assert(ordinary==1&&water==1);
 surface.flags=0;surface.insubmodel=1;dispatch(&surface);surface.insubmodel=0;r_dowarp=1;dispatch(&surface);r_dowarp=0;assert(ordinary==1);
 for(int i=0;i<4;i++)poly.verts[i].position[2]=1;assert(!PS2_GS_ZeroSpanPolygonVisible(&face));dispatch(&surface);assert(ordinary==1);
 for(int i=0;i<4;i++)poly.verts[i].position[2]=1000;view_clipplanes[0].normal[0]=1;view_clipplanes[0].dist=10;
 assert(!PS2_GS_ZeroSpanPolygonVisible(&face));dispatch(&surface);assert(ordinary==1);
 puts("PASS: production zero-span branch retains thin ordinary/water polygons; sky/background/brush/warp excluded, near/frustum-rejected faces never queued");
}
'''
out=ROOT/'build/test-zero-span-faces';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];exe=out/'test.exe'
subprocess.run([str(cc),'-std=c99','-O2',str(src),'-lm','-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
