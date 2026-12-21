"""Replay actual geometry/material/lightmap/pair/coalescer with reuse on/off."""
import ast, os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
from test_viewmodel_packet_batch import macro
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/ps2_gs.c').read_text();h=(ROOT/'source/ps2_gs.h').read_text()
tree=ast.parse((ROOT/'tools/test_glquake_geometry.py').read_text())
harness=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='HARNESS' for t in n.targets))
harness=harness[:harness.index('/* GEOMETRY */')]
harness=harness.replace('PROBE_MAX_VERTS 16','PROBE_MAX_VERTS 24').replace('vertices[16]','vertices[24]').replace('int lightmap_width,lightmap_height;', 'int texture_width,texture_height,lightmap_width,lightmap_height;')
harness=harness.replace('vertex_count,brush,span_count,', 'vertex_count,brush,span_count,span_first,')
start=harness.index('static void draw_brush_span_fragments');end=harness.index('static void build_lightmap_probe',start)
harness=harness[:start]+'typedef struct {ps2_gs_screen_vertex_t vertices[4];}gs_brush_span_fragment_t;\nstatic gs_brush_span_fragment_t brush_span_fragments[20];\n'+harness[end:]
harness=harness.replace('enum {st,rgbaq', 'enum {texclut,st,rgbaq')
start=harness.index('#define BEGIN_GS_PACKET');end=harness.index('#define GS_XYZ2',start)
harness=harness[:start]+harness[end:]
start=harness.index('static void upload_image');harness=harness[:start]
macros='\n'.join(macro(h,n) for n in ('DECLARE_GS_PACKET','BEGIN_GS_PACKET','GIF_TAG','GIF_TAG_AD','GIF_DATA_AD'))
coalescer='\n'.join(function(s,n) for n in ('static void flush_world_pair_packet(void)','static void send_world_pair_packet(void)'))
coalescer=coalescer.replace('int writes = gs_dma_buf_dma_size - 1;', 'int writes = gs_dma_buf_dma_size - 1; coalescer_calls++;')
cache=s[s.index('#ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE',s.index('static int world_batch_count')):s.index('#if defined(PS2_GS_WORLD_GROUP_INDEX)',s.index('static int world_batch_count'))]
geometry=function(s,'static void draw_world_surface_geometry');geometry='static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface,int lightmap)\n'+geometry[geometry.index('{'):]
funcs='\n'.join(function(s,n) for n in ('static ps2_gs_screen_vertex_t world_polygon_center','static void draw_lightmap_surface','static void set_world_base_material','static void draw_world_surface_pair'))
center=funcs[:funcs.index('static void draw_lightmap_surface')];rest=funcs[len(center):]
prefix=r'''
#include <string.h>
#include <stdlib.h>
#define PS2_GS_WORLD_PACKET_BATCH
#define PS2_GS_LIGHTMAP_CACHE
#define PS2_GS_LIGHTMAP_DRAW_STREAM
#define PS2_GS_WORLD_SUBPIXEL_GUARD
#define PS2_GS_GLQUAKE_EXACT_COVERAGE
#define PS2_GS_GLQUAKE_COVERAGE_PLANES
#define PS2_GS_WORLD_TJUNCTION_MESH
#define PS2_GS_GLQUAKE_DEBUG
static int debug_mode;
static int PS2_GS_WorldDebugMode(void){return debug_mode;}
'''
setup=r'''
#define GS_DMA_PACKET_ITEMS 256
#define GS_WORLD_PAIR_ITEMS GS_DMA_PACKET_ITEMS
#define GIF_AD 14
#define GS_PSM_8 19
#define GS_WORLD_DEPTH_PSM 0
#define GS_TEXTURE_SLOT_WIDTH 128
#define GS_SET_TEXCLUT(...) 0
static uint32 texture_clut;
typedef struct {uint32 address;}gs_texture_slot_t;
static struct {uint64 pre[8],body[GS_DMA_PACKET_ITEMS*2+2],post[8];} scratch_guard,pair_guard;
static uint64 *gs_dma_buf=scratch_guard.body,*world_pair_dma=pair_guard.body;
static int gs_dma_buf_cur,gs_dma_buf_dma_size,world_pair_dma_cur,world_pair_dma_dma_size;
static int world_pair_active,world_pair_writes;
static int root_calls;
static float counted_root(float x){root_calls++;return sqrtf(x);}
#define sqrtf(x) counted_root(x)
static uint64 trace_hash=1469598103934665603ULL;
static int packets,uploads,coalescer_calls;
static void event(uint64 x){trace_hash=(trace_hash^x)*1099511628211ULL;}
static void send(uint64*p,int size){
 assert(size>1&&size<=257&&(int)(p[0]&32767)==size-1);
 event(size);for(int i=0;i<size*2;i++)event(p[i]);packets++;
}
#define SEND_GS_PACKET(NAME) send(NAME,NAME##_dma_size)
'''
wrappers=r'''
#define WORLD_SEND_GS_PACKET() send_world_pair_packet()
static void upload_image(uint32 a,uint32 b,uint32 c,int w,int h,void*d,uint32 n){
 flush_world_pair_packet();uploads++;event(0xFEED);event(a);event(w);event(h);event(n);
}
static int lightmap_surface_eligible(const gs_world_batch_surface_t*s){return s->lightmap_width>0;}
static void draw_world_batch_surface(const gs_world_batch_surface_t*s){draw_world_surface_geometry(s,0);}
'''
# Wrapper forward declaration must precede its definition.
wrappers=wrappers.replace('static void draw_world_batch_surface', 'static void draw_world_surface_geometry(const gs_world_batch_surface_t*,int);\nstatic void draw_world_batch_surface')
main=r'''
static void emit_test_packet(int count){WORLD_BEGIN_PACKET(count);for(int i=0;i<count;i++){WORLD_DATA_AD(st,(uint64)count*1000+i);}WORLD_COMMIT_PACKET();}
int main(void){gs_texture_slot_t slot={128};
for(int i=0;i<8;i++){scratch_guard.pre[i]=scratch_guard.post[i]=pair_guard.pre[i]=pair_guard.post[i]=0xBAADF00D;}
 /* Exact-fit, one-past-remaining, full packet, transfer barriers and fallback. */
 world_pair_active=1;
 emit_test_packet(8);emit_test_packet(248);assert(world_pair_writes==256);
 emit_test_packet(1);assert(world_pair_writes==1);
 emit_test_packet(256);assert(world_pair_writes==256);
 flush_world_pair_packet();world_pair_active=0;
 emit_test_packet(256);emit_test_packet(1);

 for(int trial=0;trial<2400;trial++){
  gs_world_batch_surface_t face={0};face.vertex_count=3+trial%22;
  face.brush=trial%3==0;face.span_count=trial%17==0?1+trial%19:0;
  face.texture_width=32;face.texture_height=64;
  face.lightmap_width=trial%7?7:0;face.lightmap_height=9;face.lightmap_staged=staged_pixels;
  debug_mode=trial%5;int colour=trial%4!=0;
  for(int i=0;i<face.vertex_count;i++){
   float angle=(trial&1?-6.2831853f:6.2831853f)*i/face.vertex_count;
   int x=33000+(int)(800*cosf(angle)),y=33000+(int)(400*sinf(angle));
   if(trial%11==0)y=33000; /* degenerate plane fallback */
   if(trial%13==0&&i==1){x=face.vertices[0].x;y=face.vertices[0].y;}
   float q=.005f+x*.00000001f+y*.00000002f;
   face.vertices[i]=(ps2_gs_screen_vertex_t){x,y,q*2,q*3,q,q*4,q*5};
  }
  for(int f=0;f<face.span_count;f++)for(int v=0;v<4;v++)brush_span_fragments[f].vertices[v]=face.vertices[v%face.vertex_count];
  draw_world_surface_pair(&face,&face,&slot,colour);
  assert(!world_pair_active&&!world_pair_writes);
#ifdef PS2_GS_WORLD_PAIR_GEOMETRY_REUSE
  assert(!world_pair_geometry_active&&!world_pair_geometry_words&&!world_pair_geometry_surface);
#endif
  event(texture_stats.world_drawn);event(texture_stats.world_triangles);event(world_colour_frame_lightmaps);event(span_calls);event(span_pass);
  /* Independent lighting at the same stack address must not consume stale data. */
  if(trial%19==0){face.vertices[0].q+=.0001f;draw_world_surface_geometry(&face,1);}
 }
 for(int i=0;i<8;i++)assert(scratch_guard.pre[i]==0xBAADF00D&&scratch_guard.post[i]==0xBAADF00D&&pair_guard.pre[i]==0xBAADF00D&&pair_guard.post[i]==0xBAADF00D);
 printf("%llu %d %d %d %d\n",(unsigned long long)trace_hash,packets,uploads,root_calls,coalescer_calls);
}
'''
builder=s[s.index('/* World A+D builders'):s.index('\n#ifdef PS2_GS_VIEWMODEL_PACKET_BATCH',s.index('/* World A+D builders'))]
builder=builder.replace('static void commit_world_packet(void)\n{', 'static void commit_world_packet(void)\n{ assert(world_packet_cur==world_packet_requested*2);')
span_draw=function(s,'static void draw_brush_span_fragments(')
c='\n'.join((prefix,harness,macros,setup,coalescer,cache,wrappers,builder,span_draw,center,geometry,rest,main))
out=ROOT/'build/test-world-pair-geometry';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];results=[]
for mode in ('old','reuse','direct','audit'):
 exe=out/f'{mode}.exe';args=[str(cc),'-std=c99','-O2',str(src),'-lm','-o',str(exe)]
 if mode!='old':args.append('-DPS2_GS_WORLD_PAIR_GEOMETRY_REUSE')
 if mode in ('direct','audit'):args.append('-DPS2_GS_WORLD_PACKET_DIRECT')
 if mode=='audit':
  audited_geometry=function(s[s.index('#undef draw_world_surface_geometry'):], 'static void draw_world_surface_geometry(')
  audit_prefix='\n#define PS2_WORLD_STAGE_AUDIT\n#define PS2_WORLD_AUDIT_IMPLEMENTATION\nstatic float audit_clock;float Sys_FloatTime(void){return audit_clock+=0.001f;}\n#include "ps2_world_audit.h"\n'
  instrumented='\n#define draw_world_surface_geometry draw_world_surface_geometry_wa_raw\n'+geometry+'\n#undef draw_world_surface_geometry\n'+audited_geometry
  audit_main=main.replace(' printf("%llu', ' PS2_WAFinishFrame();assert(PS2_WAGet()->errors==0);assert(PS2_WAGet()->calls[WA_GEOMETRY]>0&&PS2_WAGet()->calls[WA_COVER]>0);\n printf("%llu')
  audit_src=out/'audit.c';audit_src.write_text('\n'.join((prefix,audit_prefix,harness,macros,setup,coalescer,cache,wrappers,builder,span_draw,center,instrumented,rest,audit_main)))
  args[3]=str(audit_src);args.append('-I'+str(ROOT/'source'))
 subprocess.run(args,env=env,check=True);results.append(subprocess.check_output([str(exe)],env=env))
old=results[0].split();new=results[1].split();direct=results[2].split()
assert new[:4]==direct[:4],results
assert results[3].split()==direct,results
assert int(new[4])>0 and int(direct[4])==0,results
assert old[:3]==new[:3],results
assert int(new[3]) < int(old[3]), results
print(f"Coverage sqrt calls: {int(old[3])} -> {int(new[3])}; host correctness check, not a PS2 speed measurement")
print('PASS: 2400 actual paired scenarios plus exact-fit/overflow/full/fallback packets; old/reuse/direct/audited builders, balanced coverage/geometry timers, bit-identical complete AD streams, packet boundaries, transfer barriers, counters; 3..24 vertices, brush/spans, winding/debug/degenerate faces, absent lighting and cache lifecycle')

