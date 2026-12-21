"""Run production mesh splitting on synthetic edges and local BSP fixtures."""
import os
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs_mesh.c').read_text()
source = source[source.index('static ps2_gs_mesh_stats_t mesh_stats;'):]
prefix = r'''
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#define PS2_GS_WORLD_TJUNCTION_MESH
#define PS2_GS_WORLD_PROBE_MAX_VERTS 24
typedef struct {float position[3];} mvertex_t;
typedef struct {unsigned short v[2];} medge_t;
typedef struct {int width,height;} texture_t;
typedef struct {float vecs[2][4];texture_t *texture;} texinfo_t;
typedef struct ps2_gs_vertex_s {float position[3],texcoord[2],lightmapcoord[2];} ps2_gs_vertex_t;
typedef struct ps2_gs_poly_s {int numverts,numtriangles;ps2_gs_vertex_t verts[1];} ps2_gs_poly_t;
typedef struct {int surfaces,vertices,triangles,bytes,junction_vertices,junction_overflows;} ps2_gs_mesh_stats_t;
typedef struct model_s {int numvertexes;mvertex_t *vertexes;medge_t *edges;int *surfedges;} model_t;
typedef struct msurface_s {int numedges,firstedge,texturemins[2],extents[2];texinfo_t *texinfo;ps2_gs_poly_t *ps2_gs_poly;} msurface_t;
static void Sys_Error(const char *s){fprintf(stderr,"%s\n",s);abort();}
static void *Hunk_AllocName(int size,const char *s){(void)s;return calloc(1,size);}
#define VectorCopy(a,b) memcpy(b,a,3*sizeof(float))
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
'''
main = r'''
int main(int argc,char **argv){
 texture_t tex={128,128};texinfo_t ti={{{1,0,0,0},{0,1,0,0}},&tex};
 if(argc==1){
  /* Two exact junctions plus a duplicate and an off-edge near miss. */
  mvertex_t v[]={{{0,0,0}},{{100,0,0}},{{100,100,0}},{{0,100,0}},
   {{25,0,0}},{{75,0,0}},{{25,0,0}},{{50,.01f,0}},{{0,50,0}}};
  medge_t e[]={{{0,1}},{{1,2}},{{2,3}},{{3,0}}};int se[]={0,1,2,3};
  model_t m={9,v,e,se};msurface_t s={4,0,{0,0},{128,128},&ti,0};
  PS2_GS_MeshBegin(&m);PS2_GS_BuildSurfaceMesh(&m,&s);
  assert(s.ps2_gs_poly->numverts==7);
  assert(s.ps2_gs_poly->verts[1].position[0]==25);
  assert(s.ps2_gs_poly->verts[2].position[0]==75);
  assert(s.ps2_gs_poly->verts[6].position[1]==50);
  assert(mesh_stats.junction_vertices==3);
  free(s.ps2_gs_poly);PS2_GS_MeshEnd();assert(!junction_order&&!junction_model);
  /* Overflow falls back to the intact original boundary. */
  mvertex_t many[30];memcpy(many,v,4*sizeof(v[0]));
  for(int i=4;i<30;i++)many[i]=(mvertex_t){{(float)(i-3),0,0}};
  m.numvertexes=30;m.vertexes=many;
  PS2_GS_MeshBegin(&m);PS2_GS_BuildSurfaceMesh(&m,&s);
  assert(s.ps2_gs_poly->numverts==4&&mesh_stats.junction_overflows==1);
  free(s.ps2_gs_poly);PS2_GS_MeshEnd();
  puts("PASS: sorted forward/reverse junction insertion, duplicate rejection, off-edge rejection, bounded overflow and temporary-index release");
 }else{
  FILE *f=fopen(argv[1],"rb");assert(f);unsigned int n[4];assert(fread(n,4,4,f)==4);
  model_t m={0};m.numvertexes=n[0];m.vertexes=malloc(n[0]*12);m.edges=malloc(n[1]*4);m.surfedges=malloc(n[2]*4);
  assert(fread(m.vertexes,12,n[0],f)==n[0]);assert(fread(m.edges,4,n[1],f)==n[1]);assert(fread(m.surfedges,4,n[2],f)==n[2]);
  PS2_GS_MeshBegin(&m);
  for(unsigned int i=0;i<n[3];i++){
   int face[2];assert(fread(face,4,2,f)==2);
   msurface_t s={face[1],face[0],{0,0},{128,128},&ti,0};
   PS2_GS_BuildSurfaceMesh(&m,&s);
   assert(s.ps2_gs_poly->numverts>=s.numedges);
   free(s.ps2_gs_poly);
  }
  printf("BSP: faces=%d inserted=%d overflow=%d\n",mesh_stats.surfaces,mesh_stats.junction_vertices,mesh_stats.junction_overflows);
  assert(mesh_stats.junction_vertices>0);
  PS2_GS_MeshEnd();free(m.vertexes);free(m.edges);free(m.surfedges);fclose(f);
 }
}
'''
out = ROOT / 'build/test-world-tjunction-mesh'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(prefix + source + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', str(cfile), '-lm', '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
pak_path = ROOT / 'id1/PAK0.PAK'
if pak_path.exists():
    pak = pak_path.read_bytes()
    offset, size = struct.unpack_from('<ii', pak, 4)
    for entry in range(offset, offset + size, 64):
        name, pos, length = struct.unpack_from('<56sii', pak, entry)
        name = name.split(b'\0')[0].decode()
        if name not in ('maps/start.bsp', 'maps/e1m1.bsp'):
            continue
        bsp = pak[pos:pos+length]
        lumps = [struct.unpack_from('<ii', bsp, 4+i*8) for i in range(15)]
        def lump(i):
            a, n = lumps[i]
            return bsp[a:a+n]
        faces = [struct.pack('<ii', first, count)
                 for plane, side, first, count, tex, styles, light in
                 struct.iter_unpack('<Hhihh4si', lump(7))]
        fixture = out / (Path(name).stem+'.bin')
        fixture.write_bytes(struct.pack('<4I', len(lump(3))//12,
                            len(lump(12))//4, len(lump(13))//4, len(faces))
                            + lump(3) + lump(12) + lump(13) + b''.join(faces))
        print(name, flush=True)
        subprocess.run([str(exe), str(fixture)], check=True, env=env)
