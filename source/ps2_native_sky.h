/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PS2_NATIVE_SKY_H
#define PS2_NATIVE_SKY_H
#define PS2_SKY_MAX_TRIANGLES 4096
#define PS2_SKY_CLIP_VERTS 32
typedef struct { float x, y, q; } ps2_sky_point_t;
typedef struct { float x, y, q, s, t; } ps2_sky_vertex_t;
typedef struct {
 float forward[3], right[3], up[3];
 float cx, cy, ix, iy, phase;
 int left, top, right_edge, bottom;
} ps2_sky_view_t;
#ifdef PS2_SKY_IMPLEMENTATION
/* Match D_Sky_uv_To_st's stretched, normalized world ray; UV remains unwrapped.
 * Repeating GS ST avoids interpolating across the 127 -> 0 wrap seam. */
static int ps2_sky_sample(const ps2_sky_view_t *view, ps2_sky_vertex_t *v)
{
 float ray[3], length, u = (v->x-view->cx)*view->ix;
 float w = (view->cy-v->y)*view->iy;
 int i;
 for(i=0;i<3;i++) ray[i]=view->forward[i]+u*view->right[i]+w*view->up[i];
 ray[2]*=3.0f;
 length=sqrtf(ray[0]*ray[0]+ray[1]*ray[1]+ray[2]*ray[2]);
 if(!isfinite(length)||length<0.000001f||!isfinite(view->phase)||fabsf(view->phase)>16384.0f)return 0;
 v->s=(view->phase+378.0f*ray[0]/length)/128.0f;
 v->t=(view->phase+378.0f*ray[1]/length)/128.0f;
 return isfinite(v->s)&&isfinite(v->t);
}
static float ps2_sky_distance(const ps2_sky_point_t *v,int plane,float boundary)
{ return plane==0?v->x-boundary:plane==1?boundary-v->x:plane==2?v->y-boundary:boundary-v->y; }
static int ps2_sky_clip(const ps2_sky_point_t *in,int n,ps2_sky_point_t *out,int plane,float boundary)
{
 int i,count=0;
 for(i=0;i<n;i++){
  const ps2_sky_point_t *a=&in[i],*b=&in[(i+1)%n];
  float da=ps2_sky_distance(a,plane,boundary),db=ps2_sky_distance(b,plane,boundary);
  if(!isfinite(da)||!isfinite(db))return -1;
  if(da>=0){if(count==PS2_SKY_CLIP_VERTS)return -1;out[count++]=*a;}
  if((da>=0)!=(db>=0)){
   float f=da/(da-db); ps2_sky_point_t *v;
   if(!isfinite(f)||count==PS2_SKY_CLIP_VERTS)return -1;
   v=&out[count++];v->x=a->x+(b->x-a->x)*f;v->y=a->y+(b->y-a->y)*f;v->q=a->q+(b->q-a->q)*f;
   if(!isfinite(v->x)||!isfinite(v->y)||!isfinite(v->q))return -1;
   /* Adjacent cells must pack the identical shared boundary. */
   if(plane<2)v->x=boundary;else v->y=boundary;
  }
 }
 return count;
}
/* Bounded cell clipping preserves BSP coverage and its affine inverse-depth
 * plane. All work is staged before presenting any color; callers roll back on
 * failure and retain complete Software recovery. Cells are at most 16x16. */
static int ps2_sky_tessellate(const ps2_sky_point_t *polygon,int count,const ps2_sky_view_t *view,
 ps2_sky_vertex_t triangles[][3],int *used,int capacity)
{
 float minx=2047,miny=2047,maxx=-2047,maxy=-2047;
 int i,x,y,initial=*used;
 if(!polygon||!view||!triangles||initial<0||capacity<initial)return 0;
 if(count<3||count>24||view->left<0||view->top<0||view->right_edge>2047||view->bottom>2047||
 view->left>=view->right_edge||view->top>=view->bottom||!isfinite(view->ix)||!isfinite(view->iy))return 0;
 for(i=0;i<count;i++){
  if(!isfinite(polygon[i].x)||!isfinite(polygon[i].y)||!isfinite(polygon[i].q)||polygon[i].q<=0||polygon[i].q>0.2f)return 0;
  if(polygon[i].x<minx)minx=polygon[i].x;
  if(polygon[i].x>maxx)maxx=polygon[i].x;
  if(polygon[i].y<miny)miny=polygon[i].y;
  if(polygon[i].y>maxy)maxy=polygon[i].y;
 }
 if(minx<view->left)minx=view->left;
 if(maxx>view->right_edge)maxx=view->right_edge;
 if(miny<view->top)miny=view->top;
 if(maxy>view->bottom)maxy=view->bottom;
 if(minx>=maxx||miny>=maxy)return 1;
 for(y=(int)floorf(miny/16)*16;y<maxy;y+=16)for(x=(int)floorf(minx/16)*16;x<maxx;x+=16){
  ps2_sky_point_t a[PS2_SKY_CLIP_VERTS],b[PS2_SKY_CLIP_VERTS],*in=a,*out=b,*swap;
  float bounds[4]={(float)(x>view->left?x:view->left),(float)(x+16<view->right_edge?x+16:view->right_edge),
   (float)(y>view->top?y:view->top),(float)(y+16<view->bottom?y+16:view->bottom)};
  int n=count,plane;
  memcpy(a,polygon,count*sizeof(*a));
  for(plane=0;plane<4&&n>=3;plane++){
   n=ps2_sky_clip(in,n,out,plane,bounds[plane]);
   if(n<0)goto fail;
   swap=in;in=out;out=swap;
  }
  for(i=1;i<n-1;i++){
   int corner;int indices[3]={0,i,i+1};
   float area=(in[i].x-in[0].x)*(in[i+1].y-in[0].y)-(in[i+1].x-in[0].x)*(in[i].y-in[0].y);
   if(fabsf(area)<0.00001f)continue;
   if(*used>=capacity)goto fail;
   for(corner=0;corner<3;corner++){
    ps2_sky_vertex_t *v=&triangles[*used][corner];const ps2_sky_point_t *p=&in[indices[corner]];
    v->x=p->x;v->y=p->y;v->q=p->q;
    if(!ps2_sky_sample(view,v))goto fail;
   }
   (*used)++;
  }
 }
 return 1;
fail: *used=initial;return 0;
}
#endif
#endif
