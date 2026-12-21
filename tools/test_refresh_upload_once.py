"""Actual cache/refresh state: skip only the just-completed miss upload."""
import runpy,subprocess,os
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_wide_texture_slot.py'))
c=x['c'];c=c[:c.index('int main(')]
c='''
#ifdef PS2_GS_REFRESH_UPLOAD_ONCE
static unsigned refresh_upload_skips,refresh_upload_last_skips;
#endif
'''+c
c+='static unsigned world_chain_joins,world_chain_qwords,world_chain_joins_last,world_chain_qwords_last;\n'
c+=x['function'](x['s'],'void PS2_GS_WorldChainFinishFrame(void)')+'\n'
c+='#ifdef PS2_GS_REFRESH_UPLOAD_ONCE\n'+x['function'](x['s'],'unsigned PS2_GS_RefreshUploadSkips(void)')+'\n#endif\n'
c+=r"""
static FILE *trace;static unsigned expected_skips,total_skips,total_uploads;
static void exercise(int refresh,int key,int w,int h){
 int before=texture_stats.uploads,before_hits=texture_stats.hits;
 int slot=refresh?PS2_GS_TextureCacheRefresh((void*)(uintptr_t)key,w,h,pixels):PS2_GS_TextureCacheTouch((void*)(uintptr_t)key,w,h,pixels);
 int miss=slot>=0&&texture_stats.hits==before_hits;
 int skipped=refresh&&miss;
 #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
 if(skipped)expected_skips++;
 assert(refresh_upload_skips==expected_skips);
 int expected_uploads=slot<0?0:(!refresh&&!miss?0:1);
 #else
 int expected_uploads=slot<0?0:(refresh?(miss?2:1):(miss?1:0));
 #endif
 assert(texture_stats.uploads-before==expected_uploads);
 total_uploads+=expected_uploads;
 assert(fwrite(&slot,sizeof(slot),1,trace)==1);
 int state[5]={texture_stats.touches,texture_stats.hits,texture_stats.evictions,texture_stats.rejected,(int)texture_use_serial};
 assert(fwrite(state,sizeof(state),1,trace)==1);
 for(int i=0;i<24;i++){
  unsigned info[4]={(unsigned)(uintptr_t)texture_cache[i].key,texture_cache[i].last_used,texture_cache[i].width,texture_cache[i].height};
  assert(fwrite(info,sizeof(info),1,trace)==1);
 }
 if(slot>=0){int ew=1<<texture_log2(w),eh=1<<texture_log2(h),stride=texture_slot_width(slot);
  for(int y=0;y<eh;y++)assert(fwrite(vram[slot].data+y*stride,ew,1,trace)==1);
  if(refresh||miss)for(int y=0;y<eh;y++)for(int x=0;x<ew;x++)assert(vram[slot].data[y*stride+x]==pixels[((2*y+1)*h/(2*eh))*w+(2*x+1)*w/(2*ew)]);
 }
 safe();
}
static void change(int salt){for(int i=0;i<65536;i++)pixels[i]=(unsigned char)((i*31+(i>>8)*17)^salt);}
int main(int argc,char**argv){assert(argc==2);trace=fopen(argv[1],"wb");assert(trace);allocate();
 for(int frame=0;frame<40;frame++){
  reset();expected_skips=0;change(frame);
  exercise(1,1,48,48);change(frame+19);exercise(1,1,48,48);
  exercise(0,2,64,64);change(frame+27);exercise(0,2,64,64);exercise(1,2,64,64);
  exercise(1,3,288,64);change(frame+41);exercise(1,3,288,64);
  exercise(1,3,512,128);exercise(1,3,256,256);
  exercise(1,4,513,1);exercise(1,5,288,129);
  for(int key=20;key<60;key++){change(frame+key);exercise(key%5==0,key,key%2?64:48,32);}
  #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
  total_skips+=expected_skips;PS2_GS_WorldChainFinishFrame();
  assert(PS2_GS_RefreshUploadSkips()==expected_skips&&!refresh_upload_skips);
  PS2_GS_WorldChainFinishFrame();assert(!PS2_GS_RefreshUploadSkips());
  #endif
 }
 assert(fclose(trace)==0);
 #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
 refresh_upload_skips=9;refresh_upload_last_skips=7;PS2_GS_TextureCacheReset();assert(!refresh_upload_skips&&!refresh_upload_last_skips);
 assert(total_skips>0);
 #endif
 printf("SUM %u %u\n",total_uploads,total_skips);
 puts("PASS: actual miss/hit/invalid Refresh, changed same-pointer content, POT/NPOT/wide migration, LRU eviction, ordinary Touch hit behavior, final pixels/metadata/canaries, counter snapshot/reset");
}
"""
out=R/'build/test-refresh-upload-once';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];results=[]
for mode,flags in [('parent',[]),('once',['-DPS2_GS_REFRESH_UPLOAD_ONCE'])]:
 exe=out/(mode+'.exe')
 subprocess.run(['gcc','-std=c11','-O2','-DPS2_GS_WIDE_TEXTURE_SLOT','-DPS2_GS_NPOT_SHIFT_RESAMPLE',*flags,str(src),'-o',str(exe)],check=True,env=env)
 result=subprocess.check_output([str(exe),str(out/(mode+'.trace'))],text=True,env=env);print(result,end='');results.append(list(map(int,result.splitlines()[0].split()[1:])))
assert (out/'parent.trace').read_bytes()==(out/'once.trace').read_bytes()
assert results[0][0]-results[1][0]==results[1][1]
print('PASS: full per-operation cache metadata/pixel traces match across2040 calls; uploads',results[0][0],'->',results[1][0],', exactly',results[1][1],'duplicate first-refresh uploads avoided')
