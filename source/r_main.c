#include "ps2_world_lazy.h"
#include "ps2_frame_profile.h"
/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// r_main.c

#include "quakedef.h"
#include "r_local.h"
#include "ps2_a305p.h"
#include "ps2_world_audit.h"
#include "ps2_hall_audit.h"
#ifdef PS2_GS_WARP
#include "ps2_warp.h"
#endif
#ifdef PS2_SCENE_BENCH
#include "ps2_scene_bench.h"
#endif
#ifdef PS2_EXPERIMENTAL_GS
#include "ps2_gs_texture.h"
#endif

//define	PASSAGES

#ifdef PS2_GS_GLQUAKE_DEBUG
static cvar_t gs_world_debug = {"gs_world_debug", "0"};
#ifdef PS2_GS_GLQUAKE_LIGHTING
int PS2_GS_WorldFullbright(void)
{
	return r_fullbright.value || !cl.worldmodel || !cl.worldmodel->lightdata;
}
#endif
int PS2_GS_WorldDebugMode(void)
{
	int mode = (int)gs_world_debug.value;
	return mode >= 0 && mode <= 4 ? mode : 0;
}
static void R_GSCompare_f(void)
{
	int mode = (PS2_GS_WorldDebugMode() + 1) % 5;
	Cvar_SetValue("gs_world_debug", mode);
	Con_Printf("GS compare: %s\n", mode == 0 ? "NORMAL" :
		mode == 1 ? "SOFTWARE REFERENCE" : mode == 2 ?
		"GS LIGHTMAPS (cached brushes red)" : mode == 3 ?
		"GS LIGHTMAPS, WEAPON HIDDEN" : "GS EXACT COVERAGE (NO EXPANSION)");
}
#endif

#ifdef PS2_ENT_PROFILE
double ps2_ent_seconds[ENT_BUCKETS];
unsigned ps2_ent_samples;
static int ent_bucket = -1;
static double ent_stamp;

void PS2_EntReset(void)
{
	memset(ps2_ent_seconds, 0, sizeof(ps2_ent_seconds));
	ps2_ent_samples = 0;
	ent_bucket = -1;
}

int PS2_EntEnter(int bucket)
{
	int previous = ent_bucket;
	double now;
	if (previous < 0) return -1;
	now = Sys_FloatTime();
	ps2_ent_seconds[previous] += now - ent_stamp;
	ent_stamp = now;
	ent_bucket = bucket;
	return previous;
}

void PS2_EntLeave(int previous)
{
	if (previous >= 0) PS2_EntEnter(previous);
}

void PS2_EntStart(void)
{
	ent_bucket = -1;
	/* Exclude loading/first timedemo frame; count our own rendered samples. */
	if (!cls.timedemo || host_framecount <= cls.td_startframe + 1) return;
	ent_bucket = ENT_OTHER;
	ent_stamp = Sys_FloatTime();
	ps2_ent_samples++;
}

void PS2_EntStop(void)
{
	if (ent_bucket >= 0)
	{
		PS2_EntEnter(ENT_OTHER);
		ent_bucket = -1;
	}
}
#endif

void		*colormap;
vec3_t		viewlightvec;
alight_t	r_viewlighting = {128, 192, viewlightvec};
float		r_time1;
int			r_numallocatededges;
qboolean	r_drawpolys;
qboolean	r_drawculledpolys;
qboolean	r_worldpolysbacktofront;
qboolean	r_recursiveaffinetriangles = true;
int			r_pixbytes = 1;
float		r_aliasuvscale = 1.0;
int			r_outofsurfaces;
int			r_outofedges;

qboolean	r_dowarp, r_dowarpold, r_viewchanged;
qboolean	r_frame_warped;
#ifdef PS2_GS_WARP_NATIVE
qboolean r_native_warp_view;
qboolean r_native_warp_water_visible;
#endif

int			numbtofpolys;
btofpoly_t	*pbtofpolys;
mvertex_t	*r_pcurrentvertbase;

int			c_surf;
int			r_maxsurfsseen, r_maxedgesseen, r_cnumsurfs;
qboolean	r_surfsonstack;
int			r_clipflags;

byte		*r_warpbuffer;

byte		*r_stack_start;

qboolean	r_fov_greater_than_90;

//
// view origin
//
vec3_t	vup, base_vup;
vec3_t	vpn, base_vpn;
vec3_t	vright, base_vright;
vec3_t	r_origin;

//
// screen size info
//
refdef_t	r_refdef;
float		xcenter, ycenter;
float		xscale, yscale;
float		xscaleinv, yscaleinv;
float		xscaleshrink, yscaleshrink;
float		aliasxscale, aliasyscale, aliasxcenter, aliasycenter;

int		screenwidth;

float	pixelAspect;
float	screenAspect;
float	verticalFieldOfView;
float	xOrigin, yOrigin;

mplane_t	screenedge[4];

//
// refresh flags
//
int		r_framecount = 1;	// so frame counts initialized to 0 don't match
int		r_visframecount;
int		d_spanpixcount;
int		r_polycount;
int		r_drawnpolycount;
int		r_wholepolycount;

#define		VIEWMODNAME_LENGTH	256
char		viewmodname[VIEWMODNAME_LENGTH+1];
int			modcount;

int			*pfrustum_indexes[4];
int			r_frustum_indexes[4*6];

int		reinit_surfcache = 1;	// if 1, surface cache is currently empty and
								// must be reinitialized for current cache size

mleaf_t		*r_viewleaf, *r_oldviewleaf;

texture_t	*r_notexture_mip;

float		r_aliastransition, r_resfudge;

int		d_lightstylevalue[256];	// 8.8 fraction of base light value

float	dp_time1, dp_time2, db_time1, db_time2, rw_time1, rw_time2;
float	se_time1, se_time2, de_time1, de_time2, dv_time1, dv_time2;

#if defined(PS2_DIAGNOSTIC_METRICS) && defined(PS2_GS_DIRECT_POLY_WORLD)
extern float ps2_surface_draw_time;
extern float ps2_surface_cache_time;
extern float ps2_surface_color_time;
extern float ps2_surface_z_time;
#endif

void R_MarkLeaves (void);

cvar_t	r_draworder = {"r_draworder","0"};
cvar_t	r_speeds = {"r_speeds","0"};
cvar_t	r_timegraph = {"r_timegraph","0"};
cvar_t	r_graphheight = {"r_graphheight","10"};
cvar_t	r_clearcolor = {"r_clearcolor","2"};
cvar_t	r_waterwarp = {"r_waterwarp","1"};
cvar_t	r_fullbright = {"r_fullbright","0"};
cvar_t	r_drawentities = {"r_drawentities","1"};
cvar_t	r_drawviewmodel = {"r_drawviewmodel","1"};
cvar_t	r_aliasstats = {"r_polymodelstats","0"};
cvar_t	r_dspeeds = {"r_dspeeds","0"};
cvar_t	r_drawflat = {"r_drawflat", "0"};
cvar_t	r_ambient = {"r_ambient", "0"};
cvar_t	r_reportsurfout = {"r_reportsurfout", "0"};
cvar_t	r_maxsurfs = {"r_maxsurfs", "0"};
cvar_t	r_numsurfs = {"r_numsurfs", "0"};
cvar_t	r_reportedgeout = {"r_reportedgeout", "0"};
cvar_t	r_maxedges = {"r_maxedges", "0"};
cvar_t	r_numedges = {"r_numedges", "0"};
cvar_t	r_aliastransbase = {"r_aliastransbase", "200"};
cvar_t	r_aliastransadj = {"r_aliastransadj", "100"};

#ifdef PS2_DIAGNOSTIC_METRICS
#define R_COLLECT_DETAILED_TIMINGS() true
#else
#define R_COLLECT_DETAILED_TIMINGS() (r_dspeeds.value)
#endif

extern cvar_t	scr_fov;

void CreatePassages (void);
void SetVisibilityByPassages (void);

/*
==================
R_InitTextures
==================
*/
void	R_InitTextures (void)
{
	int		x,y, m;
	byte	*dest;
	
// create a simple checkerboard texture for the default
	r_notexture_mip = Hunk_AllocName (sizeof(texture_t) + 16*16+8*8+4*4+2*2, "notexture");
	
	r_notexture_mip->width = r_notexture_mip->height = 16;
	r_notexture_mip->offsets[0] = sizeof(texture_t);
	r_notexture_mip->offsets[1] = r_notexture_mip->offsets[0] + 16*16;
	r_notexture_mip->offsets[2] = r_notexture_mip->offsets[1] + 8*8;
	r_notexture_mip->offsets[3] = r_notexture_mip->offsets[2] + 4*4;
	
	for (m=0 ; m<4 ; m++)
	{
		dest = (byte *)r_notexture_mip + r_notexture_mip->offsets[m];
		for (y=0 ; y< (16>>m) ; y++)
			for (x=0 ; x< (16>>m) ; x++)
			{
				if (  (y< (8>>m) ) ^ (x< (8>>m) ) )
					*dest++ = 0;
				else
					*dest++ = 0xff;
			}
	}	
}

/*
===============
R_Init
===============
*/
void R_Init (void)
{
	int		dummy;
	
// get stack position so we can guess if we are going to overflow
	r_stack_start = (byte *)&dummy;
	
	R_InitTurb ();
	
	Cmd_AddCommand ("timerefresh", R_TimeRefresh_f);	
	Cmd_AddCommand ("pointfile", R_ReadPointFile_f);	
	#ifdef PS2_GS_GLQUAKE_DEBUG
	Cvar_RegisterVariable(&gs_world_debug);
	Cmd_AddCommand("gs_compare", R_GSCompare_f);
	#endif

	Cvar_RegisterVariable (&r_draworder);
	Cvar_RegisterVariable (&r_speeds);
	Cvar_RegisterVariable (&r_timegraph);
	Cvar_RegisterVariable (&r_graphheight);
	Cvar_RegisterVariable (&r_drawflat);
	Cvar_RegisterVariable (&r_ambient);
	Cvar_RegisterVariable (&r_clearcolor);
	Cvar_RegisterVariable (&r_waterwarp);
	Cvar_RegisterVariable (&r_fullbright);
	Cvar_RegisterVariable (&r_drawentities);
	Cvar_RegisterVariable (&r_drawviewmodel);
	Cvar_RegisterVariable (&r_aliasstats);
	Cvar_RegisterVariable (&r_dspeeds);
	Cvar_RegisterVariable (&r_reportsurfout);
	Cvar_RegisterVariable (&r_maxsurfs);
	Cvar_RegisterVariable (&r_numsurfs);
	Cvar_RegisterVariable (&r_reportedgeout);
	Cvar_RegisterVariable (&r_maxedges);
	Cvar_RegisterVariable (&r_numedges);
	Cvar_RegisterVariable (&r_aliastransbase);
	Cvar_RegisterVariable (&r_aliastransadj);

	Cvar_SetValue ("r_maxedges", (float)NUMSTACKEDGES);
	Cvar_SetValue ("r_maxsurfs", (float)NUMSTACKSURFACES);

	view_clipplanes[0].leftedge = true;
	view_clipplanes[1].rightedge = true;
	view_clipplanes[1].leftedge = view_clipplanes[2].leftedge =
			view_clipplanes[3].leftedge = false;
	view_clipplanes[0].rightedge = view_clipplanes[2].rightedge =
			view_clipplanes[3].rightedge = false;

	r_refdef.xOrigin = XCENTERING;
	r_refdef.yOrigin = YCENTERING;

	R_InitParticles ();

// TODO: collect 386-specific code in one place
#if	id386
	Sys_MakeCodeWriteable ((long)R_EdgeCodeStart,
					     (long)R_EdgeCodeEnd - (long)R_EdgeCodeStart);
#endif	// id386

	D_Init ();
}

/*
===============
R_NewMap
===============
*/
void R_NewMap (void)
{
	int		i;
	
// clear out efrags in case the level hasn't been reloaded
// FIXME: is this one short?
	for (i=0 ; i<cl.worldmodel->numleafs ; i++)
		cl.worldmodel->leafs[i].efrags = NULL;
		 	
	r_viewleaf = NULL;
	R_ClearParticles ();

	r_cnumsurfs = r_maxsurfs.value;

	if (r_cnumsurfs <= MINSURFACES)
		r_cnumsurfs = MINSURFACES;

	if (r_cnumsurfs > NUMSTACKSURFACES)
	{
		surfaces = Hunk_AllocName (r_cnumsurfs * sizeof(surf_t), "surfaces");
		surface_p = surfaces;
		surf_max = &surfaces[r_cnumsurfs];
		r_surfsonstack = false;
	// surface 0 doesn't really exist; it's just a dummy because index 0
	// is used to indicate no edge attached to surface
		surfaces--;
		R_SurfacePatch ();
	}
	else
	{
		r_surfsonstack = true;
	}

	r_maxedgesseen = 0;
	r_maxsurfsseen = 0;

	r_numallocatededges = r_maxedges.value;

	if (r_numallocatededges < MINEDGES)
		r_numallocatededges = MINEDGES;

	if (r_numallocatededges <= NUMSTACKEDGES)
	{
		auxedges = NULL;
	}
	else
	{
		auxedges = Hunk_AllocName (r_numallocatededges * sizeof(edge_t),
								   "edges");
	}

	r_dowarpold = false;
	r_viewchanged = false;
#ifdef PASSAGES
CreatePassages ();
#endif
}


/*
===============
R_SetVrect
===============
*/
void R_SetVrect (vrect_t *pvrectin, vrect_t *pvrect, int lineadj)
{
	int		h;
	float	size;

	size = scr_viewsize.value > 100 ? 100 : scr_viewsize.value;
	if (cl.intermission)
	{
		size = 100;
		lineadj = 0;
	}
	size /= 100;

	h = pvrectin->height - lineadj;
	pvrect->width = pvrectin->width * size;
	if (pvrect->width < 96)
	{
		size = 96.0 / pvrectin->width;
		pvrect->width = 96;	// min for icons
	}
	pvrect->width &= ~7;
	pvrect->height = pvrectin->height * size;
	if (pvrect->height > pvrectin->height - lineadj)
		pvrect->height = pvrectin->height - lineadj;

	pvrect->height &= ~1;

	pvrect->x = (pvrectin->width - pvrect->width)/2;
	pvrect->y = (h - pvrect->height)/2;

	{
		if (lcd_x.value)
		{
			pvrect->y >>= 1;
			pvrect->height >>= 1;
		}
	}
}


/*
===============
R_ViewChanged

Called every time the vid structure or r_refdef changes.
Guaranteed to be called before the first refresh
===============
*/
void R_ViewChanged (vrect_t *pvrect, int lineadj, float aspect)
{
	int		i;
	float	res_scale;

	r_viewchanged = true;

	R_SetVrect (pvrect, &r_refdef.vrect, lineadj);

	r_refdef.horizontalFieldOfView = 2.0 * tan (r_refdef.fov_x/360*M_PI);
	r_refdef.fvrectx = (float)r_refdef.vrect.x;
	r_refdef.fvrectx_adj = (float)r_refdef.vrect.x - 0.5;
	r_refdef.vrect_x_adj_shift20 = (r_refdef.vrect.x<<20) + (1<<19) - 1;
	r_refdef.fvrecty = (float)r_refdef.vrect.y;
	r_refdef.fvrecty_adj = (float)r_refdef.vrect.y - 0.5;
	r_refdef.vrectright = r_refdef.vrect.x + r_refdef.vrect.width;
	r_refdef.vrectright_adj_shift20 = (r_refdef.vrectright<<20) + (1<<19) - 1;
	r_refdef.fvrectright = (float)r_refdef.vrectright;
	r_refdef.fvrectright_adj = (float)r_refdef.vrectright - 0.5;
	r_refdef.vrectrightedge = (float)r_refdef.vrectright - 0.99;
	r_refdef.vrectbottom = r_refdef.vrect.y + r_refdef.vrect.height;
	r_refdef.fvrectbottom = (float)r_refdef.vrectbottom;
	r_refdef.fvrectbottom_adj = (float)r_refdef.vrectbottom - 0.5;

	r_refdef.aliasvrect.x = (int)(r_refdef.vrect.x * r_aliasuvscale);
	r_refdef.aliasvrect.y = (int)(r_refdef.vrect.y * r_aliasuvscale);
	r_refdef.aliasvrect.width = (int)(r_refdef.vrect.width * r_aliasuvscale);
	r_refdef.aliasvrect.height = (int)(r_refdef.vrect.height * r_aliasuvscale);
	r_refdef.aliasvrectright = r_refdef.aliasvrect.x +
			r_refdef.aliasvrect.width;
	r_refdef.aliasvrectbottom = r_refdef.aliasvrect.y +
			r_refdef.aliasvrect.height;

	pixelAspect = aspect;
	xOrigin = r_refdef.xOrigin;
	yOrigin = r_refdef.yOrigin;
	
	screenAspect = r_refdef.vrect.width*pixelAspect /
			r_refdef.vrect.height;
// 320*200 1.0 pixelAspect = 1.6 screenAspect
// 320*240 1.0 pixelAspect = 1.3333 screenAspect
// proper 320*200 pixelAspect = 0.8333333

	verticalFieldOfView = r_refdef.horizontalFieldOfView / screenAspect;

// values for perspective projection
// if math were exact, the values would range from 0.5 to to range+0.5
// hopefully they wll be in the 0.000001 to range+.999999 and truncate
// the polygon rasterization will never render in the first row or column
// but will definately render in the [range] row and column, so adjust the
// buffer origin to get an exact edge to edge fill
	xcenter = ((float)r_refdef.vrect.width * XCENTERING) +
			r_refdef.vrect.x - 0.5;
	aliasxcenter = xcenter * r_aliasuvscale;
	ycenter = ((float)r_refdef.vrect.height * YCENTERING) +
			r_refdef.vrect.y - 0.5;
	aliasycenter = ycenter * r_aliasuvscale;

	xscale = r_refdef.vrect.width / r_refdef.horizontalFieldOfView;
	aliasxscale = xscale * r_aliasuvscale;
	xscaleinv = 1.0 / xscale;
	yscale = xscale * pixelAspect;
	aliasyscale = yscale * r_aliasuvscale;
	yscaleinv = 1.0 / yscale;
	xscaleshrink = (r_refdef.vrect.width-6)/r_refdef.horizontalFieldOfView;
	yscaleshrink = xscaleshrink*pixelAspect;

// left side clip
	screenedge[0].normal[0] = -1.0 / (xOrigin*r_refdef.horizontalFieldOfView);
	screenedge[0].normal[1] = 0;
	screenedge[0].normal[2] = 1;
	screenedge[0].type = PLANE_ANYZ;
	
// right side clip
	screenedge[1].normal[0] =
			1.0 / ((1.0-xOrigin)*r_refdef.horizontalFieldOfView);
	screenedge[1].normal[1] = 0;
	screenedge[1].normal[2] = 1;
	screenedge[1].type = PLANE_ANYZ;
	
// top side clip
	screenedge[2].normal[0] = 0;
	screenedge[2].normal[1] = -1.0 / (yOrigin*verticalFieldOfView);
	screenedge[2].normal[2] = 1;
	screenedge[2].type = PLANE_ANYZ;
	
// bottom side clip
	screenedge[3].normal[0] = 0;
	screenedge[3].normal[1] = 1.0 / ((1.0-yOrigin)*verticalFieldOfView);
	screenedge[3].normal[2] = 1;	
	screenedge[3].type = PLANE_ANYZ;
	
	for (i=0 ; i<4 ; i++)
		VectorNormalize (screenedge[i].normal);

	res_scale = sqrt ((double)(r_refdef.vrect.width * r_refdef.vrect.height) /
			          (320.0 * 152.0)) *
			(2.0 / r_refdef.horizontalFieldOfView);
	r_aliastransition = r_aliastransbase.value * res_scale;
	r_resfudge = r_aliastransadj.value * res_scale;

	if (scr_fov.value <= 90.0)
		r_fov_greater_than_90 = false;
	else
		r_fov_greater_than_90 = true;

// TODO: collect 386-specific code in one place
#if	id386
	if (r_pixbytes == 1)
	{
		Sys_MakeCodeWriteable ((long)R_Surf8Start,
						     (long)R_Surf8End - (long)R_Surf8Start);
		colormap = vid.colormap;
		R_Surf8Patch ();
	}
	else
	{
		Sys_MakeCodeWriteable ((long)R_Surf16Start,
						     (long)R_Surf16End - (long)R_Surf16Start);
		colormap = vid.colormap16;
		R_Surf16Patch ();
	}
#endif	// id386

	D_ViewChanged ();
}


/*
===============
R_MarkLeaves
===============
*/
#ifdef PS2_WORLD_STAGE_AUDIT
#define R_MarkLeaves R_MarkLeaves_wa_raw
#endif
void R_MarkLeaves (void)
{
	byte	*vis;
	mnode_t	*node;
	int		i;

	if (r_oldviewleaf == r_viewleaf)
		return;
	
	r_visframecount++;
	r_oldviewleaf = r_viewleaf;

	vis = Mod_LeafPVS (r_viewleaf, cl.worldmodel);
		
	for (i=0 ; i<cl.worldmodel->numleafs ; i++)
	{
		if (vis[i>>3] & (1<<(i&7)))
		{
			node = (mnode_t *)&cl.worldmodel->leafs[i+1];
			do
			{
				if (node->visframe == r_visframecount)
					break;
				node->visframe = r_visframecount;
				node = node->parent;
			} while (node);
		}
	}
}
#ifdef PS2_WORLD_STAGE_AUDIT
#undef R_MarkLeaves
void R_MarkLeaves(void)
{
    PS2_WABegin(WA_WALK);
    R_MarkLeaves_wa_raw();
    PS2_WAEnd();
}
#endif



/*
=============
R_DrawEntitiesOnList
=============
*/
void R_DrawEntitiesOnList (void)
{
	int			i, j;
	int			lnum;
	alight_t	lighting;
// FIXME: remove and do real lighting
	float		lightvec[3] = {-1, 0, 0};
	vec3_t		dist;
	float		add;

	if (!r_drawentities.value)
		return;

	for (i=0 ; i<cl_numvisedicts ; i++)
	{
		currententity = cl_visedicts[i];

		if (currententity == &cl_entities[cl.viewentity])
			continue;	// don't draw the player

		switch (currententity->model->type)
		{
		case mod_sprite:
			VectorCopy (currententity->origin, r_entorigin);
			VectorSubtract (r_origin, r_entorigin, modelorg);
			R_DrawSprite ();
			break;

		case mod_alias:
			VectorCopy (currententity->origin, r_entorigin);
			VectorSubtract (r_origin, r_entorigin, modelorg);

		// see if the bounding box lets us trivially reject, also sets
		// trivial accept status
			if (R_AliasCheckBBox ())
			{
				j = R_LightPoint (currententity->origin);
	
				lighting.ambientlight = j;
				lighting.shadelight = j;

				lighting.plightvec = lightvec;

				for (lnum=0 ; lnum<MAX_DLIGHTS ; lnum++)
				{
					if (cl_dlights[lnum].die >= cl.time)
					{
						VectorSubtract (currententity->origin,
										cl_dlights[lnum].origin,
										dist);
						add = cl_dlights[lnum].radius - Length(dist);
	
						if (add > 0)
							lighting.ambientlight += add;
					}
				}
	
			// clamp lighting so it doesn't overbright as much
				if (lighting.ambientlight > 128)
					lighting.ambientlight = 128;
				if (lighting.ambientlight + lighting.shadelight > 192)
					lighting.shadelight = 192 - lighting.ambientlight;

				R_AliasDrawModel (&lighting);
			}

			break;

		default:
			break;
		}
	}
}

/*
=============
R_DrawViewModel
=============
*/
void R_DrawViewModel (void)
{
	#ifdef PS2_GS_GLQUAKE_DEBUG
	if (PS2_GS_WorldDebugMode() == 3)
		return;
	#endif
// FIXME: remove and do real lighting
	float		lightvec[3] = {-1, 0, 0};
	int			j;
	int			lnum;
	vec3_t		dist;
	float		add;
	dlight_t	*dl;
	
	if (!r_drawviewmodel.value || r_fov_greater_than_90)
		return;

	if (cl.items & IT_INVISIBILITY)
		return;

	if (cl.stats[STAT_HEALTH] <= 0)
		return;

	currententity = &cl.viewent;
	if (!currententity->model)
		return;

	VectorCopy (currententity->origin, r_entorigin);
	VectorSubtract (r_origin, r_entorigin, modelorg);

	VectorCopy (vup, viewlightvec);
	VectorInverse (viewlightvec);

	j = R_LightPoint (currententity->origin);

	if (j < 24)
		j = 24;		// allways give some light on gun
	r_viewlighting.ambientlight = j;
	r_viewlighting.shadelight = j;

// add dynamic lights		
	for (lnum=0 ; lnum<MAX_DLIGHTS ; lnum++)
	{
		dl = &cl_dlights[lnum];
		if (!dl->radius)
			continue;
		if (!dl->radius)
			continue;
		if (dl->die < cl.time)
			continue;

		VectorSubtract (currententity->origin, dl->origin, dist);
		add = dl->radius - Length(dist);
		if (add > 0)
			r_viewlighting.ambientlight += add;
	}

// clamp lighting so it doesn't overbright as much
	if (r_viewlighting.ambientlight > 128)
		r_viewlighting.ambientlight = 128;
	if (r_viewlighting.ambientlight + r_viewlighting.shadelight > 192)
		r_viewlighting.shadelight = 192 - r_viewlighting.ambientlight;

	r_viewlighting.plightvec = lightvec;

#ifdef QUAKE2
	cl.light_level = r_viewlighting.ambientlight;
#endif

	R_AliasDrawModel (&r_viewlighting);
}


/*
=============
R_BmodelCheckBBox
=============
*/
int R_BmodelCheckBBox (model_t *clmodel, float *minmaxs)
{
	int			i, *pindex, clipflags;
	vec3_t		acceptpt, rejectpt;
	double		d;

	clipflags = 0;

	if (currententity->angles[0] || currententity->angles[1]
		|| currententity->angles[2])
	{
		for (i=0 ; i<4 ; i++)
		{
			d = DotProduct (currententity->origin, view_clipplanes[i].normal);
			d -= view_clipplanes[i].dist;

			if (d <= -clmodel->radius)
				return BMODEL_FULLY_CLIPPED;

			if (d <= clmodel->radius)
				clipflags |= (1<<i);
		}
	}
	else
	{
		for (i=0 ; i<4 ; i++)
		{
		// generate accept and reject points
		// FIXME: do with fast look-ups or integer tests based on the sign bit
		// of the floating point values

			pindex = pfrustum_indexes[i];

			rejectpt[0] = minmaxs[pindex[0]];
			rejectpt[1] = minmaxs[pindex[1]];
			rejectpt[2] = minmaxs[pindex[2]];
			
#ifdef PS2_A315B
			if (DotProduct (rejectpt, view_clipplanes[i].normal) <= view_clipplanes[i].dist)
				return BMODEL_FULLY_CLIPPED;
#else
			d = DotProduct (rejectpt, view_clipplanes[i].normal);
			d -= view_clipplanes[i].dist;

			if (d <= 0)
				return BMODEL_FULLY_CLIPPED;

#endif
			acceptpt[0] = minmaxs[pindex[3+0]];
			acceptpt[1] = minmaxs[pindex[3+1]];
			acceptpt[2] = minmaxs[pindex[3+2]];

#ifdef PS2_A315B
			if (DotProduct (acceptpt, view_clipplanes[i].normal) <= view_clipplanes[i].dist)
				clipflags |= (1<<i);
#else
			d = DotProduct (acceptpt, view_clipplanes[i].normal);
			d -= view_clipplanes[i].dist;

			if (d <= 0)
				clipflags |= (1<<i);
#endif
		}
	}

	return clipflags;
}


/*
=============
R_DrawBEntitiesOnList
=============
*/
void R_DrawBEntitiesOnList (void)
{
	int			i, j, k, clipflags;
	vec3_t		oldorigin;
	model_t		*clmodel;
	float		minmaxs[6];

	#ifdef PS2_GS_BRUSH_DIAGNOSTICS
	PS2_GS_BrushDiagnosticsBeginFrame();
	#endif

	if (!r_drawentities.value)
		return;

	VectorCopy (modelorg, oldorigin);
	insubmodel = true;
	r_dlightframecount = r_framecount;
#ifdef PS2_A315B
	/* All brush entities share the same light lifetimes in this pass. */
#ifdef PS2_A319B
	int light_ids[MAX_DLIGHTS], light_count = 0;
	for (k = 0; k < MAX_DLIGHTS; ++k)
		if (cl_dlights[k].radius && !(cl_dlights[k].die < cl.time))
			light_ids[light_count++] = k;
#else
	unsigned active_lights = 0;
	for (k = 0; k < MAX_DLIGHTS; ++k)
		if (cl_dlights[k].radius && !(cl_dlights[k].die < cl.time))
			active_lights |= 1u << k;
#endif
#endif

	for (i=0 ; i<cl_numvisedicts ; i++)
	{
		currententity = cl_visedicts[i];

		switch (currententity->model->type)
		{
		case mod_brush:

			clmodel = currententity->model;
			#ifdef PS2_GS_BRUSH_DIAGNOSTICS
			PS2_GS_BrushEntityCandidate();
			#endif

		// see if the bounding box lets us trivially reject, also sets
		// trivial accept status
			for (j=0 ; j<3 ; j++)
			{
				minmaxs[j] = currententity->origin[j] +
						clmodel->mins[j];
				minmaxs[3+j] = currententity->origin[j] +
						clmodel->maxs[j];
			}

			clipflags = R_BmodelCheckBBox (clmodel, minmaxs);

			if (clipflags != BMODEL_FULLY_CLIPPED)
			{
				#ifdef PS2_GS_BRUSH_DIAGNOSTICS
				PS2_GS_BrushEntityVisible();
				#endif
				VectorCopy (currententity->origin, r_entorigin);
				VectorSubtract (r_origin, r_entorigin, modelorg);
			// FIXME: is this needed?
				VectorCopy (modelorg, r_worldmodelorg);
		
				r_pcurrentvertbase = clmodel->vertexes;
		
			// FIXME: stop transforming twice
#ifdef PS2_A319B
				/* Translation leaves all four normals unchanged. Restore the
				 * original distances exactly after drawing the submodel. */
				float saved_dist[4];
				int translation = r_world_native_attempt && !currententity->angles[0]
					&& !currententity->angles[1] && !currententity->angles[2];
				if (translation) {
					for (j = 0; j < 4; ++j) {
						saved_dist[j] = view_clipplanes[j].dist;
						view_clipplanes[j].dist = DotProduct(modelorg, view_clipplanes[j].normal);
					}
				} else
#endif
				R_RotateBmodel ();

			// calculate dynamic lighting for bmodel if it's not an
			// instanced model
				if (clmodel->firstmodelsurface != 0)
				{
#ifdef PS2_A319B
					for (j = 0; j < light_count; ++j)
#else
					for (k=0 ; k<MAX_DLIGHTS ; k++)
#endif
					{
#ifdef PS2_A319B
						k = light_ids[j];
#elif defined(PS2_A315B)
						if (!(active_lights & (1u << k))) continue;
#else
						if ((cl_dlights[k].die < cl.time) ||
							(!cl_dlights[k].radius))
						{
							continue;
						}

#endif
						R_MarkLights (&cl_dlights[k], 1u<<k,
							clmodel->nodes + clmodel->hulls[0].firstclipnode);
					}
				}

			// if the driver wants polygons, deliver those. Z-buffering is on
			// at this point, so no clipping to the world tree is needed, just
			// frustum clipping
				if ((r_drawpolys | r_drawculledpolys)
					#ifdef PS2_NATIVE_BRUSH_POLYGONS
					|| r_world_native_attempt
					#endif
					)
				{
					R_ZDrawSubmodelPolys (clmodel);
				}
				else
				{
					r_pefragtopnode = NULL;

					for (j=0 ; j<3 ; j++)
					{
						r_emins[j] = minmaxs[j];
						r_emaxs[j] = minmaxs[3+j];
					}

					R_SplitEntityOnNode2 (cl.worldmodel->nodes);

					if (r_pefragtopnode)
					{
						currententity->topnode = r_pefragtopnode;
	
						if (r_pefragtopnode->contents >= 0)
						{
						// not a leaf; has to be clipped to the world BSP
							r_clipflags = clipflags;
							R_DrawSolidClippedSubmodelPolygons (clmodel);
						}
						else
						{
						// falls entirely in one leaf, so we just put all the
						// edges in the edge list and let 1/z sorting handle
						// drawing order
							R_DrawSubmodelPolygons (clmodel, clipflags);
						}
	
						currententity->topnode = NULL;
					}
				}

			// put back world rotation and frustum clipping		
			// FIXME: R_RotateBmodel should just work off base_vxx
				VectorCopy (base_vpn, vpn);
				VectorCopy (base_vup, vup);
				VectorCopy (base_vright, vright);
				VectorCopy (base_modelorg, modelorg);
				VectorCopy (oldorigin, modelorg);
#ifdef PS2_A319B
				if (translation) {
					for (j = 0; j < 4; ++j)
						view_clipplanes[j].dist = saved_dist[j];
				} else
#endif
				R_TransformFrustum ();
			}

			break;

		default:
			break;
		}
	}

	insubmodel = false;
}


/*
================
R_EdgeDrawing
================
*/
#ifdef PS2_WORLD_SCAN_BYPASS
int r_world_native_attempt, r_world_scan_status;
#ifdef PS2_WORLD_COST_PROFILE
double ps2_world_cost_current[2];
int ps2_world_failure_class;
#endif
#ifdef PS2_NATIVE_BRUSH_POLYGONS
int r_world_inventory_only;
#endif
static int r_world_scan_recovery;
static int R_AliasCanDeferFrame(void);
#ifdef PS2_START_HALL_AUDIT
ps2_hall_audit_t ps2_hall_audit;
static int R_HallGateBits(void)
{
 int i, bits = 0;
 if (key_dest != key_game) bits |= 1;
 if (r_dowarp) bits |= 2;
 if (!r_drawentities.value) bits |= 4;
 if (PS2_GS_WorldDebugMode() == 1) bits |= 8;
 if (!R_ParticlesCanDefer()) bits |= 16;
 if (r_drawflat.value) bits |= 64;
 if (r_drawculledpolys) bits |= 128;
 if (r_worldpolysbacktofront) bits |= 256;
 for (i = 0; i < cl_numvisedicts; ++i)
 {
  entity_t *entity = cl_visedicts[i];
  if (entity != &cl_entities[cl.viewentity] && !entity->model) bits |= 32;
 }
 return bits;
}
static void R_HallSnapshot(void)
{
 const ps2_gs_texture_stats_t *stats;
 if (ps2_hall_audit.sampled) return;
 stats = PS2_GS_GetTextureStats();
 ps2_hall_audit.sampled = 1;
 ps2_hall_audit.gate |= R_HallGateBits();
 ps2_hall_audit.ready = stats->world_frame_ready;
 ps2_hall_audit.reason = stats->world_frame_reason;
 ps2_hall_audit.first = PS2_GS_WorldFailureDetail();
 ps2_hall_audit.surface = PS2_GS_WorldSurfaceFailure();
 ps2_hall_audit.mask = PS2_GS_WorldFailureMask();
 ps2_hall_audit.dropped = stats->world_dropped;
 ps2_hall_audit.rejected = stats->world_rejected;
 ps2_hall_audit.depth_skipped = stats->world_depth_skipped;
#ifdef PS2_HALL_RESOURCE_AUDIT
 ps2_hall_audit.resource = stats->world_preflight_reason;
 ps2_hall_audit.width = stats->world_preflight_width;
 ps2_hall_audit.height = stats->world_preflight_height;
 ps2_hall_audit.lightmaps = stats->world_preflight_lightmaps;
 ps2_hall_audit.stage_texels = stats->world_stage_lightmap_texels;
#endif
}
#endif

static int R_WorldHasBrush(void)
{
	int i;
	for (i = 0; i < cl_numvisedicts; ++i)
		if (cl_visedicts[i]->model && cl_visedicts[i]->model->type == mod_brush)
			return 1;
	return 0;
}
#endif
void R_EdgeDrawing (void)
{
	edge_t	ledges[NUMSTACKEDGES +
				((CACHE_SIZE - 1) / sizeof(edge_t)) + 1];
	surf_t	lsurfs[NUMSTACKSURFACES +
				((CACHE_SIZE - 1) / sizeof(surf_t)) + 1];
	#ifdef PS2_GS_ALIAS_SOFTWARE_OCCLUSION_FALLBACK
	int i;
	#ifdef PS2_GS_SOFTWARE_DEPTH_GS_PRESENT
	int software_depth_frame = 0;
	#endif
	#endif

	if (auxedges)
	{
		r_edges = auxedges;
	}
	else
	{
		r_edges =  (edge_t *)
				(((long)&ledges[0] + CACHE_SIZE - 1) & ~(CACHE_SIZE - 1));
	}

	if (r_surfsonstack)
	{
		surfaces =  (surf_t *)
				(((long)&lsurfs[0] + CACHE_SIZE - 1) & ~(CACHE_SIZE - 1));
		surf_max = &surfaces[r_cnumsurfs];
	// surface 0 doesn't really exist; it's just a dummy because index 0
	// is used to indicate no edge attached to surface
		surfaces--;
		R_SurfacePatch ();
	}

	#ifdef PS2_GS_DIRECT_POLY_WORLD
	#ifdef PS2_GS_ALIAS_SOFTWARE_OCCLUSION_FALLBACK
	/* A131S: the Software renderer is the validated occlusion authority for
	 * alias models.  Decide before world colour ownership is latched: forcing
	 * fallback later, while drawing the entity, is too late because the direct
	 * world has already omitted its Software colour and Z.  The PVS list is a
	 * deliberately conservative preflight; false positives cost one Software
	 * frame but cannot expose an entity through a door or wall. */
	#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
	PS2_GS_SoftwareDepthSetRequired (0);
	#endif
	if (r_drawentities.value)
	{
		for (i = 0; i < cl_numvisedicts; ++i)
		{
			entity_t *entity = cl_visedicts[i];
			if (entity == &cl_entities[cl.viewentity] || !entity->model)
				continue;
			if (entity->model->type == mod_alias)
			{
				#ifdef PS2_GS_ALIAS_SOFTWARE_OVERLAY
				/* A148O: keep the GS world, but materialize Quake's exact
				 * per-pixel world Z so non-viewmodel aliases can be restored
				 * through the existing sparse Software overlay. */
				software_depth_frame = 1;
				#elif defined(PS2_GS_NATIVE_WORLD_NO_SOFTWARE_Z)
				/* A144S: A143Z validated the complete polygon layer as the
				 * alias occlusion authority. Do not route a supported GS frame
				 * back through R_ScanEdges solely to materialize unused CPU Z. */
				#elif defined(PS2_GS_SOFTWARE_DEPTH_GS_PRESENT)
				/* A135G: keep the validated direct world eligible for
				 * presentation. Only its CPU edge pass is required here to
				 * produce the authoritative Z16 image for direct aliases. */
				software_depth_frame = 1;
				#else
				PS2_GS_WorldFrameForceSoftware ();
				#endif
				#ifdef PS2_GS_SOFTWARE_DEPTH_UPLOAD
				#if defined(PS2_GS_ALIAS_SOFTWARE_OVERLAY) && \
					defined(PS2_GS_WORLD_SOFTWARE_UNDERLAY)
				/* A151U: the exact CPU world colour is already available beside
				 * the alias Z pass. Retain it below GS near-span fragments so a
				 * one-pixel fragment boundary cannot expose stale framebuffer data. */
				PS2_GS_SoftwareDepthSetRequired (1);
				#elif !defined(PS2_GS_NATIVE_WORLD_NO_SOFTWARE_Z) && \
					!defined(PS2_GS_ALIAS_SOFTWARE_OVERLAY)
				PS2_GS_SoftwareDepthSetRequired (1);
				#endif
				#endif
				break;
			}
		}
	}
	#endif
	/* A93P uses Quake's existing clipped-polygon driver path only after the
	 * preceding frame proved that the complete GS layer is supported. A failed
	 * direct frame is held by presentation, then this test restores A92O. */
	r_drawpolys = key_dest == key_game && !r_dowarp &&
		PS2_GS_WorldFrameColourReady ()
		#ifdef PS2_GS_TURBULENT_SPANS
		/* Exact water coverage needs this frame's BSP spans, including when
		 * the previous frame contained no water. GS presentation stays active. */
		&& false
		#endif
		#ifdef PS2_GS_SOFTWARE_DEPTH_GS_PRESENT
		&& !software_depth_frame
		#endif
		;
	if (r_drawpolys)
	{
		PS2_GS_TextureCacheBeginFrame ();
		PS2_GS_WorldColourOwnershipUsed ();
		#ifdef PS2_DIAGNOSTIC_METRICS
		/* R_ScanEdges normally owns these counters. Direct polygon frames skip
		 * it, so reset them here and let D_DrawPoly report cache work only. */
		ps2_surface_draw_time = 0.0f;
		ps2_surface_cache_time = 0.0f;
		ps2_surface_color_time = 0.0f;
#ifdef PS2_COLOR_PROFILE
 memset(ps2_color_parts, 0, sizeof(ps2_color_parts));
#endif
		ps2_surface_z_time = 0.0f;
		#endif
	}
	#endif

#ifdef PS2_WORLD_SCAN_BYPASS
	r_world_native_attempt = !r_world_scan_recovery && key_dest == key_game &&
		!r_dowarp && !r_drawflat.value && !r_drawculledpolys &&
		!r_worldpolysbacktofront && R_AliasCanDeferFrame();
	if (!r_world_scan_recovery) r_world_scan_status = 0;
    #ifdef PS2_START_HALL_AUDIT
    if (!r_world_scan_recovery) ps2_hall_audit.gate |= R_HallGateBits();
    #endif
	#if defined(PS2_NATIVE_BRUSH_POLYGONS) && !defined(PS2_WORLD_SINGLE_PASS)
	if (r_world_native_attempt)
	{
		/* Finish this frame's PVS entity list before expensive GS capture.
		 * The inventory walk emits neither CPU edges nor GS geometry. */
		R_BeginEdgeFrame();
		r_world_inventory_only = 1;
		#ifdef PS2_WORLD_COST_PROFILE
		{ double started = Sys_FloatTime();
		#endif
		R_RenderWorld();
		#ifdef PS2_WORLD_COST_PROFILE
		ps2_world_cost_current[0] += Sys_FloatTime() - started; }
		#endif
		r_world_inventory_only = 0;
		if (!R_AliasCanDeferFrame())
		{
			r_world_native_attempt = 0;
			r_world_scan_status = 2;
		}
	}
	#endif
	if (r_world_native_attempt)
	{
		PS2_GS_TextureCacheBeginFrame();
		PS2_GS_WorldColourOwnershipUsed();
		ps2_surface_draw_time = ps2_surface_cache_time = 0;
		ps2_surface_color_time = ps2_surface_z_time = 0;
	}
ps2_world_restart:
#endif
	R_BeginEdgeFrame ();

	if (R_COLLECT_DETAILED_TIMINGS())
	{
		rw_time1 = Sys_FloatTime ();
	}

#ifdef PS2_SCENE_BENCH
    unsigned scene_bsp_start = PS2_ScenePrepStart();
#endif
	R_RenderWorld ();
#ifdef PS2_SCENE_BENCH
    PS2_ScenePrepEnd(SCENE_BSP, scene_bsp_start);
#endif
	#ifdef PS2_WORLD_SCAN_BYPASS
	/* This walk completes the current PVS entity list as well as world capture.
     * Single-pass native frames use this full gate before brush/entity drawing.
     * Retry before any entity draw or simulation if a newly found entity rejects.
     * Without native brushes, brushes still require exact Software spans. */
	if (r_world_native_attempt && (!R_AliasCanDeferFrame()
#ifdef PS2_GS_WARP_NATIVE
		|| r_native_warp_water_visible
#endif
		#ifndef PS2_NATIVE_BRUSH_POLYGONS
		|| R_WorldHasBrush()
		#endif
		))
	{
		r_world_native_attempt = 0;
		r_world_scan_status = 2;
        #ifdef PS2_START_HALL_AUDIT
        R_HallSnapshot();
        #endif
		PS2_GS_WorldFrameForceSoftware();
		PS2_GS_TextureCacheBeginFrame();
#ifdef PS2_GS_WARP_NATIVE
		if (r_native_warp_view) {
			r_native_warp_view = false;
			r_dowarp = true;
			D_SetupFrame();
		}
#endif
		D_PS2_LazyBegin();
		D_PS2_DepthBegin(0);
		goto ps2_world_restart;
	}
	#endif
#ifdef PS2_GS_WARP_NATIVE
	if (r_native_warp_view && r_world_native_attempt)
#ifdef PS2_A307P
		AP_TIME(AP_WARP_LIST, R_WarpListCapture());
#else
		R_WarpListCapture();
#endif
#endif

	if (r_drawculledpolys)
		R_ScanEdges ();

// only the world can be drawn back to front with no z reads or compares, just
// z writes, so have the driver turn z compares on now
	D_TurnZOn ();

	if (R_COLLECT_DETAILED_TIMINGS())
	{
		rw_time2 = Sys_FloatTime ();
		db_time1 = rw_time2;
	}

#ifdef PS2_SCENE_BENCH
    unsigned scene_brush_start = PS2_ScenePrepStart();
#endif
	AP_Stage(AP_BRUSH);
	R_DrawBEntitiesOnList ();
	AP_Stage(AP_SCAN);
#ifdef PS2_SCENE_BENCH
    PS2_ScenePrepEnd(SCENE_BRUSH, scene_brush_start);
#endif

	if (R_COLLECT_DETAILED_TIMINGS())
	{
		db_time2 = Sys_FloatTime ();
		se_time1 = db_time2;
	}

	if (!r_dspeeds.value)
	{
		VID_UnlockBuffer ();
		S_ExtraUpdate ();	// don't let sound get messed up if going slow
		VID_LockBuffer ();
	}
	
	if (!(r_drawpolys | r_drawculledpolys)
		#ifdef PS2_WORLD_SCAN_BYPASS
		&& !r_world_native_attempt
		#endif
		)
		R_ScanEdges ();
}

#ifdef PS2_WORLD_SCAN_BYPASS
static void R_WorldRecoverScan(void)
{
#if defined(PS2_SCENE_BENCH) && defined(PS2_DEMO1_BENCHMARK)
    float recovery_start = Sys_FloatTime();
#endif
    #ifdef PS2_START_HALL_AUDIT
    R_HallSnapshot();
    #endif
	#ifdef PS2_WORLD_COST_PROFILE
	double started = Sys_FloatTime();
	/* Queue reset below destroys the failing frame's statistics. */
	ps2_world_failure_class = PS2_GS_WorldFailureClass();
#ifdef PS2_WORLD_FORCE_PROFILE
 ps2_world_force_detail = PS2_GS_WorldFailureDetail();
 ps2_world_force_mask = PS2_GS_WorldFailureMask();
#ifdef PS2_WORLD_SURFACE_PROFILE
 ps2_world_surface_detail = PS2_GS_WorldSurfaceFailure();
#endif
#endif
	#endif
	/* The rejected pass emitted no CPU edges or pixels. Rebuild only the
	 * world, leaving entity snapshots and particle simulation untouched. */
	float rw1 = rw_time1, rw2 = rw_time2, db1 = db_time1, db2 = db_time2;
	float se1 = se_time1, se2 = se_time2;
	r_world_scan_recovery = 1;
	PS2_GS_WorldFrameForceSoftware();
	PS2_GS_TextureCacheBeginFrame();
	D_PS2_LazyBegin();
	D_PS2_DepthBegin(0);
	R_EdgeDrawing();
	/* No second finalize may promote the recovered frame after its native
	 * entity queues were cleared. Lazy colour resolves before presentation. */
	PS2_GS_WorldFrameForceSoftware();
	r_world_scan_recovery = 0;
	r_world_scan_status = 3;
	rw_time1 = rw1; rw_time2 = rw2; db_time1 = db1; db_time2 = db2;
	se_time1 = se1; se_time2 = se2;
#if defined(PS2_SCENE_BENCH) && defined(PS2_DEMO1_BENCHMARK)
    ps2_demo_world_recovery = Sys_FloatTime() - recovery_start;
#endif
	#ifdef PS2_WORLD_COST_PROFILE
	ps2_world_cost_current[1] += Sys_FloatTime() - started;
	#endif
}
#endif


/*
================
R_RenderView

r_refdef must be set before the first call
================
*/
#ifdef PS2_GS_ALIAS_DEFER_RASTER
int r_alias_capture_only, r_alias_software_only, r_alias_defer_status;
#ifdef PS2_GS_ALIAS_DEFER_DETAIL
int r_alias_defer_blockers;
/* Diagnostic only: preserve the original gate, including its early returns.
 * Bits identify conservative list presence, not projected visible pixels. */
static int R_AliasDeferBlockers(void)
{
	int i, reasons = R_HasActiveParticles() ? 1 : 0;
	if (key_dest != key_game || r_dowarp || !r_drawentities.value ||
		PS2_GS_WorldDebugMode() == 1) reasons |= 4;
	for (i = 0; i < cl_numvisedicts; ++i)
	{
		entity_t *entity = cl_visedicts[i];
		if (entity == &cl_entities[cl.viewentity]) continue;
		if (!entity->model) reasons |= 4;
		else if (entity->model->type == mod_sprite) reasons |= 2;
	}
	return reasons;
}
#endif

static int R_AliasCanDeferFrame(void)
{
	int i;
	#ifdef PS2_GS_ALIAS_DEFER_DETAIL
	r_alias_defer_blockers = R_AliasDeferBlockers();
	#endif
	if (key_dest != key_game || r_dowarp || !r_drawentities.value ||
		PS2_GS_WorldDebugMode() == 1
		#ifdef PS2_GS_PARTICLE_DEFER_RASTER
		|| !R_ParticlesCanDefer()
		#else
		|| R_HasActiveParticles()
		#endif
		)
		return 0;
#ifdef PS2_SCENE_BENCH
    if (PS2_SceneBenchWorldOnly()) return 1;
#endif
	/* Native consumers join only with complete recovery; unsupported models
	 * and optional experiments keep the established conservative gate. */
	for (i = 0; i < cl_numvisedicts; ++i)
	{
		entity_t *entity = cl_visedicts[i];
		if (entity == &cl_entities[cl.viewentity]) continue;
		if (!entity->model
			#ifndef PS2_GS_SPRITE_DEFER_RASTER
			|| entity->model->type == mod_sprite
			#endif
			) return 0;
	}
	return 1;
}

static void R_AliasResolveDeferredEntities(int deferred, int models_before)
{
	if (!deferred) { r_alias_defer_status = 3; return; }
	if (PS2_GS_WorldFrameColourReady()) { r_alias_defer_status = 1; return; }
#ifdef PS2_SCENE_BENCH
    if (PS2_SceneBenchWorldOnly()) return;
#endif
	/* The gate guarantees no CPU sprite/particle or weapon raster have
	 * altered world Z. Recreate the complete entity pass, in original order,
	 * before lazy world colour resolves and before weapon software recovery. */
	{
		float started = R_COLLECT_DETAILED_TIMINGS() ? Sys_FloatTime() : 0;
		r_alias_software_only = 1;
		r_amodels_drawn = models_before;
		VID_PS2_EntityCaptureBegin();
		R_DrawEntitiesOnList();
		VID_PS2_EntityCaptureEnd();
		r_alias_software_only = 0;
		if (R_COLLECT_DETAILED_TIMINGS()) de_time2 += Sys_FloatTime() - started;
	}
	r_alias_defer_status = 2;
}
#endif

void R_RenderView_ (void)
{
    #ifdef PS2_START_HALL_AUDIT
    memset(&ps2_hall_audit, 0, sizeof(ps2_hall_audit));
    #endif
	#ifdef PS2_WORLD_DEPTH_PROFILE
	memset(ps2_depth_current, 0, sizeof(ps2_depth_current));
	#endif
	byte	warpbuffer[WARP_WIDTH * WARP_HEIGHT];
	#ifdef PS2_GS_ALIAS_DEFER_RASTER
	int alias_deferred, alias_models_before;
	r_alias_capture_only = r_alias_software_only = r_alias_defer_status = 0;
	#endif
	#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
	int viewmodel_deferred;
	r_viewmodel_software_draws = 0;
	r_viewmodel_capture_only = 0;
	r_viewmodel_software_only = 0;
	#endif

#ifdef PS2_SCENE_BENCH
    float scene_prep_start = PS2_SceneBenchPhaseStart();
    unsigned scene_prep_count = PS2_ScenePrepStart();
#endif
	/* Latch the presentation mode for this rendered frame.  r_dowarp is
	 * renderer setup state and is not a reliable presentation-time guard. */
	r_frame_warped = false;
	AP_Stage(AP_SETUP);
#ifdef PS2_GS_WARP_NATIVE
	R_WarpListReset();
#endif
	r_warpbuffer = warpbuffer;
#ifdef PS2_GS_WARP
	_Static_assert(WARP_WIDTH == GS_WARP_WIDTH && WARP_HEIGHT == GS_WARP_HEIGHT,
		"GS warp upload must match the software raster pitch and buffer height");
	byte *gs_warpbuffer = PS2_GS_WarpBuffer();
	if (gs_warpbuffer) r_warpbuffer = gs_warpbuffer;
#endif

	if (r_timegraph.value || r_speeds.value || r_dspeeds.value)
		r_time1 = Sys_FloatTime ();

	#ifdef PS2_CACHE_PROFILE
	PS2_CacheProfileBegin();
	#endif
	#ifdef PS2_RENDER_REST_PROFILE
	PS2_RENDER_MEASURE(RP_SETUP, R_SetupFrame());
	#else
	R_SetupFrame ();
	#endif
#ifdef PS2_GS_WORLD_LAZY_COLOR
 D_PS2_LazyBegin();
#endif

#ifdef PASSAGES
SetVisibilityByPassages ();
#else
	#ifdef PS2_RENDER_REST_PROFILE
	PS2_RENDER_MEASURE(RP_VISIBILITY, R_MarkLeaves());
	#else
	R_MarkLeaves ();	// done here so we know if we're in water
	#endif
#endif

// make FDIV fast. This reduces timing precision after we've been running for a
// while, so we don't do it globally.  This also sets chop mode, and we do it
// here so that setup stuff like the refresh area calculations match what's
// done in screen.c
	Sys_LowFPPrecision ();

	if (!cl_entities[0].model || !cl.worldmodel)
		Sys_Error ("R_RenderView: NULL worldmodel");
		
	if (!r_dspeeds.value)
	{
		VID_UnlockBuffer ();
		S_ExtraUpdate ();	// don't let sound get messed up if going slow
		VID_LockBuffer ();
	}
	
	#ifdef PS2_WORLD_DEPTH_DEFER
	/* Entity visibility is finalized by edge drawing. Start conservatively,
	 * then restore before any CPU consumer if the complete gate declines. */
	D_PS2_DepthBegin(key_dest == key_game && !r_dowarp && r_drawentities.value &&
		PS2_GS_WorldDebugMode() != 1 && R_ParticlesCanDefer());
	#endif
	#ifdef PS2_WORLD_COST_PROFILE
	ps2_world_cost_current[0] = ps2_world_cost_current[1] = 0;
	ps2_world_failure_class = -1;
#ifdef PS2_WORLD_FORCE_PROFILE
 ps2_world_force_detail = ps2_world_force_mask = 0;
#ifdef PS2_WORLD_SURFACE_PROFILE
 ps2_world_surface_detail = 0;
#endif
#endif
	#endif
	AP_Stage(AP_BSP);
	R_EdgeDrawing ();
	AP_Stage(AP_ENTITIES);

	if (!r_dspeeds.value)
	{
		VID_UnlockBuffer ();
		S_ExtraUpdate ();	// don't let sound get messed up if going slow
		VID_LockBuffer ();
	}
	
	if (R_COLLECT_DETAILED_TIMINGS())
	{
		se_time2 = Sys_FloatTime ();
		de_time1 = se_time2;
	}

	#ifdef PS2_GS_ALIAS_DEFER_RASTER
	alias_deferred = R_AliasCanDeferFrame();
	#ifdef PS2_WORLD_DEPTH_DEFER
	if (!alias_deferred) D_PS2_DepthResolve(0);
	#endif
	alias_models_before = r_amodels_drawn;
	r_alias_capture_only = alias_deferred;
	if (alias_deferred) VID_PS2_EntityCaptureDeferred();
	#endif
	#ifdef PS2_ENT_PROFILE
	PS2_EntStart();
	PS2_EntEnter(ENT_MASK);
	#endif
	#if defined(PS2_GS_WORLD_BATCH) && defined(PS2_GS_EXCLUSIVE_OWNERSHIP)
	if (!r_dowarp
		#ifdef PS2_GS_ALIAS_DEFER_RASTER
		&& !alias_deferred
		#endif
		)
		VID_PS2_EntityCaptureBegin ();
	#endif
	#ifdef PS2_ENT_PROFILE
	PS2_EntEnter(ENT_OTHER);
	#endif
#ifdef PS2_SCENE_BENCH
    if (!PS2_SceneBenchWorldOnly())
#endif
	R_DrawEntitiesOnList ();
	#ifdef PS2_ENT_PROFILE
	PS2_EntEnter(ENT_MASK);
	#endif
	#if defined(PS2_GS_WORLD_BATCH) && defined(PS2_GS_EXCLUSIVE_OWNERSHIP)
	if (!r_dowarp
		#ifdef PS2_GS_ALIAS_DEFER_RASTER
		&& !alias_deferred
		#endif
		)
		VID_PS2_EntityCaptureEnd ();
	#ifdef PS2_GS_ALIAS_DEFER_RASTER
	r_alias_capture_only = 0;
	#endif
	#endif
	#ifdef PS2_ENT_PROFILE
	PS2_EntStop();
	#endif

	if (R_COLLECT_DETAILED_TIMINGS())
	{
		de_time2 = Sys_FloatTime ();
		dv_time1 = de_time2;
	}

	#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
	AP_Stage(AP_MODEL);
	viewmodel_deferred = key_dest == key_game && !r_dowarp;
	r_viewmodel_capture_only = viewmodel_deferred;
	if (viewmodel_deferred)
		VID_PS2_ViewModelCaptureDeferred ();
	else
	#endif
	#if defined(PS2_GS_WORLD_BATCH)
	if (!r_dowarp)
		VID_PS2_ViewModelCaptureBegin ();
	#endif
#ifdef PS2_SCENE_BENCH
    if (!PS2_SceneBenchWorldOnly())
#endif
	R_DrawViewModel ();
	#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
	r_viewmodel_capture_only = 0;
	if (!viewmodel_deferred)
	#endif
	#if defined(PS2_GS_WORLD_BATCH)
	if (!r_dowarp)
		VID_PS2_ViewModelCaptureEnd ();
	#endif

	if (R_COLLECT_DETAILED_TIMINGS())
	{
		dv_time2 = Sys_FloatTime ();
		dp_time1 = Sys_FloatTime ();
	}

	#ifdef PS2_GS_PARTICLE_DEFER_RASTER
	AP_Stage(AP_PARTICLES);
	R_BeginParticleDefer(alias_deferred);
	#endif
#ifdef PS2_SCENE_BENCH
    if (!PS2_SceneBenchWorldOnly())
#endif
	R_DrawParticles ();
	#ifdef PS2_GS_PARTICLE_DEFER_RASTER
	r_particle_capture_only = 0;
	#endif

	if (R_COLLECT_DETAILED_TIMINGS())
		dp_time2 = Sys_FloatTime ();

	AP_Stage(AP_WARP);
	if (r_dowarp)
	{
		#ifdef PS2_DEMO_WARP_PROFILE
		float warp_start = CL_PS2_DemoWarpStart();
		#endif
		#ifdef PS2_RENDER_REST_PROFILE
		PS2_RENDER_MEASURE(RP_WARP, D_WarpScreen());
		#else
		D_WarpScreen ();
		#endif
		#ifdef PS2_DEMO_WARP_PROFILE
		CL_PS2_DemoWarpEnd(DEMO_WARP_EFFECT, warp_start);
		#endif
		r_frame_warped = true;
		#ifdef PS2_EXPERIMENTAL_GS
		/* Discard every direct queue after composing the underwater software
		 * image.  This also removes geometry retained from the last dry frame. */
		PS2_GS_TextureCacheBeginFrame ();
		#endif
	}
	#ifdef PS2_EXPERIMENTAL_GS
	#ifndef PS2_GS_SOFTWARE_COLOR_DEFER
#ifdef PS2_SCENE_BENCH
    unsigned scene_admit_start = PS2_ScenePrepStart();
#endif
	#ifdef PS2_RENDER_REST_PROFILE
	PS2_RENDER_MEASURE(RP_FINALIZE, PS2_GS_WorldFrameFinalize());
	#else
	AP_Stage(AP_ADMIT);
	PS2_GS_WorldFrameFinalize ();
	AP_Stage(AP_RESOLVE);
#ifdef PS2_A305P
	{
		const ps2_gs_texture_stats_t *s = PS2_GS_GetTextureStats();
		ap_row[AP_REASON] = s->world_frame_reason;
		ap_row[AP_FIRST] = PS2_GS_WorldFailureDetail();
		ap_row[AP_SURFACE] = PS2_GS_WorldSurfaceFailure();
		ap_row[AP_FACES] = s->world_candidates;
		ap_row[AP_DROPPED] = s->world_dropped;
		ap_row[AP_REJECTED] = s->world_rejected;
	}
#endif
	#endif
#ifdef PS2_SCENE_BENCH
    PS2_ScenePrepEnd(SCENE_ADMIT, scene_admit_start);
#endif
	#endif
	#endif
    #ifdef PS2_START_HALL_AUDIT
    R_HallSnapshot();
    #endif
#ifdef PS2_SCENE_BENCH
    PS2_ScenePrepEnd(SCENE_PREP_TOTAL, scene_prep_count);
    PS2_SceneBenchPhaseEnd(SCENE_PREP, scene_prep_start);
#endif
	#ifdef PS2_GS_WORLD_LAZY_COLOR
	#ifdef PS2_GS_ALIAS_DEFER_RASTER
	#ifdef PS2_WORLD_DEPTH_DEFER
	#ifdef PS2_WORLD_SCAN_BYPASS
	if (r_world_native_attempt)
	{
		if (PS2_GS_WorldFrameColourReady()) r_world_scan_status = 1;
		else {
			AP_Stage(AP_BSP);
			R_WorldRecoverScan();
			AP_Stage(AP_RESOLVE);
		}
	}
	#endif
#ifdef PS2_A305P
	AP_TIME(AP_DEPTH, D_PS2_DepthResolve(alias_deferred && PS2_GS_WorldFrameColourReady()));
#else
	D_PS2_DepthResolve(alias_deferred && PS2_GS_WorldFrameColourReady());
#endif
	#endif
#ifdef PS2_A305P
	AP_TIME(AP_ALIAS, R_AliasResolveDeferredEntities(alias_deferred, alias_models_before));
#else
	R_AliasResolveDeferredEntities(alias_deferred, alias_models_before);
#endif
	#endif
#ifdef PS2_RENDER_REST_PROFILE
	PS2_RENDER_MEASURE(RP_LAZY, D_PS2_LazyResolve());
#elif defined(PS2_A305P)
	AP_TIME(AP_LAZY, D_PS2_LazyResolve());
#elif defined(PS2_LAZY_PROFILE)
	{ double started = Sys_FloatTime();
	D_PS2_LazyResolve();
	ps2_lp_time[LP_REPLAY] += Sys_FloatTime() - started; }
#else
	D_PS2_LazyResolve();
#endif
#endif
	#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR
	#ifdef PS2_RENDER_REST_PROFILE
	PS2_RENDER_MEASURE(RP_VIEWMODEL, VID_PS2_ViewModelResolveColour());
	#else
	VID_PS2_ViewModelResolveColour ();
	#endif
	#endif
	#ifdef PS2_GS_VIEWMODEL_PREFLIGHT
	if (viewmodel_deferred && !PS2_GS_ViewModelGSColourOwner()
#ifdef PS2_SCENE_BENCH
        && !PS2_SceneBenchWorldOnly()
#endif
        )
	{
		float fallback_start = 0;
		if (R_COLLECT_DETAILED_TIMINGS())
			fallback_start = Sys_FloatTime ();
		/* Replay the whole model, never just the unaccepted triangle suffix.
		 * World preflight is final: fallback must not append another GS queue. */
		r_viewmodel_software_only = 1;
		VID_PS2_ViewModelCaptureBegin ();
		R_DrawViewModel ();
		VID_PS2_ViewModelCaptureEnd ();
		r_viewmodel_software_only = 0;
		if (R_COLLECT_DETAILED_TIMINGS())
			dv_time2 += Sys_FloatTime () - fallback_start;
	}
	#endif

	#ifdef PS2_GS_PARTICLE_DEFER_RASTER
	if (alias_deferred && !PS2_GS_WorldFrameColourReady())
	{
		float started = R_COLLECT_DETAILED_TIMINGS() ? Sys_FloatTime() : 0;
		/* Original CPU order is aliases, weapon, then particles. Restore draw
		 * snapshots after weapon recovery, never rerun particle simulation. */
		R_ReplayDeferredParticles();
		if (R_COLLECT_DETAILED_TIMINGS()) dp_time2 += Sys_FloatTime() - started;
	}
	#endif
#ifdef PS2_GS_WARP_NATIVE
	if (r_native_warp_view) {
		D_FinishNativeWarp(PS2_GS_WorldFrameColourReady());
		r_frame_warped = true;
	}
#endif
#ifndef PS2_GS_WARP_NATIVE
	V_SetContentsColor (r_viewleaf->contents);
#endif

	if (r_timegraph.value)
		R_TimeGraph ();

	if (r_aliasstats.value)
		R_PrintAliasStats ();
		
	if (r_speeds.value)
		R_PrintTimes ();

	if (r_dspeeds.value)
		R_PrintDSpeeds ();

	if (r_reportsurfout.value && r_outofsurfaces)
		Con_Printf ("Short %d surfaces\n", r_outofsurfaces);

	if (r_reportedgeout.value && r_outofedges)
		Con_Printf ("Short roughly %d edges\n", r_outofedges * 2 / 3);

// back to high floating-point precision
	Sys_HighFPPrecision ();
}

void R_RenderView (void)
{
	int		dummy;
	int		delta;
	
	delta = (byte *)&dummy - r_stack_start;
	if (delta < -10000 || delta > 10000)
		Sys_Error ("R_RenderView: called without enough stack");

	if ( Hunk_LowMark() & 3 )
		Sys_Error ("Hunk is missaligned");

	if ( (long)(&dummy) & 3 )
		Sys_Error ("Stack is missaligned");

	if ( (long)(&r_warpbuffer) & 3 )
		Sys_Error ("Globals are missaligned");

	R_RenderView_ ();
}

/*
================
R_InitTurb
================
*/
void R_InitTurb (void)
{
	int		i;
	
	for (i=0 ; i<(SIN_BUFFER_SIZE) ; i++)
	{
		sintable[i] = AMP + sin(i*3.14159*2/CYCLE)*AMP;
		intsintable[i] = AMP2 + sin(i*3.14159*2/CYCLE)*AMP2;	// AMP2, not 20
	}
}

