"""Check A314P projection against the original double expressions."""
import argparse
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
src = (root / "source/d_part.c").read_text()
helpers = (root / "source/ps2_inverse_depth.h").read_text()
helpers += src[src.index("static inline int ParticlePixel"):src.index("#endif", src.index("static inline int ParticlePixel"))]
life = (root / "source/r_part.c").read_text().split("void R_DrawParticles (void)")[1].split("#ifdef PS2_A314P")[1].split("#else")[0]
test = r"""
#include <math.h>
#include <assert.h>
#include <stdio.h>
static void check(double time, float die)
{
    struct { double time; } cl = { time };
""" + life + r"""
    assert((die < time) == (die < particle_time));
}
int main(void)
{
    for (unsigned i = 0; i < (1u << 23); i++) {
        union { unsigned u; float f; } z = { (130u << 23) | i };
        assert(PS2_InverseDepth(z.f) == (float)(1.0 / z.f));
    }
    for (int i = -2048; i <= 2048; i++) {
        float x = i * 0.5f;
        float values[] = {nextafterf(x, -INFINITY), x, nextafterf(x, INFINITY)};
        for (int j = 0; j < 3; j++) {
            float v = values[j];
            assert(ParticlePixel(v) == (int)(v + 0.5));
            check(nextafter((double)x, -INFINITY), v);
            check(x, v);
            check(nextafter((double)x, INFINITY), v);
        }
    }
    puts("A314P reciprocal, half pixels and particle expiration OK");
}
"""
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--cc", default="gcc")
args = parser.parse_args()
with tempfile.TemporaryDirectory() as temp:
    c = Path(temp) / "particle.c"
    exe = c.with_suffix(".exe")
    c.write_text(helpers + test)
    subprocess.run([args.cc, "-O2", str(c), "-o", str(exe), "-lm"], check=True)
    subprocess.run([str(exe)], check=True)
