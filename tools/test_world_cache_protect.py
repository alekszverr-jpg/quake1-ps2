"""Actual cache plus actual world dispatch: same drawn pixels with fewer cyclic misses."""
import runpy,subprocess,os
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_wide_texture_slot.py'));s,c,function=x['s'],x['c'],x['function']
c=c[:c.index('int main(')]
c=c.replace('static gs_texture_slot_t texture_cache[24];','''
#ifdef PS2_GS_WORLD_CACHE_PROTECT
static int world_cache_policy_active;
static unsigned world_cache_hits,world_cache_misses,world_cache_avoids;
static unsigned world_cache_last_hits,world_cache_last_misses,world_cache_last_avoids;
static unsigned char world_cache_protected[24];
static void end_world_cache_policy(void);
#endif
#ifdef PS2_GS_REFRESH_UPLOAD_ONCE
static unsigned refresh_upload_skips,refresh_upload_last_skips;
#endif
static gs_texture_slot_t texture_cache[24];''')
c=c.replace('ambient_light,lightmap_scales[4],brush;', 'ambient_light,lightmap_scales[4],brush,depth_safe,id;').replace('world_batch[200]','world_batch[800]')
c+='\n#ifdef PS2_GS_WORLD_CACHE_PROTECT\n'+'\n'.join(function(s,n) for n in ('static void begin_world_cache_policy(', 'static void release_world_cache_group(', 'static void end_world_cache_policy('))+'\n#endif\n'
c+='static unsigned world_chain_joins,world_chain_qwords,world_chain_joins_last,world_chain_qwords_last;\n'+function(s,'void PS2_GS_WorldChainFinishFrame(')+'\n'
c+='#ifdef PS2_GS_WORLD_CACHE_PROTECT\n'+function(s,'void PS2_GS_WorldCacheStats(')+'\n#endif\n'
c+=r"""
#define PS2_GS_WORLD_COLOR_COMPARE
#define PS2_GS_GLQUAKE_WORLD
#define PS2_GS_GLQUAKE_PAIRED_PASSES
static FILE *trace;
static unsigned char sources[64][65536];
static int draw_colour=1;
static unsigned drawn,total_hits,total_misses,total_avoids;
static void draw_world_surface_pair(const gs_world_batch_surface_t *surface,const gs_world_batch_surface_t *group,const gs_texture_slot_t *slot,int colour){
 assert(colour==draw_colour);int index=(int)(slot-texture_cache);
 assert(texture_slot_fits(index,group->texture_width,group->texture_height));
 assert(slot->key==group->key&&slot->width==group->texture_width&&slot->height==group->texture_height);
 int logical[5]={(int)(uintptr_t)group->key,group->texture_width,group->texture_height,surface->id,colour};
 assert(fwrite(logical,sizeof(logical),1,trace)==1);drawn++;
 int ew=1<<texture_log2(group->texture_width),eh=1<<texture_log2(group->texture_height),stride=texture_slot_width(index);
 /* Full texture on its first face, selected samples on all subsequent faces. */
 if(surface==group)for(int y=0;y<eh;y++){
  for(int x=0;x<ew;x++)assert(vram[index].data[y*stride+x]==group->texture_pixels[((2*y+1)*group->texture_height/(2*eh))*group->texture_width+(2*x+1)*group->texture_width/(2*ew)]);
  assert(fwrite(vram[index].data+y*stride,ew,1,trace)==1);
 }
 safe();
}
static void dispatch(void){int group_index;
"""
draw=s[s.index('static void draw_world_batch(void)'):s.index('void gs_set_viewmodel_overlay')]
a=draw.index('    #ifdef PS2_GS_WORLD_CACHE_PROTECT\n    begin_world_cache_policy(draw_colour);')
b=draw.index('\n\t#endif\n\t#ifdef PS2_GS_WORLD_COLOR_COMPARE\n\tif (draw_colour)',a)
c+=draw[a:b]+'\n}\n'
c+=r"""
int main(int argc,char**argv){assert(argc==2);trace=fopen(argv[1],"wb");assert(trace);allocate();reset();
 for(int k=0;k<64;k++)for(int i=0;i<65536;i++)sources[k][i]=(unsigned char)(k*13+i*37+(i>>8));
 for(int frame=0;frame<60;frame++){
  int groups=frame<40?31:(frame==59?40:20+frame%21);
  draw_colour=!(frame>=50&&frame%4==0);
  world_batch_count=frame==59?800:groups*3;
  for(int k=0;k<groups;k++)if(k%7==0)for(int i=0;i<65536;i++)sources[k][i]=(unsigned char)(frame*19+k*13+i*37+(i>>8));
  for(int i=0;i<world_batch_count;i++){
   int k=i%groups,w=k>=29?288:48,h=k>=29?64:32;
   if(frame==55&&k==5){w=513;h=1;}
   if(frame>=40&&frame%3==0&&k==2)w=64; /* same-key dimension migration */
   gs_world_batch_surface_t *p=&world_batch[i];memset(p,0,sizeof(*p));
   p->key=(void*)(uintptr_t)(k+1);p->texture_width=w;p->texture_height=h;p->texture_pixels=sources[k];
   p->brush=k%7==0;p->depth_safe=1;p->id=i;
  }
  dispatch();
  #ifdef PS2_GS_WORLD_CACHE_PROTECT
  assert(!world_cache_policy_active);for(int i=0;i<24;i++)assert(!world_cache_protected[i]);
  if(!draw_colour)assert(!world_cache_hits&&!world_cache_misses&&!world_cache_avoids);
  if(frame>0&&frame<40)assert(world_cache_hits>=20);
  total_hits+=world_cache_hits;total_misses+=world_cache_misses;total_avoids+=world_cache_avoids;
  unsigned h=world_cache_hits,m=world_cache_misses,a=world_cache_avoids;
  PS2_GS_WorldChainFinishFrame();unsigned lh,lm,la;PS2_GS_WorldCacheStats(&lh,&lm,&la);
  assert(lh==h&&lm==m&&la==a&&!world_cache_hits&&!world_cache_misses&&!world_cache_avoids);
  #endif
  /* Outside world dispatch, use original LRU. */
  if(frame>=40)assert(PS2_GS_TextureCacheTouch((void*)1000,64,64,sources[63])>=0);
 }
 assert(drawn>5000&&fclose(trace)==0);
 #ifdef PS2_GS_WORLD_CACHE_PROTECT
 assert(total_hits>0&&total_avoids>0);
 world_cache_policy_active=1;world_cache_protected[0]=1;PS2_GS_TextureCacheReset();
 assert(!world_cache_policy_active&&!world_cache_last_hits&&!world_cache_last_misses&&!world_cache_last_avoids);
 #endif
 printf("SUM %u %u %u %d %u\n",total_hits,total_misses,total_avoids,uploads,drawn);
}
"""
out=R/'build/test-world-cache-protect';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];results=[]
for mode,flags in [('parent',[]),('protect',['-DPS2_GS_WORLD_CACHE_PROTECT'])]:
 exe=out/(mode+'.exe');subprocess.run(['gcc','-std=c11','-O2','-DPS2_GS_WIDE_TEXTURE_SLOT','-DPS2_GS_NPOT_SHIFT_RESAMPLE','-DPS2_GS_REFRESH_UPLOAD_ONCE',*flags,str(src),'-o',str(exe)],check=True,env=env)
 result=subprocess.check_output([str(exe),str(out/(mode+'.trace'))],text=True,env=env);print(result,end='');results.append(list(map(int,result.split()[1:])))
assert (out/'parent.trace').read_bytes()==(out/'protect.trace').read_bytes()
assert results[1][3]<results[0][3] and results[0][4]==results[1][4],results
print('PASS:60 actual multi-frame world dispatch/cache passes (including800 queued faces), identical group/face order and complete drawn texture bytes; mutable refreshes, wide lanes, dimension migration, outside-world LRU and reset; synthetic uploads',results[0][3],'->',results[1][3])
