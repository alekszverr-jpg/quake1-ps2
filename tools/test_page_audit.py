"""Actual world/packet/present timing with a deterministic clock and command trace."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
c=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#define PS2_GS_PAGE_AUDIT
#define PS2_PAGE_AUDIT_IMPLEMENTATION
#include "ps2_page_audit.h"
static float now;
float Sys_FloatTime(void){return now;}
typedef uint64_t uint64;
#define GIF_AD 14
#define DMA_CHANNEL_GIF 2
static uint64 world_pair_dma[1026],received[1026];
static int world_pair_writes,world_pair_dma_dma_size,events,received_size;
static void ps2_flush_cache(int n){assert(n==0);events=events*10+1;now+=.001f;}
static void dma_channel_send_normal(int ch,void*p,int size,int a,int b){assert(ch==2&&!a&&!b);events=events*10+2;now+=.002f;received_size=size;memcpy(received,p,size*16);}
static void dma_channel_wait(int ch,int n){assert(ch==2&&!n);events=events*10+3;now+=.003f;}
#define SEND_GS_PACKET(NAME) do{ps2_flush_cache(0);dma_channel_send_normal(2,NAME,NAME##_dma_size,0,0);dma_channel_wait(2,0);}while(0)
static void graph_wait_vsync(void){events=events*10+4;now+=.016f;}
"""+function(s,'static void flush_world_pair_packet(void)')+'\n'+function(s,'static void GS_WaitForPresent(void)')
c+=r"""
static void draw_world_batch_pa_raw(void){
 double started=PS2_PANow();now+=.002f;PS2_PAMark(PA_PLAN,started);
 started=PS2_PANow();now+=.003f;PS2_PAMark(PA_FILL,started);
 world_pair_writes=3;for(int i=0;i<6;i++)world_pair_dma[2+i]=i+123;
 flush_world_pair_packet();now+=.004f;
}
"""+function(s[s.index('#undef draw_world_batch'):],'static void draw_world_batch(void)')
c+=r"""
int main(void){
 /* Outside-world flush uses identical commands but contributes no world time. */
 world_pair_writes=3;events=0;now=0;flush_world_pair_packet();assert(events==123&&!world_pair_writes);
 assert(!ps2_pa_current.calls[PA_PACKET_CACHE]);
 events=0;now=0;draw_world_batch();assert(events==123&&!ps2_pa_world_active);
 assert(received_size==4&&received[0]==((uint64)3|((uint64)1<<15)|((uint64)1<<60))&&received[1]==14);
 for(int i=0;i<6;i++)assert(received[i+2]==i+123);
 events=0;GS_WaitForPresent();assert(events==4);
 PS2_PAFinishFrame();const ps2_page_audit_t*a=PS2_PAGet();assert(!a->errors);
 assert(fabs(a->ms[PA_WORLD]-15)<.001&&fabs(a->ms[PA_PLAN]-2)<.001&&fabs(a->ms[PA_FILL]-3)<.001);
 assert(fabs(a->ms[PA_PACKET_CACHE]-1)<.001&&fabs(a->ms[PA_PACKET_DMA]-5)<.001&&fabs(a->ms[PA_VSYNC]-16)<.001);
 double rest=a->ms[PA_WORLD]-a->ms[PA_PLAN]-a->ms[PA_FILL]-a->ms[PA_PACKET_CACHE]-a->ms[PA_PACKET_DMA];assert(fabs(rest-4)<.001);
 assert(a->calls[PA_WORLD]==1&&a->calls[PA_PACKET_DMA]==1&&a->calls[PA_VSYNC]==1);
 PS2_PAFinishFrame();assert(!PS2_PAGet()->calls[PA_WORLD]&&!PS2_PAGet()->errors);
 ps2_pa_world_active=1;PS2_PAFinishFrame();assert(PS2_PAGet()->errors==1&&!ps2_pa_world_active);
 now=0;PS2_PAMark(PA_FILL,1);PS2_PAMark(-1,0);PS2_PAFinishFrame();assert(PS2_PAGet()->errors==2);
 puts("PASS: actual world wrapper, packet cache/send/wait and VSync command order; timing partition/residual, outside-world exclusion, completed snapshot/reset and invalid states");
}
"""
out=R/'build/test-page-audit';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];exe=out/'test.exe'
subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),str(src),'-lm','-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
