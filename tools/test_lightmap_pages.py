"""Production shelf planner, gutter pixels and bilinear addressing."""
from pathlib import Path
import os,subprocess
R=Path(__file__).resolve().parents[1]
c=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "ps2_lightmap_pages.h"
static struct {unsigned pre[8];ps2_lm_page_plan_t p;unsigned post[8];} plan;
static struct {unsigned pre[8],data[128*128],post[8];} output;
static unsigned pixels[800][1024];
static unsigned occupied[128*128];
static unsigned rng=262;static unsigned next(void){rng=rng*1664525u+1013904223u;return rng;}
static double sample(const unsigned *p,int pitch,int w,int h,double x,double y){
 x=fmax(0,fmin(w-1,x));y=fmax(0,fmin(h-1,y));int a=(int)x,b=(int)y;
 int c=a+1<w?a+1:a,d=b+1<h?b+1:b;double fx=x-a,fy=y-b;
 return (p[b*pitch+a]*(1-fx)+p[b*pitch+c]*fx)*(1-fy)+(p[d*pitch+a]*(1-fx)+p[d*pitch+c]*fx)*fy;
}
int main(int argc,char**argv){
 assert(argc==2);FILE*trace=fopen(argv[1],"wb");assert(trace);
 for(int i=0;i<8;i++)plan.pre[i]=plan.post[i]=output.pre[i]=output.post[i]=0xC0FFEE;
 for(int trial=0;trial<80;trial++){
  int count=trial==79?800:1+next()%180;assert(PS2_LMPagesBegin(&plan.p,count));
  for(int i=0;i<count;i++){
   int w=1+next()%32,h=1+next()%32;
   for(int j=0;j<w*h;j++)pixels[i][j]=next()%256;
   assert(PS2_LMPagesAdd(&plan.p,i,w,h,pixels[i]));
  }
  for(int page=0;page<plan.p.pages;page++){
   assert(PS2_LMPagesFill(&plan.p,page,output.data));assert(fwrite(output.data,sizeof(output.data),1,trace)==1);memset(occupied,0,sizeof(occupied));
   for(int i=0;i<count;i++){
    const ps2_lm_page_rect_t*r=&plan.p.rect[i];if(r->page!=page)continue;
    assert(r->x>=1&&r->y>=1&&r->x+r->width<128&&r->y+r->height<128);
    for(int y=-1;y<=r->height;y++)for(int x=-1;x<=r->width;x++){
     int dx=r->x+x,dy=r->y+y;assert(!occupied[dy*128+dx]++);
     int sx=x<0?0:x>=r->width?r->width-1:x,sy=y<0?0:y>=r->height?r->height-1:y;
     assert(output.data[dy*128+dx]==r->pixels[sy*r->width+sx]);
    }
    int pw=1,ph=1;while(pw<r->width)pw*=2;while(ph<r->height)ph*=2;
    for(int k=0;k<40;k++){
     double x=(int)(next()%10000)/10000.0*(r->width+4)-2;
     double y=(int)(next()%10000)/10000.0*(r->height+4)-2;
     float q=.001f+(next()%1000)*.0001f;
     float s=(float)((x+.5)/pw*q),t=(float)((y+.5)/ph*q);
     float ps=(s*pw+q*r->x)/128.0f,pt=(t*ph+q*r->y)/128.0f;
     double ox=(double)s/q*pw-.5,oy=(double)t/q*ph-.5;
     double ax=(double)ps/q*128-r->x-.5,ay=(double)pt/q*128-r->y-.5;
     double before=sample(r->pixels,r->width,r->width,r->height,ox,oy);
     double after=sample(output.data+r->y*128+r->x,128,r->width,r->height,ax,ay);
     assert(fabs(before-after)<.01); /* float32 offset error, not GS pixel emulation */
    }
   }
  }
  for(int i=0;i<8;i++)assert(plan.pre[i]==0xC0FFEE&&plan.post[i]==0xC0FFEE&&output.pre[i]==0xC0FFEE&&output.post[i]==0xC0FFEE);
 }
 assert(!PS2_LMPagesBegin(&plan.p,801));assert(PS2_LMPagesBegin(&plan.p,1));
 assert(!PS2_LMPagesAdd(&plan.p,1,1,1,pixels[0]));assert(!PS2_LMPagesFill(&plan.p,0,output.data));
 assert(PS2_LMPagesBegin(&plan.p,1));assert(!PS2_LMPagesAdd(&plan.p,0,33,1,pixels[0]));
 assert(PS2_LMPagesBegin(&plan.p,1));assert(!PS2_LMPagesAdd(&plan.p,0,1,1,NULL));
 assert(PS2_LMPagesBegin(&plan.p,1));assert(PS2_LMPagesAdd(&plan.p,0,1,1,pixels[0]));assert(!PS2_LMPagesAdd(&plan.p,0,1,1,pixels[0]));
 assert(PS2_LMPagesBegin(&plan.p,1));assert(PS2_LMPagesAdd(&plan.p,0,1,1,pixels[0]));pixels[0][0]=1234;
 assert(PS2_LMPagesFill(&plan.p,0,output.data)&&output.data[129]==1234);
 assert(fclose(trace)==0);
 puts("PASS: 80 production plans, up to800 maps,128x128 non-overlap and gutters;1..32 dimensions, bilinear address reference, changing payloads, invalid/bounds cases and canaries");
}
"""
out=R/'build/test-lightmap-pages';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];exe=out/'test.exe'
for mode,flags in [('normal',[]),('fast',['-DPS2_GS_LIGHTMAP_PAGES_FAST'])]:
 exe=out/(mode+'.exe')
 subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),*flags,str(src),'-lm','-o',str(exe)],check=True,env=env)
 subprocess.run([str(exe),str(out/(mode+'.pixels'))],check=True,env=env)
assert (out/'normal.pixels').read_bytes()==(out/'fast.pixels').read_bytes()
print('PASS: A264F complete128x128 page byte streams match A262P exactly')
