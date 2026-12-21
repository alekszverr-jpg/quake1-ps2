"""Actual legacy/shift resampler: coordinate proof and complete pixel equality."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
f=function(s,'static const unsigned char *texture_upload_pixels(')
c=r"""
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t uint32;
static struct {unsigned char pre[64],data[65536],post[64];} input,old_image,new_image;
"""+function(s,'static int texture_log2(')+'\n'
c+='#define texture_resample_pixels old_image.data\n'+f.replace('texture_upload_pixels(', 'legacy_resample(',1)+'\n#undef texture_resample_pixels\n'
c+='#define PS2_GS_NPOT_SHIFT_RESAMPLE\n#define texture_resample_pixels new_image.data\n'+f.replace('texture_upload_pixels(', 'shift_resample(',1)+'\n'
c+=r"""
static unsigned cases;static unsigned long long texels;
static void check(int w,int h,int seed){
 assert(w>0&&h>0&&((w<=256&&h<=256)||(w<=512&&h<=128)));
 memset(&input,0xa5,sizeof(input));memset(&old_image,0xc3,sizeof(old_image));memset(&new_image,0xc3,sizeof(new_image));
 for(int i=0;i<w*h;i++)input.data[i]=(unsigned char)((i*31+(i>>8)*seed+(i>>5)*17)^seed);
 int ow,oh,nw,nh;
 const unsigned char*a=legacy_resample(input.data,w,h,&ow,&oh);
 const unsigned char*b=shift_resample(input.data,w,h,&nw,&nh);
 assert(ow==nw&&oh==nh&&ow*oh<=65536);
 assert(!memcmp(a,b,ow*oh));
 for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){
  int sy=(2*y+1)*h/(2*oh),sx=(2*x+1)*w/(2*ow);
  assert(sy>=0&&sy<h&&sx>=0&&sx<w&&b[y*ow+x]==input.data[sy*w+sx]);
 }
 assert(!memcmp(old_image.data+ow*oh,new_image.data+ow*oh,65536-ow*oh));
 if(w==ow&&h==oh){assert(a==input.data&&b==input.data);for(int i=0;i<65536;i++)assert(old_image.data[i]==0xc3&&new_image.data[i]==0xc3);}
 else assert(a==old_image.data&&b==new_image.data);
 for(int i=0;i<64;i++)assert(input.pre[i]==0xa5&&input.post[i]==0xa5&&old_image.pre[i]==0xc3&&old_image.post[i]==0xc3&&new_image.pre[i]==0xc3&&new_image.post[i]==0xc3);
 for(int i=0;i<w*h;i++)assert(input.data[i]==(unsigned char)((i*31+(i>>8)*seed+(i>>5)*17)^seed));
 cases++;texels+=(unsigned long long)ow*oh;
}
int main(void){
 unsigned coords=0;
 /* Every coordinate for each supported positive axis size, not just sampled sizes. */
 for(int n=1;n<=512;n++){
  int l=texture_log2(n),extent=1<<l;
  for(int x=0;x<extent;x++){int num=(2*x+1)*n;assert(num>=0&&num<=523776);assert(num/(2*extent)==(num>>(l+1)));coords++;}
 }
 for(int w=1;w<=512;w++)check(w,w>256?1+(w*7)%128:1+(w*13)%256,w);
 for(int h=1;h<=256;h++)check(1+(h*37)%256,h,h+17);
 for(int n=0;n<512;n++){int w=1+(n*137)%512,h=1+(n*79)%(w>256?128:256);check(w,h,n+51);}
 int d[]={1,2,3,31,32,33,48,63,64,65,127,128,129,255,256,257,288,511,512};
 for(unsigned i=0;i<sizeof(d)/sizeof(*d);i++)for(unsigned j=0;j<sizeof(d)/sizeof(*d);j++){
  int w=d[i],h=d[j];if((w<=256&&h<=256)||(w<=512&&h<=128))check(w,h,(int)i*19+j);
 }
 printf("PASS: %u exhaustive axis coordinates; %u actual legacy/shift full-image cases (%llu texels), byte-identical pixels/extents/POT bypass; current changing sources, bounds and canaries\n",coords,cases,texels);
}
"""
out=R/'build/test-shift-resample';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c);exe=out/'test.exe'
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['gcc','-std=c11','-O2',str(src),'-o',str(exe)],check=True,env=env)
subprocess.run([str(exe)],check=True,env=env)
