"""Host regression for actual weapon capture and tiled submission functions."""
import argparse
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def function(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef unsigned char byte;
typedef uint32_t uint32;
#define BASEWIDTH TEST_WIDTH
#define BASEHEIGHT 224
#define PS2_GS_VIEWMODEL_OVERLAY_SPARSE
#define PS2_GS_ALIAS_WRITE_MASK
/* DIMENSIONS */
static byte viewmodel_mask[PS2_VIEWMODEL_OVERLAY_WIDTH * PS2_VIEWMODEL_OVERLAY_HEIGHT];
static byte viewmodel_pixels[sizeof(viewmodel_mask)], entity_before[BASEWIDTH * BASEHEIGHT];
static byte framebuffer[BASEWIDTH * BASEHEIGHT], *ps2_alias_write_mask;
static int viewmodel_capture_x, viewmodel_capture_y, viewmodel_overlay_active;
static int viewmodel_write_previous_min, viewmodel_write_previous_max = -1;
static int viewmodel_mask_previous_min, viewmodel_mask_previous_max = -1;
static int ps2_alias_write_min, ps2_alias_write_max, ps2_alias_write_bounds_active;
static struct { int width, height, rowbytes; byte *buffer; } vid =
    {BASEWIDTH, BASEHEIGHT, BASEWIDTH, framebuffer};
static int sb_lines = 24;
/* CAPTURE */
static uint32 rgba[BASEWIDTH * BASEHEIGHT], result[BASEWIDTH * BASEHEIGHT];
static const uint32 *viewmodel_overlay_data = rgba;
static uint32 viewmodel_upload_data[256 * 128], *uploaded;
static int viewmodel_overlay_width = BASEWIDTH, viewmodel_overlay_height = BASEHEIGHT;
static int viewmodel_overlay_x, viewmodel_overlay_y, viewmodel_texture;
static int viewmodel_texture_stride = BASEWIDTH >= 640 ? 256 : 128;
static int uploads, uploaded_w, uploaded_h;
#define GS_PSM_32 0
static void upload_image(int address, int stride, int psm, int w, int h, void *data, int bytes) {
    assert(w <= stride && h <= 128 && bytes <= sizeof(viewmodel_upload_data));
    assert(bytes == w * h * 4);
    uploaded = data; uploaded_w = w; uploaded_h = h; ++uploads;
}
static void draw_viewmodel_overlay_tile(int x, int y, int w, int h) {
    int row, col;
    assert(w == uploaded_w && h == uploaded_h);
    assert(x >= 0 && y >= 0 && x + w <= BASEWIDTH && y + h <= BASEHEIGHT);
    for (row = 0; row < h; ++row) for (col = 0; col < w; ++col)
        result[(y + row) * BASEWIDTH + x + col] = uploaded[row * w + col];
}
/* TILES */
static void pixel(int x, int y) {
    int offset = y * BASEWIDTH + x;
    framebuffer[offset] = 37;
    ps2_alias_write_mask[offset] = 1;
    if (offset < ps2_alias_write_min) ps2_alias_write_min = offset;
    if (offset > ps2_alias_write_max) ps2_alias_write_max = offset;
}
int main(void) {
    int x, y, i, total = 0;
    VID_PS2_ViewModelCaptureBegin();
    /* Every visible pixel: includes old rectangle boundaries and all corners. */
    for (y = 0; y < BASEHEIGHT; ++y) for (x = 0; x < BASEWIDTH; ++x) pixel(x, y);
    VID_PS2_ViewModelCaptureEnd();
    for (i = 0; i < sizeof(viewmodel_mask); ++i) total += viewmodel_mask[i];
    assert(total == sizeof(viewmodel_mask));
#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE
    assert(total == BASEWIDTH * BASEHEIGHT);
    assert(viewmodel_capture_x == 0 && viewmodel_capture_y == 0);
    for (i = 0; i < BASEWIDTH * BASEHEIGHT; ++i) rgba[i] = 0x80000000u | (i + 1);
    draw_viewmodel_overlay();
    assert(memcmp(rgba, result, sizeof(rgba)) == 0);
    assert(uploads == 6);
    /* Empty tiles are skipped; the old left/right cut points remain visible. */
    memset(rgba, 0, sizeof(rgba)); memset(result, 0, sizeof(result)); uploads = 0;
    rgba[3 * BASEWIDTH + 1] = 0x80001234u;
    draw_viewmodel_overlay();
    assert(uploads == 1 && memcmp(rgba, result, sizeof(rgba)) == 0);
#else
    assert(total < BASEWIDTH * BASEHEIGHT); /* A155C reproduces fixed crop. */
#endif
    VID_PS2_ViewModelCaptureBegin(); VID_PS2_ViewModelCaptureEnd();
    assert(!viewmodel_overlay_active);
    for (i = 0; i < sizeof(viewmodel_mask); ++i) assert(!viewmodel_mask[i]);
    puts("PASS: capture bounds, mask clearing, tile payload/placement");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    vid = (ROOT / 'source/vid_ps2.c').read_text()
    gs = (ROOT / 'source/ps2_gs.c').read_text()
    dimensions = vid[vid.index('#ifdef PS2_GS_VIEWMODEL_FULL_CAPTURE'):
                     vid.index('static byte viewmodel_before')]
    capture = '\n'.join(function(vid, 'void ' + name + '(void)') for name in
                        ['VID_PS2_ViewModelCaptureBegin', 'VID_PS2_ViewModelCaptureEnd'])
    tiles = function(gs, 'static void draw_viewmodel_overlay(void)')
    source = HARNESS.replace('/* DIMENSIONS */', dimensions).replace(
        '/* CAPTURE */', capture).replace('/* TILES */', tiles)
    out = ROOT / 'build/test-viewmodel-full-capture'
    out.mkdir(parents=True, exist_ok=True)
    c = out / 'test.c'
    c.write_text(source)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    for width in [320, 640]:
        for fix in [False, True]:
            label = f'{"A156F" if fix else "A155C-reproduction"}-{width}'
            exe = out / (label + ('.exe' if os.name == 'nt' else ''))
            defines = ['-DPS2_GS_VIEWMODEL_FULL_CAPTURE'] if fix else []
            subprocess.run([args.cc, '-std=c99', '-O2', f'-DTEST_WIDTH={width}',
                            *defines, str(c), '-o', str(exe)], check=True, env=env)
            print(label, flush=True)
            subprocess.run([str(exe)], check=True, env=env)


if __name__ == '__main__':
    main()
