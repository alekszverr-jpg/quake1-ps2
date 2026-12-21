"""Replay production paired drawing with different DMA packet boundaries."""
import runpy,subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_world_pair_geometry_reuse.py'))
s=x['s'];function=x['function']
coalescer='\n'.join(function(s[s.index(n+'\n{'):],n) for n in ('static void flush_world_pair_packet(void)','static void begin_world_batch_packets(void)','static void end_world_batch_packets(void)','static void send_world_pair_packet(void)'))
setup=x['setup'].replace('#define GS_WORLD_PAIR_ITEMS GS_DMA_PACKET_ITEMS', '#ifdef PS2_GS_WORLD_BATCH_PACKETS\n#define GS_WORLD_PAIR_ITEMS 512\n#else\n#define GS_WORLD_PAIR_ITEMS GS_DMA_PACKET_ITEMS\n#endif\nstatic int world_batch_packet_active;')
setup=setup.replace('body[GS_DMA_PACKET_ITEMS*2+2]','body[GS_WORLD_PAIR_ITEMS*2+2]')
setup=setup.replace('static void event(uint64 x){', 'static FILE *event_file;static void event(uint64 x){if(event_file)assert(fwrite(&x,sizeof(x),1,event_file)==1);')
setup=setup.replace('size<=257','size<=GS_WORLD_PAIR_ITEMS+1').replace('event(size);for(int i=0;i<size*2;i++)event(p[i]);','for(int i=2;i<size*2;i++)event(p[i]);')
main=x['main'].replace('int main(void)', 'int main(int argc,char **argv)');a=main.index(' /* Exact-fit');b=main.index(' for(int trial',a)
main=main[:a]+r"""
 world_pair_active=1;
 emit_test_packet(8);emit_test_packet(GS_WORLD_PAIR_ITEMS-8);assert(world_pair_writes==GS_WORLD_PAIR_ITEMS);
 emit_test_packet(1);assert(world_pair_writes==1);
 flush_world_pair_packet();world_pair_active=0;
 /* Boundary tests differ in body length: reset semantic comparison. */
 trace_hash=1469598103934665603ULL;packets=0;assert(argc==2);event_file=fopen(argv[1],"wb");assert(event_file);
 #ifdef PS2_GS_WORLD_BATCH_PACKETS
 begin_world_batch_packets();
 #endif
"""+main[b:]
main=main.replace('assert(!world_pair_active&&!world_pair_writes);','assert(!world_pair_active);\n#ifndef PS2_GS_WORLD_BATCH_PACKETS\nassert(!world_pair_writes);\n#endif')
main=main.replace('face.vertices[0].q+=.0001f;draw_world_surface_geometry', 'flush_world_pair_packet();face.vertices[0].q+=.0001f;draw_world_surface_geometry')
# Counters are CPU events: hash separately from delayed GPU stream.
main=main.replace('event(texture_stats.world_drawn);event(texture_stats.world_triangles);event(world_colour_frame_lightmaps);event(span_calls);event(span_pass);','')
main=main.replace(' for(int i=0;i<8;i++)assert(', ' #ifdef PS2_GS_WORLD_BATCH_PACKETS\n end_world_batch_packets();assert(!world_batch_packet_active);\n #endif\n assert(!world_pair_writes&&!world_pair_active);\n for(int i=0;i<8;i++)assert(')
main=main.replace('coalescer_calls);','texture_stats.world_drawn+texture_stats.world_triangles+world_colour_frame_lightmaps+span_calls+span_pass);')
main=main.replace(' printf("%llu', ' assert(fclose(event_file)==0);event_file=0;\n printf("%llu')
c='\n'.join((x['prefix'],x['harness'],x['macros'],setup,coalescer,x['cache'],x['wrappers'],x['builder'],x['span_draw'],x['center'],x['geometry'],x['rest'],main))
out=R/'build/test-world-batch-packets';out.mkdir(exist_ok=True);src=out/'test.c';src.write_text(c)
results=[]
for mode in ('baseline','batch'):
 exe=out/(mode+'.exe');args=[str(x['cc']),'-std=c99','-O2',str(src),'-lm','-o',str(exe),'-DPS2_GS_WORLD_PAIR_GEOMETRY_REUSE','-DPS2_GS_WORLD_PACKET_DIRECT']
 if mode=='batch':args.append('-DPS2_GS_WORLD_BATCH_PACKETS')
 subprocess.run(args,check=True,env=x['env']);results.append(subprocess.check_output([str(exe),str(out/(mode+'.trace'))],env=x['env']).split())
a,b=results
assert (out/'baseline.trace').read_bytes()==(out/'batch.trace').read_bytes()
assert a[0]==b[0] and a[2:]==b[2:],results
assert int(b[1])<int(a[1]),results
print('PASS: identical ordered AD register/value stream and upload barriers over2400 actual pairs, brush/spans, debug/depth, independent lighting; canaries/exact-fit/overflow; packets',a[1].decode(),'->',b[1].decode())
# Actual pass scopes after sky/setup and before dynamic lights/state restoration.
start=s.index('static void draw_world_batch(void)');end=s.index('void gs_set_viewmodel_overlay',start);draw=s[start:end]
assert draw.index('draw_native_sky(')<draw.index('begin_world_batch_packets();')
assert draw.index('end_world_batch_packets();')<draw.index('draw_direct_dynamic_lights();')<draw.index('GIF_TAG_AD(gs_dma_buf, 4')
assert draw.count('begin_world_batch_packets();')==draw.count('end_world_batch_packets();')==1
upload=function(s,'static void upload_image(')
assert upload.index('flush_world_pair_packet();')<upload.index('draw_texture_transfer(')<upload.index('draw_texture_flush(')<upload.index('dma_channel_send_chain(')<upload.index('dma_channel_wait(')
print('PASS: real pass boundaries and all upload/texture flush/send/wait ordering retained')
