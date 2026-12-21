"""A243G production sync instrumentation and both result screens on native path."""
from pathlib import Path
import os, subprocess, re
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];out=R/'build/test-native-gs';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(R/'tools/test_gs_sync_profile.py')],check=True,env=env)
subprocess.run(['python',str(R/'tools/test_gs_transfer_profile.py')],check=True,env=env)
code=(R/'build/test-gs-sync-profile/test.c').read_text()
code=code.replace('#define PS2_GS_SYNC_PROFILE','#define PS2_GS_SYNC_PROFILE\n#define PS2_NATIVE_GS_PROFILE\n#define PS2_WORLD_SCAN_BYPASS')
code=code.replace('static unsigned bench_frame_samples=2901;','static unsigned bench_frame_samples=2901;\nstatic unsigned bench_world_scan_counts[3]={2901,0,0};')
code=code.replace('drawn==17','drawn==18').replace('"A224D"','"A243G / NATIVE GS SYNC"')
code=re.sub(r'texts\[(15|16)\]',lambda m:f'texts[{int(m[1])+1}]',code)
code=code.replace('assert(strstr(texts[1],','assert(!strcmp(texts[8],"WORLD DIRECT 2901 EARLY 0 LATE 0"));\n assert(strstr(texts[1],',1)
(out/'sync.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2',str(out/'sync.c'),'-o',str(out/'sync.exe')],check=True,env=env)
subprocess.run([str(out/'sync.exe')],check=True,env=env)
subprocess.run(['python',str(R/'tools/test_native_stage_profile.py')],check=True,env=env)
code=(R/'build/test-native-stage/profile.c').read_text().split('int main(void)')[0]
code=code.replace('#define PS2_NATIVE_STAGE_PROFILE','#define PS2_NATIVE_GS_PROFILE\n#define PS2_GS_PROFILE\n#include "ps2_gs_profile.h"')
code=code.replace('static int rows,title,samples,zrow;', '''static int rows,title,samples,zrow;
double ps2_gp_current[GP_BUCKETS],ps2_gp_seconds[GP_BUCKETS];
unsigned ps2_gp_flags[GP_COUNTS],ps2_gp_counts[GP_COUNTS];
static double bench_gp_seconds[GP_BUCKETS];static unsigned bench_gp_counts[GP_COUNTS];
static int drawn,dx[32],dy[32],dw[32];
''')
code=code.replace(function(code,'static void Draw_String(int x,int y,const char *s)'),r'''
static void Draw_String(int x,int y,const char *s){
 int w=strlen(s)*8;
 assert(x>=0 && y>=0 && y+8<=224 && x+w<=640 && drawn<32);
 for(int i=0;i<drawn;i++)assert(x+w<=dx[i] || dx[i]+dw[i]<=x || y+8<=dy[i] || dy[i]+8<=y);
 dx[drawn]=x;dy[drawn]=y;dw[drawn++]=w;
 if(y==32){assert(strstr(s,"A243G / NATIVE GS PASSES"));title++;}
 if(y==136){assert(strstr(s,"Samples 4  GS 4  GS water 0  SW 0  Warp 0  Held 0"));samples++;}
 if(y==144){assert(!strcmp(s,"WORLD DIRECT 4 EARLY 0 LATE 0"));zrow++;}
 if(y>=152){
  static const char *names[11]={"Base upload/draw","World","Water tile/RGBA","Water upload","Water draw","Entities/masks/weapon","HUD/metrics overlays","GS finish wait","Present rest","Texture transfers","GS TOTAL"};
  int i=(x==16?0:6)+(y-152)/12;char expected[100];
  snprintf(expected,sizeof(expected),"%s: %.3f",names[i],(double)(i+1));assert(!strcmp(s,expected));rows++;
 }
}
''')
code=code.replace('#define PS2_NATIVE_GS_PROFILE','#define PS2_NATIVE_GS_PROFILE\n#define PS2_BENCHMARK_NO_VSYNC')
code+=r'''
int main(void){
 for(int i=0;i<GP_BUCKETS;i++)bench_gp_seconds[i]=.004*(i+1);
 bench_gp_counts[GP_DIRECT]=4;bench_world_scan_counts[0]=4;bench_world_scan_counts[1]=bench_world_scan_counts[2]=0;
 assert(CL_PS2_DrawBenchmarkResults());assert(rows==11 && title==1 && samples==1 && zrow==1 && drawn==20);
 puts("PASS: all eleven native GS pass rows/values, ownership counts, A243G title and nonoverlapping 640x224 screen");
}
'''
(out/'passes.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(R/'source'),str(out/'passes.c'),'-o',str(out/'passes.exe')],check=True,env=env)
subprocess.run([str(out/'passes.exe')],check=True,env=env)

# Evaluate the actual restrictive build conditions: new read-only GS combination
# is allowed, but the former diagnostic restrictions remain for other builds.
import ast
from types import SimpleNamespace
class Flags(SimpleNamespace):
 def __getattr__(self,name):return False
tree=ast.parse((R/'tools/build.py').read_text())
messages=["--world-depth-defer uses the A232S", "--alias-native-depth-audit excludes", "--alias-model-reuse uses the A220D"]
for prefix in messages:
 guards=[]
 for node in ast.walk(tree):
  if isinstance(node,ast.If):
   for child in node.body:
    if isinstance(child,ast.Raise) and isinstance(child.exc,ast.Call) and child.exc.args and isinstance(child.exc.args[0],ast.Constant) and str(child.exc.args[0].value).startswith(prefix):guards.append(node.test)
 assert len(guards)==1
 expr=compile(ast.Expression(guards[0]),'<actual build guard>','eval')
 flags=Flags(native_gs_profile=True,gs_profile=True,gs_sync_profile=True)
 assert not eval(expr,{'args':flags})
 flags.native_gs_profile=False;assert eval(expr,{'args':flags})
 flags.native_gs_profile=True
 # Existing unrelated geometry/timer experiments stay excluded.
 name='world_depth_profile' if prefix.startswith('--world-depth') else 'alias_z_prefix_skip' if prefix.startswith('--alias-native') else 'alias_mask_batch'
 setattr(flags,name,True);assert eval(expr,{'args':flags})
print('PASS: actual scoped build compatibility; older GS combinations and unrelated experiments remain excluded')
