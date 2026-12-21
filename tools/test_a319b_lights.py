"""Compare the production dynamic lighting loop with and without A319B."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

root = Path(__file__).resolve().parents[1]
out = root / "build/test-a319b-lights"
out.mkdir(exist_ok=True)
loop = function((root / "source/r_surf.c").read_text(), "void R_AddDynamicSurfaceLights (")
src = r"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define MAX_DLIGHTS 32
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
typedef float vec3_t[3];
typedef struct { float vecs[2][4]; } mtexinfo_t;
typedef struct { vec3_t normal; float dist; } plane_t;
typedef struct { int extents[2], texturemins[2]; unsigned dlightbits;
                 plane_t *plane; mtexinfo_t *texinfo; } msurface_t;
static struct { vec3_t origin; float radius, minlight; } cl_dlights[32];
""" + loop.replace("R_AddDynamicSurfaceLights", "reference") + "\n#define PS2_A319B\n" + loop + r"""
int main(void) {
    plane_t plane = {{0,0,1}, 0};
    mtexinfo_t tex = {{{1,0,0,0},{0,1,0,0}}};
    msurface_t s = {{0,0},{-32,-64},0,&plane,&tex};
    for (unsigned n=0; n<4096; ++n) {
        unsigned a[324]={0}, b[324]={0};
        s.extents[0] = 16*(1+n%17);
        s.extents[1] = 16*(1+n/17%17);
        s.dlightbits = n%3 == 0 ? 1u<<(n%32) : n*2654435761u;
        if (!n) s.dlightbits = 0;
        for (int i=0; i<32; ++i) {
            cl_dlights[i].origin[0] = (int)((n+17*i)%500)-150;
            cl_dlights[i].origin[1] = (int)((7*n+i)%540)-190+(n%4)*0.25f;
            cl_dlights[i].origin[2] = i%5;
            cl_dlights[i].radius = 16*(i%12)+(n%3)*0.5f;
            cl_dlights[i].minlight = n%33;
        }
        reference(&s,a);
        R_AddDynamicSurfaceLights(&s,b);
        assert(!memcmp(a,b,sizeof(a)));
    }
    puts("PASS: 4096 dynamic light grids, sparse and dense masks including bit 31");
}
"""
path = out / "lights.c"
path.write_text(src)
cc = Path("C:/msys64/mingw64/bin/gcc.exe")
env = dict(os.environ, PATH=str(cc.parent) + os.pathsep + os.environ["PATH"])
exe = out / "lights.exe"
subprocess.run([cc, "-O2", path, "-o", exe], env=env, check=True)
subprocess.run([exe], env=env, check=True)
