"""Verify texel-centre UV correction changes only UV register values in actual alias packets."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]


def macro(source, name):
    lines = source.splitlines()
    start = next(i for i, line in enumerate(lines) if line.startswith('#define ' + name + '('))
    end = start
    while lines[end].rstrip().endswith('\\'):
        end += 1
    return '\n'.join(lines[start:end + 1])


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef uint64_t uint64;
typedef uint64_t u64;
typedef uint32_t uint32;
typedef uint16_t uint16;
#define PS2_GS_ALIAS_LIGHTING_FIX
#define GS_DMA_PACKET_ITEMS CAPACITY
#define GS_VIEWMODEL_PACKET_TRIANGLES (GS_DMA_PACKET_ITEMS / 9)
#define GIF_AD 14
/* MACROS */
DECLARE_GS_PACKET(gs_dma_buf,GS_DMA_PACKET_ITEMS);
static uint64 digest;
static int packets, geometry_packets, max_writes, viewmodel_geometry_packets, alias_geometry_packets;
static void send_packet(void) {
    int i, loops = gs_dma_buf[0] & 0x7fff;
    assert(loops > 0 && loops <= GS_DMA_PACKET_ITEMS);
    assert(gs_dma_buf_cur == 2 * (loops + 1));
    assert(gs_dma_buf_dma_size == loops + 1);
    assert((gs_dma_buf[0] >> 15 & 1) == 1); /* EOP */
    assert((gs_dma_buf[0] >> 60) == 1 && gs_dma_buf[1] == GIF_AD);
    if (loops > max_writes) max_writes = loops;
    ++packets;
    if (loops % 9 == 0) ++geometry_packets;
    for (i = 2; i < gs_dma_buf_cur; ++i) {
        uint64 value = gs_dma_buf[i];
        if ((i % 2 == 0) && gs_dma_buf[i + 1] == 12) { /* uv register */
#ifdef PS2_GS_ALIAS_TEXEL_CENTER
            assert((value & 15) == 8 && ((value >> 16) & 15) == 8);
            value -= 8 | ((uint64)8 << 16);
#else
            assert((value & 15) == 0 && ((value >> 16) & 15) == 0);
#endif
        }
        digest ^= value; digest *= 1099511628211ULL;
    }
}
#define SEND_GS_PACKET(NAME) send_packet()
/* FLUSH */
enum {frame_1,xyoffset_1,scissor_1,zbuf_1,test_1,texflush,texclut,tex1_1,tex0_1,clamp_1,prim,rgbaq,uv,xyz2};
#define GS_FRAME(...) 1
#define GS_XYOFFSET(...) 2
#define GS_SCISSOR(...) 3
#define GS_SET_ZBUF(...) 4
#define GS_SET_TEST(...) 5
#define GS_SET_TEXFLUSH(...) 6
#define GS_SET_TEXCLUT(...) 7
#define GS_SET_TEX1(...) 8
#define GS_SET_TEX0(...) 9
#define GS_SET_CLAMP(...) 10
#define GS_PRIM(...) 11
#define GS_PSM_8 0
typedef struct { const void *skin_pixels; int skin_width,skin_height,is_viewmodel; } gs_alias_probe_model_t;
typedef struct { float x,y,s,t; int light,inverse_z; } vertex_t;
static gs_alias_probe_model_t alias_probe_models[4];
static vertex_t alias_probe_vertices[4096 * 3];
static int alias_probe_viewmodel[4096], alias_probe_model_index[4096];
static int alias_probe_triangle_count, alias_probe_model_count, alias_texture_ready = 1;
static int frame_buffer[2],draw_buffer,frame_width,frame_psm,max_x,max_y,depth_buffer,alias_texture;
static unsigned char alias_texture_upload_data[64 * 64], skin[64 * 64];
static int alias_texture_extent(int a,int b) { return a > b ? a : b; }
static uint32 alias_depth(int z,int vm) { return z; }
static void clear_world_depth(void) {}
static void upload_image(int a,int b,int c,int w,int h,void *p,int bytes) {
    /* A preceding geometry packet must be fully flushed before skin reuse. */
    assert(gs_dma_buf_cur == 2 * gs_dma_buf_dma_size);
}
/* PASS */
int main(void) {
    int counts[] = {0,1,17,18,27,28,29,56,57,4096};
    int n,pass,mode,i,j;
    for(n=0;n<10;++n) for(mode=0;mode<2;++mode) for(pass=0;pass<2;++pass) {
        int expected_triangles = 0, expected_batches = 0;
        int per_model[4] = {0,0,0,0};
        alias_probe_model_count = 4;
        alias_probe_triangle_count = counts[n];
        for(i=0;i<4;++i) {
            alias_probe_models[i] = (gs_alias_probe_model_t){skin,64,64,i >= 2};
        }
        for(i=0;i<counts[n];++i) {
            int model = mode ? i%4 : 2;
            alias_probe_model_index[i] = model;
            alias_probe_viewmodel[i] = model >= 2;
            if ((model >= 2) == pass) { ++expected_triangles; ++per_model[model]; }
            for(j=0;j<3;++j) alias_probe_vertices[i*3+j] = (vertex_t){
                (i*3+j)%640,(i+j)%200,((i+j)%256)*65536.0f,
                ((i*2+j)%128)*65536.0f,((i+j)%64)<<8,1000+i*3+j};
        }
        for(i=0;i<4;++i) expected_batches +=
            (per_model[i]+GS_VIEWMODEL_PACKET_TRIANGLES-1)/GS_VIEWMODEL_PACKET_TRIANGLES;
        digest=1469598103934665603ULL;
        packets=geometry_packets=max_writes=viewmodel_geometry_packets=alias_geometry_packets=0;
        PS2_GS_AliasDirectDrawPass(pass);
#ifdef PS2_GS_ALIAS_PACKET_BATCH
        assert(geometry_packets == expected_batches);
        assert(alias_geometry_packets == (pass ? 0 : expected_batches));
        assert(viewmodel_geometry_packets == (pass ? expected_batches : 0));
#elif defined(PS2_GS_VIEWMODEL_PACKET_BATCH)
        assert(geometry_packets == (pass ? expected_batches : expected_triangles));
        assert(viewmodel_geometry_packets == (pass ? expected_batches : 0));
#else
        assert(geometry_packets == expected_triangles);
#endif
        printf("%i %i %i %llu\n",counts[n],mode,pass,(unsigned long long)digest);
    }
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    header = (ROOT / 'source/ps2_gs.h').read_text()
    sdk = (ROOT / '.cache/ps2dev/ps2sdk/common/include/gs_gp.h').read_text()
    macros = '\n'.join(macro(header, name) for name in ['DECLARE_GS_PACKET',
        'BEGIN_GS_PACKET', 'GIF_TAG', 'GIF_TAG_AD', 'GIF_DATA_AD', 'GS_RGBAQ', 'GS_XYZ2'])
    macros += '\n' + macro(sdk, 'GS_SET_UV')
    gs = (ROOT / 'source/ps2_gs.c').read_text()
    source = HARNESS.replace('/* MACROS */', macros).replace('/* FLUSH */',
        function(gs, 'static void flush_alias_triangle_packet(int triangles, int viewmodel_pass)'))
    source = source.replace('/* PASS */', function(gs, 'static void PS2_GS_AliasDirectDrawPass(int viewmodel_pass)'))
    out = ROOT / 'build/test-alias-texel-center'
    out.mkdir(parents=True, exist_ok=True)
    c = out / 'test.c'
    c.write_text(source)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    for capacity in [160,256]:
        outputs = []
        for batch in ['baseline', 'center']:
            exe = out / (f'test-{capacity}-{batch}' + ('.exe' if os.name == 'nt' else ''))
            defines = ['-DPS2_GS_VIEWMODEL_PACKET_BATCH', '-DPS2_GS_ALIAS_PACKET_BATCH']
            if batch == 'center':
                defines.append('-DPS2_GS_ALIAS_TEXEL_CENTER')
            subprocess.run([args.cc,'-std=c11','-O2',f'-DCAPACITY={capacity}',*defines,
                            str(c),'-o',str(exe)],check=True,env=env)
            outputs.append(subprocess.check_output([str(exe)],env=env,text=True))
        assert outputs[0] == outputs[1], 'Non-UV state/geometry changed'
        print(f'PASS: capacity {capacity}, 40 weapon/entity cases: UV +8, all other packet state identical')


if __name__ == '__main__':
    main()
