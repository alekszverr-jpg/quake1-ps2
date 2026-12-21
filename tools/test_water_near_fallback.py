"""Production visible near-water guard and native/Software capture routes."""
import runpy,os,subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/d_edge.c').read_text();x=runpy.run_path(str(R/'tools/test_water_polygons.py'))
helper=function(s,'static int PS2_GS_WaterNearSafe(')
c=x['c'].split('int main(void)')[0]
c=c.replace('static int PS2_GS_QueueWaterPolygon(',helper+'\nstatic int PS2_GS_QueueWaterPolygon(',1)
c+=r"""
static void quad(ps2_gs_poly_t*p,float z,float slope){
 memset(p,0,sizeof(*p));p->numverts=4;
 for(int i=0;i<4;i++){float x=(i==1||i==2)?1:-1,y=i>=2?1:-1;p->verts[i].position[0]=x;p->verts[i].position[1]=y;p->verts[i].position[2]=z+slope*x;}
}
int main(int argc,char**argv){assert(argc==2);FILE *f=fopen(argv[1],"wb");assert(f);
 unsigned char pixels[1]={0};ps2_gs_poly_t poly;msurface_t face={&poly};
 float p[9]={.42f,-.001f,0,.12f,.00001f,.00002f,-.07f,.00002f,-.00001f};
 for(int i=0;i<4;i++)view_clipplanes[i].dist=-10000;
 for(int t=0;t<1000;t++){
  quad(&poly,10+t%17,2);p[3]+=.000001f;
  assert(PS2_GS_WaterNearSafe(&face)==1);
  assert(PS2_GS_QueueWaterPolygon(&face,pixels,p));assert(n==4);
  assert(fwrite(saved,sizeof(*saved),n,f)==(size_t)n);
 }
 fclose(f);int before=captured;
 quad(&poly,4,2);assert(PS2_GS_WaterNearSafe(&face)==-1);
 assert(ps2_demo_water_failure==WATER_FAIL_NEAR);
 #ifdef PS2_GS_WATER_NEAR_FALLBACK
 assert(!PS2_GS_QueueWaterPolygon(&face,pixels,p)&&failed==1&&captured==before);
 #else
 assert(PS2_GS_QueueWaterPolygon(&face,pixels,p));
 #endif
 quad(&poly,3,0);assert(PS2_GS_WaterNearSafe(&face)==-1);
 #ifdef PS2_GS_WATER_NEAR_FALLBACK
 assert(!PS2_GS_QueueWaterPolygon(&face,pixels,p)&&failed==2&&captured==before);
 #endif
 /* A near vertex outside the common visible frustum must not force retry. */
 quad(&poly,7,4);memset(view_clipplanes,0,sizeof(view_clipplanes));
 for(int i=0;i<4;i++)view_clipplanes[i].dist=-10000;
 view_clipplanes[0].normal[0]=1;view_clipplanes[0].dist=0;
 assert(PS2_GS_WaterNearSafe(&face)==1);assert(PS2_GS_QueueWaterPolygon(&face,pixels,p));
 /* Whole near polygon outside view is absent, not a failure. */
 quad(&poly,3,0);for(int i=0;i<4;i++)poly.verts[i].position[0]=-20;
 assert(PS2_GS_WaterNearSafe(&face)==0);
 #ifdef PS2_GS_WATER_NEAR_FALLBACK
 before=failed;assert(PS2_GS_QueueWaterPolygon(&face,pixels,p)&&failed==before);
 #endif
 quad(&poly,10,0);poly.verts[0].position[0]=NAN;assert(PS2_GS_WaterNearSafe(&face)==-1);
 quad(&poly,10,0);poly.verts[0].position[2]=INFINITY;assert(PS2_GS_WaterNearSafe(&face)==-1);
 quad(&poly,5,0);assert(PS2_GS_WaterNearSafe(&face)==1);
 poly.numverts=2;assert(PS2_GS_WaterNearSafe(&face)==-1);
 poly.numverts=25;assert(PS2_GS_WaterNearSafe(&face)==-1);
 face.ps2_gs_poly=0;assert(PS2_GS_WaterNearSafe(&face)==-1);
 puts("PASS: far/boundary water remains GS; partial/entire near-visible water rejected, frustum absence skipped, clipped-out near vertices safe, invalid inputs conservative");
}
"""
out=R/'build/test-water-near-fallback';out.mkdir(exist_ok=True);src=out/'water.c';src.write_text(c);env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
for mode in ('legacy','guard'):
 exe=out/(mode+'.exe');args=['gcc','-std=c99','-O2',str(src),'-lm','-o',str(exe)]
 if mode=='guard':args.append('-DPS2_GS_WATER_NEAR_FALLBACK')
 subprocess.run(args,check=True,env=env);subprocess.run([str(exe),str(out/(mode+'.trace'))],check=True,env=env)
assert (out/'legacy.trace').read_bytes()==(out/'guard.trace').read_bytes()
print('PASS: 1000 distant water queued-vertex traces byte-identical')
near=c.split('int main(int argc')[0]+r"""
int main(void){
 unsigned char pixels[1]={0};ps2_gs_poly_t poly;msurface_t face={&poly};
 float p[9]={.25f,0,0,.1f,0,0,.1f,0,0};
 for(int i=0;i<4;i++)view_clipplanes[i].dist=-10000;
 for(int slope=0;slope<=2;slope+=2){
  quad(&poly,4,slope);assert(PS2_GS_WaterNearSafe(&face)==2);
  assert(PS2_GS_QueueWaterPolygon(&face,pixels,p)&&n==4);
  assert(saved[0].x==PS2_GS_WORLD_COORD(320-200.f/(4-slope)));
 }
 quad(&poly,.005f,0);assert(!PS2_GS_QueueWaterPolygon(&face,pixels,p));
 assert(failed==1&&captured==2);
 view_clipplanes[0].normal[0]=1;view_clipplanes[0].dist=2;
 assert(PS2_GS_WaterNearSafe(&face)==0);
 puts("PASS: A306W near and crossing water, eye guard, hidden face");
}
"""
src=out/'near.c';src.write_text(near);exe=out/'near.exe'
subprocess.run(['gcc','-std=c99','-O2','-DPS2_A306W','-DPS2_GS_WATER_NEAR_FALLBACK',str(src),'-lm','-o',str(exe)],check=True,env=env)
subprocess.run([str(exe)],check=True,env=env)
x=runpy.run_path(str(R/'tools/test_unsupported_face_cull.py'));c=x['c'].split('int main(void)')[0]
c='#define PS2_WATER_FAILURE(reason) ((void)0)\n'+c
c=c.replace('WFR_SURFACE};','WFR_SURFACE,WFR_WATER};')
c=c.replace('void D_PS2_CaptureWorldFace(',helper+'\nvoid D_PS2_CaptureWorldFace(',1)
c+=r"""
int main(void){
 ps2_gs_poly_t p;plane_t plane={{0,0,1},20};texture_t tex={32,32,{0}};texinfo_t ti={&tex};msurface_t f={&p,SURF_DRAWTURB,&plane,&ti};
 polygon(&p,4);for(int i=0;i<4;i++)p.verts[i].position[2]=3;
 D_PS2_CaptureWorldFace(&f);assert(forced==1&&reason==WFR_WATER&&!water&&!gradients);
 polygon(&p,4);p.verts[0].position[2]=4;forced=reason=0;
 D_PS2_CaptureWorldFace(&f);assert(forced==1&&reason==WFR_WATER&&!water&&!gradients);
 polygon(&p,4);for(int i=0;i<4;i++){p.verts[i].position[2]=3;p.verts[i].position[0]=30;}
 forced=reason=0;D_PS2_CaptureWorldFace(&f);assert(!forced&&!water&&!gradients);
 polygon(&p,4);D_PS2_CaptureWorldFace(&f);assert(!forced&&water==1&&gradients==1);
 f.flags=0;D_PS2_CaptureWorldFace(&f);assert(!forced&&ordinary==1);
 puts("PASS: actual native caller catches ENTIRE near-clipped water before old absence skip, uses WFR_WATER before gradients, absent water skipped, far water/ordinary routes preserved");
}
"""
src=out/'caller.c';src.write_text(c);exe=out/'caller.exe';subprocess.run(['gcc','-std=c99','-O2','-DPS2_GS_WATER_NEAR_FALLBACK','-DPS2_GS_UNSUPPORTED_FACE_CULL',str(src),'-lm','-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
