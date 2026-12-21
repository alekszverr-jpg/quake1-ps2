"""Verify actual timedemo pacing and GS completion policy on the host."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
typedef int qboolean;
typedef uint64_t uint64;
#define true 1
#define false 0
static struct { int timedemo; } cls;
static struct { float value; } host_framerate;
static double realtime, oldrealtime, host_frametime;
static volatile uint64 csr;
#define CSR (&csr)
#define finish 0x61
static int stage, sends, finishes, vsyncs;
static void packet_begin(void) { assert(csr == 2 && stage == 0); stage = 1; }
static void packet_tag(int count) { assert(stage == 1 && count == 1); stage = 2; }
static void packet_data(int reg, int value) {
 assert(stage == 2 && reg == finish && value == 0); stage = 3;
}
static void packet_send(void) { assert(stage == 3); stage = 4; sends++; }
#define BEGIN_GS_PACKET(buf) packet_begin()
#define GIF_TAG_AD(buf,count,eop,pre,prim,flg) packet_tag(count)
#define GIF_DATA_AD(buf,reg,value) packet_data(reg,value)
#define SEND_GS_PACKET(buf) packet_send()
static void draw_wait_finish(void) {
 assert(stage == 4); finishes++; stage = 0; csr = 0;
}
static void graph_wait_vsync(void) { assert(stage == 0); vsyncs++; }
/* TIMEDEMO */
/* FILTER */
/* PRESENT */
int main(void) {
 cls.timedemo = 0;
 assert(!Host_FilterTime(0.001f));
 GS_WaitForPresent();
 assert(vsyncs == 1 && sends == 0 && finishes == 0);
 cls.timedemo = 1;
 assert(Host_FilterTime(0.001f)); /* stock 72 FPS cap is bypassed */
 GS_WaitForPresent();
 GS_WaitForPresent();
#ifdef PS2_BENCHMARK_NO_VSYNC
 assert(CL_PS2_TimedemoUncapped());
 assert(vsyncs == 1 && sends == 2 && finishes == 2);
#else
 assert(vsyncs == 3 && sends == 0 && finishes == 0);
#endif
 cls.timedemo = 0; /* completion/cancellation restores display pacing */
 GS_WaitForPresent();
#ifdef PS2_BENCHMARK_NO_VSYNC
 assert(!CL_PS2_TimedemoUncapped());
 assert(vsyncs == 2 && sends == 2 && finishes == 2);
#else
 assert(vsyncs == 4 && sends == 0 && finishes == 0);
#endif
 puts("PASS: timedemo FPS cap bypass, GS FINISH ordering, VSync restoration");
 return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    gs = (ROOT / 'source/ps2_gs.c').read_text()
    demo = (ROOT / 'source/cl_demo.c').read_text()
    host = (ROOT / 'source/host.c').read_text()
    for signature in ('void put_image(', 'void put_image8('):
        assert 'GS_WaitForPresent();' in function(gs, signature)
    harness = HARNESS.replace('/* TIMEDEMO */', function(demo, 'int CL_PS2_TimedemoUncapped(void)'))
    harness = harness.replace('/* FILTER */', function(host, 'qboolean Host_FilterTime (float time)'))
    harness = harness.replace('/* PRESENT */', function(gs, 'static void GS_WaitForPresent(void)'))
    out = ROOT / 'build/test-benchmark-no-vsync'
    out.mkdir(parents=True, exist_ok=True)
    source = out / 'test.c'
    source.write_text(harness)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    for enabled in (False, True):
        exe = out / ('uncapped.exe' if enabled else 'vsync.exe')
        flags = ['-DPS2_BENCHMARK_NO_VSYNC'] if enabled else []
        subprocess.run([args.cc, '-std=c99', '-O2', *flags, str(source), '-o', str(exe)], env=env, check=True)
        subprocess.run([str(exe)], env=env, check=True)


if __name__ == '__main__':
    main()
