"""Actual row/map resampling against the original division implementation."""
import runpy,subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_shift_resample.py'))
c=x['c']
# Apply row optimization only to the second actual production implementation.
c=c.replace('#define PS2_GS_NPOT_SHIFT_RESAMPLE', '#define PS2_GS_NPOT_ROW_RESAMPLE\n#define PS2_GS_NPOT_SHIFT_RESAMPLE',1)
marker='#define PS2_GS_NPOT_ROW_RESAMPLE'
helper=r"""
static unsigned source_rows,repeat_rows;static int source_width,source_height;
static void *checked_row_copy(void *dst,const void*src,size_t n){
 uintptr_t d=(uintptr_t)dst,p=(uintptr_t)src,first=(uintptr_t)new_image.data;
 assert(d>=first&&d+n<=first+65536&&n>=1&&n<=512);
 if(p>=first&&p<first+65536){assert(p+n==d);repeat_rows++;}
 else{assert(p>=(uintptr_t)input.data&&p+n<=(uintptr_t)input.data+source_width*source_height);source_rows++;}
 return memcpy(dst,src,n);
}
#define memcpy checked_row_copy
"""
c=c.replace(marker,helper+marker,1)
# Do not instrument the independent oracle or test setup.
a=c.index('static unsigned cases;');c=c[:a]+'#undef memcpy\n'+c[a:]
c=c.replace('memset(&input,0xa5', 'source_width=w;source_height=h;\n memset(&input,0xa5')
c=c.replace(' printf("PASS:', ' assert(source_rows>0&&repeat_rows>0);printf("Row copy branches: source %u repeated %u\\n",source_rows,repeat_rows);\n printf("PASS:')
out=R/'build/test-row-resample';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c);exe=out/'test.exe'
subprocess.run(['gcc','-std=c11','-O2',str(src),'-o',str(exe)],check=True,env=x['env'])
subprocess.run([str(exe)],check=True,env=x['env'])
print('PASS: A271R actual full row/map pixels match original division output; full-width and repeated-row copies hit checked source/destination bounds and do not overlap')
