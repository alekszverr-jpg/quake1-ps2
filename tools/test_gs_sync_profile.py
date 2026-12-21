"""Exercise production GS leaf wrappers, upload and result summary on host."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/ps2_gs.c').read_text()
d=(ROOT/'source/cl_demo.c').read_text()
header=(ROOT/'source/ps2_gs_profile.h').read_text()
macro=s[s.index('#define GS_SYNC_TIME('):s.index('\n#endif',s.index('#define GS_SYNC_TIME('))]
wrappers=s[s.index('#define ps2_flush_cache(command)'):s.index('\n#endif',s.index('#define ps2_flush_cache(command)'))]
prefix=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PS2_GS_PROFILE
#define PS2_GS_SYNC_PROFILE
#define PS2_BENCHMARK_NO_VSYNC
'''+header+r'''
typedef uint32_t uint32;typedef uint16_t uint16;
typedef struct {uint64_t data[2];} qword_t;
double ps2_gp_current[GP_BUCKETS],ps2_gp_seconds[GP_BUCKETS];
unsigned ps2_gp_flags[GP_COUNTS],ps2_gp_counts[GP_COUNTS];
static double gp_start,gp_mark,clock_now;
static int gp_active,gp_bucket,gp_in_transfer;
float Sys_FloatTime(void) {return (float)clock_now;}
static void FlushCache(int c) {(void)c;clock_now+=1;}
static int dma_channel_send_normal(int ch,void *p,int n,int a,int b) {
 (void)ch;(void)p;(void)n;(void)a;(void)b;clock_now+=2;return 0;
}
static int dma_channel_send_chain(int ch,void *p,int n,int a,int b) {
 (void)ch;(void)p;(void)n;(void)a;(void)b;clock_now+=3;return 0;
}
static int dma_channel_wait(int ch,int n) {(void)ch;(void)n;clock_now+=4;return 0;}
static void draw_wait_finish(void) {clock_now+=5;}
static qword_t texture_upload_packet[16],packet[8];static int packet_dma_size=2;
#define DMA_CHANNEL_GIF 2
static qword_t *draw_texture_transfer(qword_t *q,void *src,int w,int h,int p,int dest,int stride) {
 (void)src;(void)w;(void)h;(void)p;(void)dest;(void)stride;return q+3;
}
static qword_t *draw_texture_flush(qword_t *q) {return q+1;}
typedef int qboolean;
#define false 0
#define true 1
static int ps2_bench_run=4,ps2_bench_frames[3]={969,969,969};
static float ps2_bench_seconds[3]={42.36f,42.36f,42.37f};
static double bench_gp_seconds[GP_BUCKETS];static unsigned bench_gp_counts[GP_COUNTS];
static unsigned bench_frame_samples=2901;
static struct {int width,height;} vid={640,224};
static int drawn,dx[32],dy[32],dw[32];static char texts[32][80];
static void Draw_Fill(int x,int y,int w,int h,int c) {
 (void)x;(void)y;(void)c;assert(w==640 && h==224);
}
static void Draw_String(int x,int y,char *s) {
 int i,w=(int)strlen(s)*8;assert(drawn<32);
 assert(x>=0 && y>=0 && x+w<=640 && y+8<=224);
 for(i=0;i<drawn;i++) assert(x+w<=dx[i] || dx[i]+dw[i]<=x || y+8<=dy[i] || dy[i]+8<=y);
 dx[drawn]=x;dy[drawn]=y;dw[drawn]=w;snprintf(texts[drawn++],80,"%s",s);
}
'''
parts=[prefix,macro]
for sig in ['void PS2_GPBegin(void)','void PS2_GPStage(int bucket)',
 'void PS2_GPEnd(void)','static double PS2_GPTransferBegin(void)',
 'static void PS2_GPTransferEnd(double started)','void ps2_flush_cache(int command)']:
 parts.append(function(s,sig))
parts.extend([wrappers,function(s,'static void upload_image('),function(d,'qboolean CL_PS2_DrawBenchmarkResults(void)')])
parts.append(r'''
int main(void) {
 int i;double sum=0;
 upload_image(0,64,0,16,16,packet,101);assert(!ps2_gp_flags[GP_TRANSFERS]);
 clock_now=100;PS2_GPBegin();PS2_GPStage(GP_WORLD);
 SEND_GS_PACKET(packet);assert(ps2_gp_flags[GP_PACKETS]==1);
 upload_image(0,64,0,16,16,packet,101);
 assert(!gp_in_transfer && ps2_gp_flags[GP_TRANSFERS]==1);
 assert(ps2_gp_flags[GP_TRANSFER_QWORDS]==7);
 assert(ps2_gp_current[GP_UPLOAD]==8);
 draw_wait_finish();PS2_GPEnd();assert(ps2_gp_current[GP_TOTAL]==20);
 assert(ps2_gp_current[GP_PACKET_CACHE]==1 && ps2_gp_current[GP_PACKET_SEND]==2);
 assert(ps2_gp_current[GP_PACKET_WAIT]==4 && ps2_gp_current[GP_TEXTURE_CACHE]==1);
 assert(ps2_gp_current[GP_TEXTURE_SEND]==3 && ps2_gp_current[GP_TEXTURE_WAIT]==4);
 assert(ps2_gp_current[GP_FINISH]==5);
 for(i=GP_PACKET_CACHE;i<GP_BUCKETS;i++) sum+=ps2_gp_current[i];assert(sum==20);
 /* Leaves remain orthogonal to the preexisting exclusive parent partition. */
 sum=0;for(i=0;i<GP_TOTAL;i++) sum+=ps2_gp_current[i];assert(sum==20);
 for(i=0;i<GP_BUCKETS;i++) bench_gp_seconds[i]=ps2_gp_current[i]*2.901;
 for(i=0;i<GP_COUNTS;i++) bench_gp_counts[i]=ps2_gp_flags[i]*2901;
 assert(CL_PS2_DrawBenchmarkResults() && drawn==17);
 assert(strstr(texts[1],"A224D") && strstr(texts[15],"CPU/rest (residual): 0.000"));
 assert(strstr(texts[16],"GS TOTAL: 20.000"));
 bench_gp_seconds[GP_PACKET_CACHE]+=2.901;drawn=0;
 assert(CL_PS2_DrawBenchmarkResults() && strstr(texts[15],"-1.000"));
 bench_frame_samples=0;drawn=0;assert(CL_PS2_DrawBenchmarkResults());
 assert(strstr(texts[16],"GS TOTAL: 0.000"));
 SEND_GS_PACKET(packet);assert(ps2_gp_flags[GP_PACKETS]==1);
 PS2_GPBegin();assert(!ps2_gp_current[GP_FINISH] && !ps2_gp_flags[GP_TRANSFERS]);
 puts("PASS: production packet/upload/FINISH wrappers, parent/leaf sums, payload counts, frame gating/reset, signed residual and 224-line layout");
}
''')
out=ROOT/'build/test-gs-sync-profile';out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
