"""Compare A321R resource admission and diagnostics against A320G."""
import os
import runpy
import subprocess
from pathlib import Path

from test_viewmodel_full_capture import function

root = Path(__file__).resolve().parents[1]
module = runpy.run_path(str(root / "tools/test_lightmap_upload_once.py"))
source = module["s"]
code = module["c"].split("static void setup(")[0]
preflight = function(source, "static int PS2_GS_WorldResourcePreflight(")
residency = function(source, "static int PS2_GS_WorldResourceResidency(")
index = source[source.index("#define GS_WORLD_GROUP_HASH_SIZE"):
               source.index("\n#endif\n#ifdef PS2_GS_WORLD_SURFACE_CACHE",
                            source.index("#define GS_WORLD_GROUP_HASH_SIZE"))]
lane = source[source.index("static int texture_dimensions_supported("):
              source.index("\n#endif", source.index("static int texture_dimensions_supported("))]
code = code.replace("#define PS2_GS_LIGHTMAP_CACHE", """#define PS2_GS_LIGHTMAP_CACHE
#define PS2_GS_LIGHTMAP_UPLOAD_ONCE
#define PS2_GS_WIDE_TEXTURE_SLOT
#define PS2_GS_DYNAMIC_LIGHTMAPS
#define PS2_GS_WORLD_BATCH_MAX_SURFACES 800""")
code = code.replace(preflight, lane + "\n" + index + "\n" +
                    preflight.replace("PS2_GS_WorldResourcePreflight", "reference_preflight"))
code = code.replace(residency,
                    residency.replace("PS2_GS_WorldResourceResidency", "reference_residency") +
                    "\n#define PS2_A321R\n" + preflight + "\n" + residency)
code += r"""
static unsigned seed=231;
static unsigned rnd(void){seed=seed*1664525u+1013904223u;return seed;}
static uint32 stage_ref[GS_WORLD_LIGHTMAP_STAGE_TEXELS];
int main(void){
 for(int test=0;test<1200;test++){
  world_batch_count=1+rnd()%800;
  lightmap_cache_ready=texture_cache_ready=1;
  lightmap_cache_slot_count=1+rnd()%8;
  lightmap_cache[0].address=8192;
  for(int i=0;i<world_batch_count;i++){
   gs_world_batch_surface_t *p=&world_batch[i];
   memset(p,0,sizeof(*p));
   p->key=(void*)(uintptr_t)(1+16*(rnd()%(1+test%93)));
   p->texture_pixels=(const unsigned char*)1;
   p->texture_width=(rnd()%6==0)?512:64;
   p->texture_height=128;
   p->lightmap_surface=(void*)(uintptr_t)(1+rnd()%(1+test%67));
   p->lightmap_width=1+rnd()%17;
   p->lightmap_height=1+rnd()%17;
   p->lightmap_dynamic=rnd()%7==0;
   p->ambient_light=rnd()%22;
   p->lightmap_scales[0]=rnd()%256;
  }
  gs_world_batch_surface_t *bad=&world_batch[world_batch_count/2];
  if(test%13==0) bad->texture_width=513;
  if(test%17==0) bad->lightmap_width=33;
  if(test%19==0) bad->lightmap_surface=NULL;
  if(test%23==0) bad->key=NULL;
  memset(&texture_stats,0,sizeof(texture_stats));
  memset(world_lightmap_stage,0,sizeof(world_lightmap_stage));
  int a=reference_preflight();
  if(a)a=reference_residency();
  ps2_gs_texture_stats_t expected=texture_stats;
  memcpy(stage_ref,world_lightmap_stage,sizeof(stage_ref));
  memset(&texture_stats,0,sizeof(texture_stats));
  memset(world_lightmap_stage,0,sizeof(world_lightmap_stage));
  int b=PS2_GS_WorldResourcePreflight();
  if(b)b=PS2_GS_WorldResourceResidency();
  assert(a==b);
  assert(!memcmp(&expected,&texture_stats,sizeof(expected)));
  assert(!memcmp(stage_ref,world_lightmap_stage,sizeof(stage_ref)));
 }
 puts("PASS: 1200 preflight/residency comparisons, exact diagnostics and staged pixels");
}
"""
out = root / "build/test-a321r-preflight"
out.mkdir(exist_ok=True)
cfile = out / "test.c"
cfile.write_text(code)
cc = Path("C:/msys64/mingw64/bin/gcc.exe")
env = dict(os.environ, PATH=str(cc.parent) + os.pathsep + os.environ["PATH"])
exe = out / "test.exe"
subprocess.run([cc, "-O2", "-std=c99", cfile, "-o", exe], env=env, check=True)
subprocess.run([exe], env=env, check=True)
