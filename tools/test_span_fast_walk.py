"""Differentially compare production span walkers, including brush ordering."""
from pathlib import Path
import os
import subprocess
from test_viewmodel_full_capture import function as extract_function

ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / 'source/r_edge.c').read_text()
def function(text, signature):
    # Skip forward declarations, whose next brace belongs to another function.
    offset = text.index(signature + '\n{')
    return extract_function(text[offset:], signature)
prefix = r'''
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct espan_s { int u,v,count; struct espan_s *pnext; } espan_t;
typedef struct surf_s {
 struct surf_s *next,*prev; espan_t *spans;
 int key,spanstate,last_u,insubmodel;
 float d_ziorigin,d_zistepu,d_zistepv;
} surf_t;
typedef struct edge_s { struct edge_s *next; int u,surfs[2]; } edge_t;
static surf_t surfaces[66],initial[66];
static edge_t edge_head,edge_tail,edges[1024];
static espan_t spans[8192],*span_p;
static int edge_head_u_shift20,edge_tail_u_shift20=640,current_iv,r_bmodelactive;
static float fv;
static uint32_t rng=0x2195;
static unsigned rnd(void) { rng=rng*1664525u+1013904223u; return rng; }
'''
core = function(src, 'void R_TrailingEdgeCore (surf_t *surf, edge_t *edge)')
leading = function(src, 'void R_LeadingEdge (edge_t *edge)')
cleanup = function(src, 'void R_CleanupSpan ()')
fast = function(src, 'void R_LeadingEdgeFast (edge_t *edge)')
generate = function(src, 'void R_GenerateSpans (void)')
trailing = function(src, 'void R_TrailingEdge (surf_t *surf, edge_t *edge)')
original = generate.replace('void R_GenerateSpans (void)', 'void Reference (void)')
optimized = generate.replace('void R_GenerateSpans (void)', 'void Optimized (void)')
# Preprocessor resolves the same production function in both configurations.
parts = [prefix, core, trailing, leading, cleanup, fast,
         '#undef PS2_SPAN_FAST_WALK', original,
         '#define PS2_SPAN_FAST_WALK', optimized]
parts.append(r'''
typedef struct {int owner,u,v,count,next;} record_t;
typedef struct {int state,last,next,prev;} surface_record_t;
static record_t expected[8192],actual[8192];
static surface_record_t expected_surfs[66],actual_surfs[66];
static int edgecmp(const void *a,const void *b) {
 const edge_t *ea=a,*eb=b;return (ea->u>eb->u)-(ea->u<eb->u);
}
static int capture(record_t *out,surface_record_t *states) {
 int i,n=(int)(span_p-spans);espan_t *p;
 memset(out,0,8192*sizeof(*out)); memset(states,0,66*sizeof(*states));
 for(i=1;i<66;i++) {
  states[i].state=surfaces[i].spanstate;states[i].last=surfaces[i].last_u;
  states[i].next=surfaces[i].next?(int)(surfaces[i].next-surfaces):-1;
  states[i].prev=surfaces[i].prev?(int)(surfaces[i].prev-surfaces):-1;
  for(p=surfaces[i].spans;p;p=p->pnext) {
   int k=(int)(p-spans);assert(k>=0 && k<n);
   out[k].owner=i;out[k].u=p->u;out[k].v=p->v;out[k].count=p->count;
   out[k].next=p->pnext?(int)(p->pnext-spans):-1;
  }
 }
 return n;
}
int main(void) {
 int trial,s,j,n,k,nref,nactual,bref;
 for(trial=0;trial<10000;trial++) {
  memset(initial,0,sizeof(initial));initial[1].key=INT_MAX;n=0;
  for(s=2;s<66;s++) {
   initial[s].key=1+(rnd()%15); initial[s].insubmodel=trial%3 && rnd()%3==0;
   initial[s].d_ziorigin=(float)(1+rnd()%80)/100;
   initial[s].d_zistepu=((int)(rnd()%21)-10)*0.0001f;
   initial[s].d_zistepv=((int)(rnd()%21)-10)*0.0001f;
   k=1+rnd()%3;
   for(j=0;j<k;j++) {
    int a=rnd()%640,b=rnd()%640,inverted=trial%7==0 && rnd()%3==0;
    if(a>b) {int t=a;a=b;b=t;}
    edges[n]=(edge_t){0,a<<20,{0,0}};edges[n].surfs[inverted?0:1]=s;n++;
    edges[n]=(edge_t){0,b<<20,{0,0}};edges[n].surfs[inverted?1:0]=s;n++;
   }
  }
  qsort(edges,n,sizeof(edges[0]),edgecmp);
  /* Merge adjacent exits/entries into shared edges on some trials. */
  if(trial%2) for(j=0;j+1<n;j++) {
   if(edges[j].u==edges[j+1].u && edges[j].surfs[0] && !edges[j].surfs[1] && edges[j+1].surfs[1] && !edges[j+1].surfs[0]) {
    edges[j].surfs[1]=edges[j+1].surfs[1];edges[j+1].surfs[1]=0;
   }
  }
  edge_head.next=edges;for(j=0;j<n;j++) edges[j].next=j+1<n?&edges[j+1]:&edge_tail;
  current_iv=trial%176;fv=(float)current_iv;
  memcpy(surfaces,initial,sizeof(surfaces));span_p=spans;Reference();
  nref=capture(expected,expected_surfs);bref=r_bmodelactive;
  memcpy(surfaces,initial,sizeof(surfaces));span_p=spans;Optimized();
  nactual=capture(actual,actual_surfs);
  assert(nref==nactual && bref==r_bmodelactive);
  assert(!memcmp(expected,actual,nref*sizeof(expected[0])));
  assert(!memcmp(expected_surfs,actual_surfs,sizeof(expected_surfs)));
 }
 puts("PASS: 10000 production walker comparisons: emitted spans/order, surface state, equal keys, shared/inverted edges and brush depth ordering");
}
''')
out = ROOT / 'build/test-span-fast-walk'
out.mkdir(exist_ok=True)
(out / 'test.c').write_text('\n'.join(parts))
env = os.environ.copy()
env['PATH'] = 'C:/msys64/mingw64/bin;' + env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe', '-O2', '-Wall', str(out/'test.c'), '-o', str(out/'test.exe')], check=True, env=env)
subprocess.run([str(out/'test.exe')], check=True, env=env)
