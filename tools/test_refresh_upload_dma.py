"""Actual Refresh plus real upload body/SDK tags: only identical repeats removed."""
import runpy,subprocess,struct
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_world_upload_chain.py'));c,s,function=x['c'],x['s'],x['function']
c=c[:c.index('int main(int argc')]
c='#ifdef PS2_GS_REFRESH_UPLOAD_ONCE\nstatic unsigned refresh_upload_skips,refresh_upload_last_skips;\n#endif\n'+c
c=c.replace('static unsigned char pixels[65536];','static unsigned char pixels[65536],texture_resample_pixels[65536];')
c=c.replace('if(address==((u32)(unsigned long)pixels&0x7fffffff))src=pixels;', 'if(address==((u32)(unsigned long)pixels&0x7fffffff))src=pixels;\n   if(address==((u32)(unsigned long)texture_resample_pixels&0x7fffffff))src=texture_resample_pixels;')
c+=function(s,'static int texture_log2(')+'\n'+function(s,'static const unsigned char *texture_upload_pixels(')
c+=r"""
#define GS_PSM_8 19
static struct {int uploads;} texture_stats;
static struct {uint32 address;} texture_cache[1]={{8192}};
static int texture_slot_width(int slot){assert(slot==0);return 256;}
static int PS2_GS_TextureCacheTouch(const void*key,int w,int h,const unsigned char*p){
 if(key==(void*)1)return 0;
 int ew,eh;const unsigned char*d=texture_upload_pixels(p,w,h,&ew,&eh);
 upload_image(8192,256,GS_PSM_8,ew,eh,(void*)d,ew*eh);texture_stats.uploads++;return 0;
}
"""+function(s,'int PS2_GS_TextureCacheRefresh(')
c+=r"""
int main(int argc,char**argv){assert(argc==2);FILE*f=fopen(argv[1],"wb");assert(f);
 for(int trial=0;trial<520;trial++){
  memset(&chain_guard,0xa5,sizeof(chain_guard));memset(&pair_guard,0xc3,sizeof(pair_guard));
  int writes=trial%513;world_pair_writes=writes;world_pair_active=1;
  for(int i=0;i<writes;i++){world_pair_dma[2+i*2]=(u64)trial*1000+i;world_pair_dma[3+i*2]=i%128;}
  for(int i=0;i<65536;i++)pixels[i]=(unsigned char)(i*37+trial);
  unsigned char original[65536];memcpy(original,pixels,65536);
  int w=1+trial%32,h=1+(trial*7)%32,hit=trial&1;
  nreceived=send_normal=send_chain=waits=flushes=0;texture_stats.uploads=trial*10;
  assert(PS2_GS_TextureCacheRefresh(hit?(void*)1:(void*)2,w,h,pixels)==0);
  #ifdef PS2_GS_REFRESH_UPLOAD_ONCE
  int expected=1;
  #else
  int expected=hit?1:2;
  #endif
  assert(!world_pair_writes&&send_chain==expected&&waits==expected&&flushes==expected&&!send_normal);
  assert(!memcmp(original,pixels,65536));
  for(int i=0;i<64;i++)assert(((unsigned char*)chain_guard.pre)[i]==0xa5&&((unsigned char*)chain_guard.post)[i]==0xa5&&((unsigned char*)pair_guard.pre)[i]==0xc3&&((unsigned char*)pair_guard.post)[i]==0xc3);
  assert(fwrite(&nreceived,sizeof(nreceived),1,f)==1&&fwrite(received,16,nreceived,f)==(size_t)nreceived);
 }
 assert(fclose(f)==0);
}
"""
out=R/'build/test-refresh-upload-dma';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
for mode,flags in [('parent',[]),('once',['-DPS2_GS_REFRESH_UPLOAD_ONCE'])]:
 exe=out/(mode+'.exe');sdk=x['sdk']
 subprocess.run(['gcc','-std=c11','-O2','-D_EE','-I'+str(R/'source'),'-I'+str(sdk/'common/include'),'-I'+str(sdk/'ee/include'),'-DPS2_GS_WORLD_UPLOAD_CHAIN','-DPS2_GS_NPOT_RESAMPLE','-DPS2_GS_NPOT_SHIFT_RESAMPLE','-DPS2_GS_WIDE_TEXTURE_SLOT',*flags,str(src),'-o',str(exe)],check=True,env=x['env'])
 subprocess.run([str(exe),str(out/(mode+'.trace'))],check=True,env=x['env'])
def traces(path):
 data=path.read_bytes();a=0;out=[]
 while a<len(data):
  n=struct.unpack_from('<I',data,a)[0];a+=4;out.append(data[a:a+n*16]);a+=n*16
 return out
old,new=traces(out/'parent.trace'),traces(out/'once.trace');assert len(old)==len(new)==520
for i,(a,b) in enumerate(zip(old,new)):
 if i&1:assert a==b
 else:
  geom=(i%513+1)*16 if i%513 else 0
  assert a[:len(b)]==b and a[len(b):]==b[geom:]
print('PASS:520 actual Refresh/SDK DMA cases,0..512 pending writes; unchanged hit GIF trace, exact first miss chain retained, removed suffix is only an identical transfer, source/canaries/cache/send/wait order preserved')
