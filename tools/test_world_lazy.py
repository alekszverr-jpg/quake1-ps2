"""Exercise the actual lazy journal and span rasterizer with forced GS rejection."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
edge = (ROOT / 'source/d_edge.c').read_text()
scan = (ROOT / 'source/d_scan.c').read_text()
journal = edge[edge.index('#define LAZY_SURFACES'):edge.index('\n#endif\n\n#ifdef PS2_GS_SOFTWARE_COLOR_DEFER', edge.index('#define LAZY_SURFACES'))]
raster = function(scan, 'void D_DrawSpans8 (espan_t *pspan)')
prefix = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PS2_GS_WORLD_LAZY_COLOR
#define PS2_SPAN_BLOCK 16
#define PS2_SPAN_SHIFT 4
#include "ps2_world_lazy.h"
#ifdef PS2_LAZY_PROFILE
double ps2_lp_time[3], ps2_lp_sum[LP_BUCKETS];
unsigned ps2_lp_count[LP_BUCKETS];
#endif
typedef unsigned char byte, pixel_t;
typedef int fixed16_t, entity_t;
typedef struct espan_s { int u,v,count; struct espan_s *pnext; } espan_t;
typedef struct { int id; } msurface_t;
typedef struct { int insubmodel; espan_t *spans; } surf_t;
typedef struct { int width; byte data[4096]; } surfcache_t;
static struct { int width,height; } vid={640,224};
static int screenwidth=640, r_dowarp, key_dest, key_game, ready, cache_calls;
static entity_t cl_entities[2], *currententity=&cl_entities[1];
static byte framebuffer[640*256], expected[640*256], *d_viewbuffer=framebuffer;
static pixel_t *cacheblock;
static int cachewidth;
static float d_sdivzstepu,d_sdivzstepv,d_sdivzorigin,d_tdivzstepu,d_tdivzstepv,d_tdivzorigin;
static float d_zistepu,d_zistepv,d_ziorigin;
static fixed16_t sadjust,tadjust,bbextents,bbextentt;
static surfcache_t cache;
static surfcache_t *D_CacheSurface(msurface_t *f,int mip) {
    int i; ++cache_calls; cache.width=64;
    for(i=0;i<4096;i++) cache.data[i]=1+(i*17+f->id*13+mip)%251;
    return &cache;
}
static int PS2_GS_WorldFrameColourReady(void) { return ready; }
void D_DrawSpans8(espan_t *);
static void (*d_drawspans)(espan_t *)=D_DrawSpans8;
'''
reference = raster.replace('void D_DrawSpans8 (', 'void Reference_DrawSpans8 (', 1)
reference = '#ifdef PS2_GS_LAZY_SKIP_PROJECT\n#undef PS2_GS_LAZY_SKIP_PROJECT\n' + reference + '\n#define PS2_GS_LAZY_SKIP_PROJECT\n#else\n' + reference + '\n#endif\n'
main = r'''
static void check_row_index(void) {
    espan_t spans[400]; surf_t surface={0,spans}; msurface_t face={1};
    byte oracle[PS2_LAZY_PIXELS/8];
    unsigned seed=19; int trial,i,j,k,n,accepted,value;
    vid.height=256;
    for(trial=0;trial<1000;trial++) {
        n=trial%400+1;
        for(i=0;i<n;i++) {
            seed=1664525u*seed+1013904223u;
            spans[i].v=(seed>>16)%256;
            spans[i].u=(seed>>8)%500;
            spans[i].count=1+seed%(640-spans[i].u);
            spans[i].pnext=i+1<n?&spans[i+1]:NULL;
        }
        /* Guarantee multiple separated spans on one row in a subset of cases. */
        if(n>=4 && trial%3==0) {
            spans[0].v=0; spans[0].u=0; spans[0].count=200;
            spans[1].v=1; spans[1].u=0; spans[1].count=40;
            spans[2].v=1; spans[2].u=80; spans[2].count=120;
            spans[3].v=2; spans[3].u=0; spans[3].count=200;
        }
        D_PS2_LazyBegin(); memset(oracle,0,sizeof(oracle)); accepted=0; value=0;
        for(i=0;i<n;i++) {
            #ifdef PS2_GS_LAZY_EDGE4
            int left=spans[i].u+4, right=spans[i].u+spans[i].count-4, minimum=8;
#else
            int left=spans[i].u+16, right=spans[i].u+spans[i].count-16, minimum=16;
#endif
            int before=0,after=0;
            if(right-left<minimum) continue;
            for(j=0;j<n;j++) {
                if(spans[j].u<=left-2 && spans[j].u+spans[j].count>=right+2) {
                    before |= spans[j].v==spans[i].v-1;
                    after |= spans[j].v==spans[i].v+1;
                }
            }
            if(!before || !after) continue;
            accepted=1; value+=right-left;
            for(k=left;k<right;k++) {
                int offset=spans[i].v*640+k;
                oracle[offset>>3] |= 1u<<(offset&7);
            }
        }
#ifdef PS2_GS_LAZY_VALUE_FILTER
        #ifdef PS2_GS_LAZY_VALUE_TUNE
        if(value<128 || value<n*16) {accepted=0; memset(oracle,0,sizeof(oracle));}
        #else
        if(value<256 || value<n*32) {accepted=0; memset(oracle,0,sizeof(oracle));}
        #endif
#endif
        assert(D_PS2_LazyQueue(&surface,&face,0)==accepted);
        assert(!memcmp(oracle,ps2_lazy_mask,sizeof(oracle)));
        /* Reuse scratch across surfaces and frames; stale rows must not leak. */
        D_PS2_LazyBegin(); surface.spans=&spans[n-1];
        assert(!D_PS2_LazyQueue(&surface,&face,0)); surface.spans=spans;
    }
    vid.height=224;
    puts("PASS: 1000 masks match linear-search oracle, fragmented/unordered rows and boundaries");
}
static void check_mask_fill(void) {
#ifdef PS2_GS_LAZY_MASK_FILL
    byte oracle[PS2_LAZY_PIXELS/8];
    int align,count,pattern,i,offset;
    for(pattern=0;pattern<4;pattern++) for(align=0;align<8;align++)
    for(count=0;count<=640;count++) {
        /* Both low and high offsets; pre-existing unrelated bits must survive. */
        offset=pattern&1 ? PS2_LAZY_PIXELS-648+align : 64+align;
        for(i=0;i<sizeof(oracle);i++) oracle[i]=(byte)(i*37+pattern*83);
        memcpy(ps2_lazy_mask,oracle,sizeof(oracle));
        for(i=offset;i<offset+count;i++) oracle[i>>3] |= 1u<<(i&7);
        lazy_mask_range(offset,count);
        assert(!memcmp(ps2_lazy_mask,oracle,sizeof(oracle)));
    }
    memset(ps2_lazy_mask,0,sizeof(ps2_lazy_mask));
    lazy_mask_range(PS2_LAZY_PIXELS-640,640);
    for(i=0;i<sizeof(ps2_lazy_mask);i++)
        assert(ps2_lazy_mask[i]==(i>=sizeof(ps2_lazy_mask)-80 ? 255 : 0));
    puts("PASS: 20512 range fills preserve boundaries and pre-existing bits; final row fits");
#endif
}
static void check_projection(void) {
    unsigned seed=123; int trial,i,block;
    msurface_t face={4};
    for(trial=0;trial<5000;trial++) {
        espan_t span={0,3,1+trial%640,NULL};
        D_PS2_LazyBegin(); cacheblock=D_CacheSurface(&face,0)->data; cachewidth=64;
        d_ziorigin=.1f+(trial%17)*.03f; d_zistepu=.00001f*(trial%23); d_zistepv=.0003f;
        d_sdivzorigin=(trial%41)-20; d_tdivzorigin=(trial%67)-30;
        d_sdivzstepu=(trial%19-9)*.01f; d_tdivzstepu=(trial%13-6)*.03f;
        d_sdivzstepv=.02f; d_tdivzstepv=-.01f;
        sadjust=(trial%31-15)*123; tadjust=(trial%17-8)*93;
        bbextents=bbextentt=(64<<16)-1;
        memset(framebuffer,253,sizeof(framebuffer)); Reference_DrawSpans8(&span);
        memcpy(expected,framebuffer,sizeof(expected)); memset(framebuffer,253,sizeof(framebuffer));
        for(block=0;block<span.count;block+=16) {
            seed=seed*1664525u+1013904223u;
            if(seed&0x10000) for(i=block;i<block+16 && i<span.count;i++) {
                int offset=3*640+i; ps2_lazy_mask[offset>>3] |= 1u<<(offset&7);
            }
        }
#ifdef PS2_GS_LAZY_EDGE4
        /* Also exercise disjoint partial runs, including one-pixel runs. */
        if(trial&1) for(i=0;i<span.count;i++) {
            int offset=3*640+i;
            seed=seed*1664525u+1013904223u;
            if(seed&0x10000) ps2_lazy_mask[offset>>3] |= 1u<<(offset&7);
            else ps2_lazy_mask[offset>>3] &= ~(1u<<(offset&7));
        }
#endif
        ps2_lazy_raster=1; D_DrawSpans8(&span); ps2_lazy_raster=0;
        for(i=0;i<span.count;i++) {
            int offset=3*640+i, omitted=0;
#ifdef PS2_GS_LAZY_FULL_ONLY
            int start=(i/16)*16, n=span.count-start, j;
            if(n>16) n=16;
            omitted=1;
            for(j=0;j<n;j++) {
                int bit=3*640+start+j;
                if(!(ps2_lazy_mask[bit>>3]&(1u<<(bit&7)))) omitted=0;
            }
#else
            omitted=(ps2_lazy_mask[offset>>3]&(1u<<(offset&7)))!=0;
#endif
            assert(framebuffer[offset]==(omitted ? 253 : expected[offset]));
        }
    }
    puts("PASS: 5000 raster frames match A172M with arbitrary skipped blocks, clamps and tails");
}
static void check_block16(void) {
    unsigned pattern,bits; int align,count,k,expected,offset;
    D_PS2_LazyBegin(); ps2_lazy_raster=1;
    for(align=0;align<8;align++) for(pattern=0;pattern<65536;pattern++) {
        /* All possible in-range patterns and arbitrary neighbouring bits. */
        unsigned mask=0xffffu<<align;
        bits=(pattern<<align) | ((pattern*37u)&~mask);
        ps2_lazy_mask[8]=bits; ps2_lazy_mask[9]=bits>>8; ps2_lazy_mask[10]=bits>>16;
        assert(PS2_LazyBlock(64+align,16)==(pattern==65535));
    }
    for(align=0;align<8;align++) for(count=1;count<=15;count++) for(k=-1;k<count;k++) {
        unsigned mask=((1u<<count)-1)<<align;
        bits=0xffffffu;
        if(k>=0) bits &= ~(1u<<(k+align));
        ps2_lazy_mask[8]=bits; ps2_lazy_mask[9]=bits>>8; ps2_lazy_mask[10]=bits>>16;
        expected=(bits&mask)==mask;
        assert(PS2_LazyBlock(64+align,count)==expected);
    }
    for(count=1;count<=16;count++) {
        offset=PS2_LAZY_PIXELS-count;
        memset(ps2_lazy_mask+sizeof(ps2_lazy_mask)-3,255,3);
        assert(PS2_LazyBlock(offset,count));
        ps2_lazy_mask[offset>>3] &= ~(1u<<(offset&7));
        assert(!PS2_LazyBlock(offset,count));
    }
#ifdef PS2_LAZY_PROFILE
    assert(ps2_lp_count[LP_SKIPPED]==8+8*15+16);
    assert(ps2_lp_count[LP_PIXELS]==8*16+8*120+136);
#endif
    ps2_lazy_raster=0; assert(!PS2_LazyBlock(64,16));
    puts("PASS: 524288 full-block masks, short tails, neighbours and framebuffer end");
}
static void check_rejects(void) {
#ifdef PS2_LAZY_REJECT_PROFILE
    espan_t spans[3]={{0,0,80,NULL},{0,1,80,NULL},{0,2,80,NULL}};
    surf_t surface={0,spans}; msurface_t face={1}; int i;
    spans[0].pnext=&spans[1]; spans[1].pnext=&spans[2];
    D_PS2_LazyBegin();
    assert(D_PS2_LazyQueue(&surface,&face,0));
    assert(ps2_lp_count[LP_SAVED_SPANS]==3 && ps2_lp_count[LP_SPANS]==3);
    surface.insubmodel=1; assert(!D_PS2_LazyQueue(&surface,&face,0)); surface.insubmodel=0;
    spans[0].v=-1; assert(!D_PS2_LazyQueue(&surface,&face,0)); spans[0].v=0;
    for(i=0;i<3;i++) spans[i].count=47;
    assert(!D_PS2_LazyQueue(&surface,&face,0));
    surface.spans=NULL; assert(!D_PS2_LazyQueue(&surface,&face,0)); surface.spans=spans;
    for(i=0;i<3;i++) { spans[i].count=48; spans[i].v=i*2; }
    assert(!D_PS2_LazyQueue(&surface,&face,0));
    lazy_surface_count=LAZY_SURFACES; assert(!D_PS2_LazyQueue(&surface,&face,0));
    lazy_surface_count=1; lazy_span_count=LAZY_SPANS-1;
    assert(!D_PS2_LazyQueue(&surface,&face,0));
    assert(ps2_lp_count[LP_TRIED]==8 && ps2_lp_count[LP_QUEUED]==1);
    assert(ps2_lp_count[LP_UNSUPPORTED]==2 && ps2_lp_count[LP_NARROW]==2);
    assert(ps2_lp_count[LP_NEIGHBOURS]==1 && ps2_lp_count[LP_CAPACITY]==2);
    D_PS2_LazyBegin();
    for(i=0;i<LP_BUCKETS;i++) assert(ps2_lp_count[i]==0);
    puts("PASS: all rejection causes, exact partition, saved spans and reset");
#endif
}
static void check_narrow(void) {
#if defined(PS2_GS_LAZY_EDGE4) && !defined(PS2_GS_LAZY_VALUE_FILTER)
    int width,i,x,y,skipped; msurface_t face={1};
    for(width=16;width<48;width++) {
        espan_t spans[3]={{8,10,width,NULL},{8,11,width,NULL},{8,12,width,NULL}};
        surf_t surface={0,spans}; spans[0].pnext=&spans[1]; spans[1].pnext=&spans[2];
        D_PS2_LazyBegin();
        cacheblock=D_CacheSurface(&face,0)->data; cachewidth=64;
        d_ziorigin=1; d_zistepu=d_zistepv=0;
        d_sdivzorigin=d_tdivzorigin=4; d_sdivzstepu=.1f; d_tdivzstepu=.2f;
        d_sdivzstepv=d_tdivzstepv=0; sadjust=tadjust=0; bbextents=bbextentt=(64<<16)-1;
        memset(framebuffer,253,sizeof(framebuffer)); Reference_DrawSpans8(spans);
        memcpy(expected,framebuffer,sizeof(expected)); memset(framebuffer,253,sizeof(framebuffer));
        assert(D_PS2_LazyQueue(&surface,&face,0));
        ps2_lazy_raster=1; D_DrawSpans8(spans); ps2_lazy_raster=0; skipped=0;
        for(y=10;y<=12;y++) for(x=8;x<8+width;x++) {
            i=y*640+x;
            #ifdef PS2_GS_LAZY_FULL_ONLY
            if(y==11 && 8+((x-8)/16)*16>=12 &&
                    8+((x-8)/16)*16+(((x-8)/16)*16+16<=width ? 16 : width-((x-8)/16)*16)<=8+width-4)
                {assert(framebuffer[i]==253); skipped++;}
            #else
            if(y==11 && x>=12 && x<8+width-4) {assert(framebuffer[i]==253); skipped++;}
            #endif
            else assert(framebuffer[i]==expected[i]);
        }
        #ifndef PS2_GS_LAZY_FULL_ONLY
        assert(skipped==width-8);
        #endif
        ready=0; D_PS2_LazyResolve(); assert(!memcmp(framebuffer,expected,sizeof(expected)));
    }
    puts("PASS: widths 16..47 skip actual pixels, preserve four-pixel edges and replay exactly");
#endif
}
static void check_value_filter(void) {
#ifdef PS2_GS_LAZY_VALUE_FILTER
    espan_t spans[22]; surf_t surface={0,spans}; msurface_t face={1};
    byte saved_mask[PS2_LAZY_PIXELS/8]; int i;
    D_PS2_LazyBegin(); memset(ps2_lazy_mask,0x81,sizeof(ps2_lazy_mask));
    memcpy(saved_mask,ps2_lazy_mask,sizeof(saved_mask));
    for(i=0;i<22;i++) spans[i]=(espan_t){0,i,
    #ifdef PS2_GS_LAZY_VALUE_TUNE
        24,
    #else
        32,
    #endif
        i==21?NULL:&spans[i+1]};
    /* More than 256 pixels, but too few per journal entry. */
    assert(!D_PS2_LazyQueue(&surface,&face,0));
    spans[2].pnext=NULL; /* tiny surfaces would fill the old list */
    for(i=0;i<500;i++) assert(!D_PS2_LazyQueue(&surface,&face,0));
    assert(lazy_surface_count==0 && lazy_span_count==0 && !ps2_lazy_active);
    assert(!memcmp(saved_mask,ps2_lazy_mask,sizeof(saved_mask)));
#ifdef PS2_LAZY_PROFILE
    assert(ps2_lp_count[LP_VALUE]==501 && ps2_lp_count[LP_CAPACITY]==0);
#endif
    spans[0].count=spans[1].count=spans[2].count=512;
    assert(D_PS2_LazyQueue(&surface,&face,0));
    assert(lazy_surface_count==1 && lazy_span_count==3);
    D_PS2_LazyBegin();
    for(i=0;i<6;i++) spans[i]=(espan_t){0,i,
    #ifdef PS2_GS_LAZY_VALUE_TUNE
        39,
    #else
        72,
    #endif
        i==5?NULL:&spans[i+1]};
    #ifdef PS2_GS_LAZY_VALUE_TUNE
    assert(!D_PS2_LazyQueue(&surface,&face,0)); /* 124 useful pixels */
    for(i=0;i<6;i++) spans[i].count=40;
    #endif
    assert(D_PS2_LazyQueue(&surface,&face,0)); /* exact admission threshold */
    puts("PASS: exact-value admission, thresholds, 500 rejected small surfaces preserve slots and mask");
#endif
}
int main(void) {
    int trial,y,x,i,omitted=0;
    msurface_t face={3}; espan_t spans[12]; surf_t s={0,spans};
    for(trial=0;trial<200;trial++) {
        int left=trial%17, length=80+trial%480;
        D_PS2_LazyBegin(); ready=0;
        memset(framebuffer,253,sizeof(framebuffer));
        for(y=0;y<12;y++) {
            spans[y]=(espan_t){left+(y%3),20+y,length-(y%3),y==11?NULL:&spans[y+1]};
        }
        cacheblock=D_CacheSurface(&face,trial%4)->data; cachewidth=64;
        d_sdivzstepu=.03f; d_sdivzstepv=.04f; d_sdivzorigin=trial*.03f;
        d_tdivzstepu=-.01f; d_tdivzstepv=.3f; d_tdivzorigin=20;
        d_zistepu=.0001f*(trial%9); d_zistepv=.0002f; d_ziorigin=.5f;
        sadjust=trial*43; tadjust=-trial*17; bbextents=bbextentt=(64<<16)-1;
        D_DrawSpans8(spans); memcpy(expected,framebuffer,sizeof(expected));
        memset(framebuffer,253,sizeof(framebuffer));
        assert(D_PS2_LazyQueue(&s,&face,trial%4));
        ps2_lazy_raster=1; D_DrawSpans8(spans); ps2_lazy_raster=0;
        for(i=0;i<sizeof(framebuffer);i++) {
            if(!(ps2_lazy_mask[i>>3]&(1u<<(i&7)))) assert(framebuffer[i]==expected[i]);
            if(framebuffer[i]!=expected[i]) ++omitted;
        }
        /* Foreground writes, including a value identical to the old underlay. */
        for(x=left+20;x<left+length-20;x+=7) {
            i=25*640+x; framebuffer[i]=expected[i]=(x&1)?253:42; PS2_LazyForeground(i);
        }
        memset(cache.data,0,sizeof(cache.data)); /* evicted source must be rebuilt */
        d_sdivzorigin=987; cachewidth=7;
        D_PS2_LazyResolve();
        assert(!memcmp(framebuffer,expected,sizeof(expected)));
        assert(d_sdivzorigin==987 && cachewidth==7 && currententity==&cl_entities[1]);
        assert(!ps2_lazy_active);
#ifdef PS2_LAZY_PROFILE
        assert(ps2_lp_count[LP_TRIED]==1 && ps2_lp_count[LP_QUEUED]==1);
        assert(ps2_lp_count[LP_FALLBACK]==1);
        assert(ps2_lp_count[LP_SKIPPED]>0 && ps2_lp_count[LP_SKIPPED]<ps2_lp_count[LP_BLOCKS]);
        #ifdef PS2_GS_LAZY_EDGE4
        #ifdef PS2_GS_LAZY_FULL_ONLY
        assert(ps2_lp_count[LP_PIXELS]==16*ps2_lp_count[LP_SKIPPED]);
        #else
        assert(ps2_lp_count[LP_PIXELS]>16*ps2_lp_count[LP_SKIPPED]);
        #endif
#else
        assert(ps2_lp_count[LP_PIXELS]==16*ps2_lp_count[LP_SKIPPED]);
#endif
#endif
    }
    assert(omitted>100000);
    check_value_filter();
    check_narrow();
    check_rejects();
    check_projection();
    check_block16();
    check_row_index();
    check_mask_fill();
    D_PS2_LazyBegin(); assert(!ps2_lazy_mask[25*640/8]);
    assert(D_PS2_LazyQueue(&s,&face,0));
    ready=1; i=cache_calls; D_PS2_LazyResolve(); assert(cache_calls==i);
    D_PS2_LazyBegin(); lazy_span_count=LAZY_SPANS-1;
    assert(!D_PS2_LazyQueue(&s,&face,0) && !ps2_lazy_active);
    D_PS2_LazyBegin(); lazy_surface_count=LAZY_SURFACES;
    assert(!D_PS2_LazyQueue(&s,&face,0));
    D_PS2_LazyBegin(); s.insubmodel=1; assert(!D_PS2_LazyQueue(&s,&face,0)); s.insubmodel=0;
    r_dowarp=1; assert(!D_PS2_LazyQueue(&s,&face,0)); r_dowarp=0;
    spans[0].u=-1; assert(!D_PS2_LazyQueue(&s,&face,0));
    printf("PASS: 200 exact fallback frames, %d omitted pixels, foreground, cache eviction, capacities and reset\n",omitted);
}
'''
out=ROOT/'build/test-world-lazy'
out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join([prefix,reference,raster,journal,main]))
env=os.environ.copy()
env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
base = ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4','-DPS2_GS_LAZY_FULL_ONLY']
for flags in ([], ['-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_LAZY_PROFILE','-DPS2_LAZY_REJECT_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4','-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4','-DPS2_GS_LAZY_VALUE_FILTER'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4','-DPS2_GS_LAZY_VALUE_FILTER','-DPS2_LAZY_PROFILE'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4','-DPS2_GS_LAZY_VALUE_FILTER','-DPS2_GS_LAZY_FULL_ONLY'], ['-DPS2_GS_LAZY_ROW_INDEX','-DPS2_GS_LAZY_MASK_FILL','-DPS2_GS_LAZY_SKIP_PROJECT','-DPS2_GS_LAZY_BLOCK16','-DPS2_GS_LAZY_EDGE4','-DPS2_GS_LAZY_VALUE_FILTER','-DPS2_GS_LAZY_FULL_ONLY','-DPS2_LAZY_PROFILE']) + (base, base + ['-DPS2_LAZY_PROFILE'], base + ['-DPS2_GS_LAZY_VALUE_FILTER', '-DPS2_GS_LAZY_VALUE_TUNE'], base + ['-DPS2_GS_LAZY_VALUE_FILTER', '-DPS2_GS_LAZY_VALUE_TUNE', '-DPS2_LAZY_PROFILE']):
    subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2',*flags,'-I',str(ROOT/'source'),str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
    subprocess.run([str(out/'test.exe')],check=True,env=env)
