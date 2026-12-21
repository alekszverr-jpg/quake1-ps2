"""Host test of actual A158G capture acceptance and Software colour removal."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef unsigned char byte;
#define PS2_VIEWMODEL_OVERLAY_WIDTH 32
static byte buffer[40 * 16], saved[40 * 16];
static byte viewmodel_before[32 * 16], viewmodel_pixels[32 * 16], viewmodel_mask[32 * 16];
static struct { int width, height, rowbytes; byte *buffer; } vid = {32,16,40,buffer};
static int key_game = 1, key_dest, r_dowarp, viewmodel_overlay_active;
static int viewmodel_capture_complete, viewmodel_gs_colour_owner, world_ready;
static int alias_probe_frame_failed, alias_probe_model_count, alias_probe_triangle_count;
static struct { int is_viewmodel, first_triangle; } alias_probe_models[2];
static int PS2_GS_WorldFrameColourReady(void) { return world_ready; }
/* FUNCTIONS */
int main(void) {
    int bits, x, y;
    for (bits = 0; bits < 256; ++bits) {
        int success = !!(bits & 1);
        alias_probe_frame_failed = !!(bits & 2);
        alias_probe_model_count = (bits & 4) ? 1 : 0;
        alias_probe_models[0].is_viewmodel = !!(bits & 8);
        alias_probe_models[0].first_triangle = 3;
        alias_probe_triangle_count = (bits & 16) ? 5 : 3;
        key_dest = (bits & 32) ? key_game : 0;
        r_dowarp = !!(bits & 64);
        world_ready = !!(bits & 128);
        viewmodel_overlay_active = 1;
        memset(buffer, 9, sizeof(buffer));
        memset(viewmodel_before, 7, sizeof(viewmodel_before));
        memset(viewmodel_pixels, 4, sizeof(viewmodel_pixels));
        memset(viewmodel_mask, 0, sizeof(viewmodel_mask));
        for (y = 0; y < 16; ++y) for (x = 0; x < 32; x += 2) {
            viewmodel_mask[y * 32 + x] = 1;
            buffer[y * 40 + x] = 4;
        }
        buffer[0] = 6; /* A later non-weapon write must survive. */
        memcpy(saved, buffer, sizeof(buffer));
        PS2_GS_ViewModelCaptureComplete(success);
        VID_PS2_ViewModelResolveColour();
        int expected = success && !alias_probe_frame_failed && alias_probe_model_count &&
            alias_probe_models[0].is_viewmodel && (alias_probe_triangle_count > 3) &&
            key_dest == key_game && !r_dowarp && world_ready;
        assert(PS2_GS_ViewModelGSColourOwner() == expected);
        for (y = 0; y < 16; ++y) for (x = 0; x < 40; ++x) {
            int restore = expected && x < 32 && x % 2 == 0 && (x || y);
            assert(buffer[y * 40 + x] == (restore ? 7 : saved[y * 40 + x]));
        }
        /* An absent weapon overlay must clear the owner on resolution. */
        viewmodel_overlay_active = 0;
        VID_PS2_ViewModelResolveColour();
        assert(!PS2_GS_ViewModelGSColourOwner());
    }
    puts("PASS: 256 ownership/fallback combinations, padded rows and later pixel writes");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    gs = (ROOT / 'source/ps2_gs.c').read_text()
    vid = (ROOT / 'source/vid_ps2.c').read_text()
    bodies = '\n'.join(function(gs, signature) for signature in [
        'void PS2_GS_ViewModelCaptureComplete(int success)',
        'int PS2_GS_ViewModelResolveOwner(int eligible)',
        'int PS2_GS_ViewModelGSColourOwner(void)',
    ]) + '\n' + function(vid, 'void VID_PS2_ViewModelResolveColour(void)')
    out = ROOT / 'build/test-viewmodel-single-color'
    out.mkdir(parents=True, exist_ok=True)
    source = out / 'test.c'
    source.write_text(HARNESS.replace('/* FUNCTIONS */', bodies))
    exe = out / ('test.exe' if os.name == 'nt' else 'test')
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    subprocess.run([args.cc, '-std=c99', '-O2', str(source), '-o', str(exe)],
                   check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)


if __name__ == '__main__':
    main()
