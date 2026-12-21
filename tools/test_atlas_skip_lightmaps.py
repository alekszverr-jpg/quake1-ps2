"""Compare actual atlas preflight/finalization gates with and without payloads."""
import argparse
import os
from pathlib import Path
import re
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t uint32;
#define PS2_GS_WORLD_SURFACE_ATLAS
#define PS2_GS_LIGHTMAP_CACHE
#define PS2_GS_LIGHTMAP_ALIGNED_STAGE
#define PS2_GS_DYNAMIC_LIGHTMAPS
#define GS_TEXTURE_CACHE_SLOTS 24
#define GS_LIGHTMAP_CACHE_SLOTS 8
#define GS_WORLD_SURFACE_ATLAS_WIDTH 256
#define GS_WORLD_SURFACE_ATLAS_HEIGHT 256
#define GS_WORLD_LIGHTMAP_STAGE_TEXELS 2048
typedef struct {
 const void *key, *lightmap_surface;
 const unsigned char *texture_pixels, *lightmap_samples;
 const uint32 *lightmap_staged;
 int texture_width,texture_height,atlas_source_width,atlas_source_height,atlas_x,atlas_y;
 int lightmap_width,lightmap_height,lightmap_dynamic,ambient_light,lightmap_scales[4];
} gs_world_batch_surface_t;
static gs_world_batch_surface_t world_batch[4];
static int world_batch_count, texture_cache_ready, lightmap_cache_ready;
static int lightmap_cache_slot_count=8, world_surface_atlas_ready,world_surface_atlas_used_height;
static unsigned char world_surface_atlas_pixels[256*256], samples;
static uint32 world_lightmap_stage[2048], lightmap_rgba[1024];
static int atlas_ok, builds;
/* STATS */
static int build_world_surface_atlas(void) { return atlas_ok; }
static void build_lightmap_probe(gs_world_batch_surface_t *s) {
 int i; builds++;
 for(i=0;i<s->lightmap_width*s->lightmap_height;i++) lightmap_rgba[i]=0x12345678u+i;
}
/* FUNCTIONS */
static void reset(void) {
 int i; memset(&texture_stats,0,sizeof(texture_stats)); memset(world_batch,0,sizeof(world_batch));
 builds=0; world_batch_count=2; atlas_ok=texture_cache_ready=lightmap_cache_ready=1;
 world_surface_atlas_ready=1;world_surface_atlas_used_height=16;
 texture_stats.world_candidates=texture_stats.world_queued=texture_stats.world_depth_queued=2;
 for(i=0;i<2;i++) {
  gs_world_batch_surface_t *s=&world_batch[i];
  s->key=world_surface_atlas_pixels; s->texture_pixels=world_surface_atlas_pixels;
  s->texture_width=s->texture_height=256;s->atlas_x=s->atlas_y=1;
  s->atlas_source_width=s->atlas_source_height=8;
  s->lightmap_width=s->lightmap_height=7;s->lightmap_samples=&samples;
  s->lightmap_surface=s;
 }
}
static int run(int scenario) {
 reset();
 switch(scenario) {
 case 1: texture_cache_ready=0;break;
 case 2: lightmap_cache_ready=0;break;
 case 3: atlas_ok=0;break;
 case 4: world_batch[1].atlas_x=0;break;
 case 5: world_batch[1].atlas_source_width=256;break;
 case 6: world_batch[1].key=NULL;break;
 case 7: world_batch[1].lightmap_samples=NULL;world_batch[1].lightmap_surface=NULL;break;
 case 8: world_batch[1].lightmap_width=33;break;
 case 9: world_batch[1].lightmap_height=0;break;
 case 10: world_batch[1].lightmap_dynamic=1;world_batch[1].lightmap_surface=NULL;break;
 case 11: world_batch_count=3;world_batch[0].lightmap_width=world_batch[0].lightmap_height=32;
  world_batch[1]=world_batch[0];world_batch[2]=world_batch[0];
  texture_stats.world_candidates=texture_stats.world_queued=texture_stats.world_depth_queued=3;break;
 case 12: world_surface_atlas_ready=0;break;
 case 13: world_surface_atlas_used_height=257;break;
 case 14: texture_stats.world_dropped=1;break;
 case 15: texture_stats.world_rejected=1;break;
 case 16: texture_stats.world_depth_skipped=1;break;
 case 17: texture_stats.world_queued=1;break;
 case 18: texture_stats.world_candidates=0;break;
 case 19: world_batch[0].lightmap_samples=NULL;break; /* ambient-only is legal */
 }
 PS2_GS_WorldFrameFinalize();
#ifdef PS2_GS_ATLAS_SKIP_LIGHTMAPS
 assert(builds==0);
 assert(texture_stats.world_stage_lightmap_texels==0);
 assert(texture_stats.world_plan_lightmap_uploads==0);
 assert(texture_stats.world_replay_lightmap_texels==0);
#endif
 if(scenario==0 || scenario==19) {
  assert(texture_stats.world_frame_ready==1);
#ifndef PS2_GS_ATLAS_SKIP_LIGHTMAPS
  assert(builds==2 && texture_stats.world_stage_lightmap_texels==101);
#endif
 } else assert(texture_stats.world_frame_ready==0);
 printf("%d %d %d %d\n",scenario,texture_stats.world_frame_ready,
  texture_stats.world_frame_reason,texture_stats.world_preflight_reason);
 return 0;
}
int main(void) { int i;for(i=0;i<20;i++)run(i);return 0; }
'''

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    source = (ROOT / 'source/ps2_gs.c').read_text()
    signatures = ['static int lightmap_surface_eligible(', 'static const void *lightmap_surface_key(',
                  'static int PS2_GS_WorldResourcePreflight(', 'static int PS2_GS_WorldResourceResidency(',
                  'void PS2_GS_WorldFrameFinalize(']
    functions = '\n'.join(function(source, sig) for sig in signatures)
    fields = sorted(set(re.findall(r'texture_stats\.(\w+)', functions)))
    stats = 'static struct { int ' + ','.join(fields) + '; } texture_stats;'
    harness = HARNESS.replace('/* STATS */', stats).replace('/* FUNCTIONS */', functions)
    out = ROOT / 'build/test-atlas-skip-lightmaps'
    out.mkdir(parents=True, exist_ok=True)
    c = out / 'test.c'
    c.write_text(harness)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    results = []
    for skip in (False, True):
        exe = out / ('skip.exe' if skip else 'legacy.exe')
        flags = ['-DPS2_GS_ATLAS_SKIP_LIGHTMAPS'] if skip else []
        subprocess.run([args.cc, '-std=c99', '-O2', *flags, str(c), '-o', str(exe)], check=True, env=env)
        results.append(subprocess.check_output([str(exe)], env=env))
    assert results[0] == results[1], 'atlas acceptance/rejection changed'
    print('PASS: 20 atlas/source/capacity/ownership scenarios agree; skipped mode builds no lightmap pixels')

if __name__ == '__main__':
    main()
