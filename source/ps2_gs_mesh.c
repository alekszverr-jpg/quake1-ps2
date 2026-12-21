/*
 * Copyright (C) 2026 Quake for PlayStation 2 contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * BSP polygon extraction for the experimental PS2 GS renderer.
 *
 * This follows the same edge-walking scheme as GLQuake's
 * BuildSurfaceDisplayList.  Quake BSP faces are convex, so the backend can
 * turn every polygon into a triangle fan without an additional tessellator.
 */

#include <stddef.h>
#include <stdlib.h>
#include <math.h>

#include "quakedef.h"
#include "ps2_gs_mesh.h"
#include "ps2_gs_texture.h"

static ps2_gs_mesh_stats_t mesh_stats;

#ifdef PS2_GS_WORLD_TJUNCTION_MESH
static model_t *junction_model;
static int *junction_order;
static int junction_axis;
static int compare_junction_vertices(const void *pa, const void *pb)
{
	float a = junction_model->vertexes[*(const int *)pa].position[junction_axis];
	float b = junction_model->vertexes[*(const int *)pb].position[junction_axis];
	return a < b ? -1 : a > b;
}
#endif

void PS2_GS_MeshEnd(void)
{
#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	free(junction_order);
	junction_order = NULL;
	junction_model = NULL;
#endif
}

void PS2_GS_MeshBegin(model_t *model)
{
#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	int axis, i;
	PS2_GS_MeshEnd();
	junction_model = model;
	junction_order = malloc(3 * model->numvertexes * sizeof(int));
	if (!junction_order)
		Sys_Error("GS junction index allocation failed");
	for (axis = 0; axis < 3; ++axis)
	{
		int *order = junction_order + axis * model->numvertexes;
		for (i = 0; i < model->numvertexes; ++i) order[i] = i;
		junction_axis = axis;
		qsort(order, model->numvertexes, sizeof(int), compare_junction_vertices);
	}
#else
	(void)model;
#endif
}

#ifdef PS2_GS_WORLD_TJUNCTION_MESH
static int junction_lower_bound(const int *order, int count, int axis, float value)
{
	int low = 0, high = count;
	while (low < high)
	{
		int mid = (low + high) / 2;
		if (junction_model->vertexes[order[mid]].position[axis] < value)
			low = mid + 1;
		else high = mid;
	}
	return low;
}

static int split_junction_edges(model_t *model, const int *original,
	int count, int *result)
{
	int edge, used = 0;
	const float epsilon = 0.001f;
	for (edge = 0; edge < count; ++edge)
	{
		const float *a = model->vertexes[original[edge]].position;
		const float *b = model->vertexes[original[(edge + 1) % count]].position;
		float delta[3], largest = 0, previous = -1;
		int axis = 0, k, first, last, step, index;
		const int *order;
		if (used == PS2_GS_WORLD_PROBE_MAX_VERTS) return 0;
		result[used++] = original[edge];
		for (k = 0; k < 3; ++k)
		{
			delta[k] = b[k] - a[k];
			if (fabsf(delta[k]) > largest) { largest = fabsf(delta[k]); axis = k; }
		}
		if (largest < epsilon) continue;
		order = junction_order + axis * model->numvertexes;
		first = junction_lower_bound(order, model->numvertexes, axis,
			(a[axis] < b[axis] ? a[axis] : b[axis]) + epsilon);
		last = junction_lower_bound(order, model->numvertexes, axis,
			(a[axis] > b[axis] ? a[axis] : b[axis]) - epsilon);
		step = delta[axis] > 0 ? 1 : -1;
		for (index = step > 0 ? first : last - 1;
			index >= first && index < last; index += step)
		{
			int candidate = order[index];
			const float *p = model->vertexes[candidate].position;
			float t = (p[axis] - a[axis]) / delta[axis];
			if (t <= 0 || t >= 1 || (previous >= 0 &&
				fabsf((t - previous) * delta[axis]) < epsilon)) continue;
			for (k = 0; k < 3; ++k)
				if (fabsf(p[k] - (a[k] + t * delta[k])) > epsilon) break;
			if (k != 3) continue;
			if (used == PS2_GS_WORLD_PROBE_MAX_VERTS) return 0;
			result[used++] = candidate;
			previous = t;
		}
	}
	return used;
}
#endif

void PS2_GS_ResetMeshStats(void)
{
	memset(&mesh_stats, 0, sizeof(mesh_stats));
}

const ps2_gs_mesh_stats_t *PS2_GS_GetMeshStats(void)
{
	return &mesh_stats;
}

void PS2_GS_BuildSurfaceMesh(model_t *model, msurface_t *surface)
{
	ps2_gs_poly_t *poly;
	int alloc_size;
	int edge_index;
	int i;
	int vertex_count = surface ? surface->numedges : 0;
#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	int original[PS2_GS_WORLD_PROBE_MAX_VERTS];
	int split[PS2_GS_WORLD_PROBE_MAX_VERTS];
	int use_split = 0;
#endif

	if (!model || !surface || surface->numedges < 3)
		Sys_Error("PS2_GS_BuildSurfaceMesh: invalid BSP face");

#ifdef PS2_GS_WORLD_TJUNCTION_MESH
	if (model == junction_model && junction_order &&
		surface->numedges <= PS2_GS_WORLD_PROBE_MAX_VERTS)
	{
		for (i = 0; i < surface->numedges; ++i)
		{
			edge_index = model->surfedges[surface->firstedge + i];
			original[i] = edge_index >= 0 ? model->edges[edge_index].v[0] :
				model->edges[-edge_index].v[1];
		}
		vertex_count = split_junction_edges(model, original, surface->numedges, split);
		if (!vertex_count)
		{
			vertex_count = surface->numedges;
			mesh_stats.junction_overflows++;
		}
		else
		{
			use_split = 1;
			mesh_stats.junction_vertices += vertex_count - surface->numedges;
		}
	}
#endif

	alloc_size = offsetof(ps2_gs_poly_t, verts) +
		vertex_count * sizeof(ps2_gs_vertex_t);
	poly = Hunk_AllocName(alloc_size, "gs_poly");
	poly->numverts = vertex_count;
	poly->numtriangles = vertex_count - 2;

	for (i = 0; i < vertex_count; ++i)
	{
		mvertex_t *source;
		ps2_gs_vertex_t *dest;
		float s;
		float t;

		#ifdef PS2_GS_WORLD_TJUNCTION_MESH
		if (use_split) source = &model->vertexes[split[i]];
		else
		#endif
		{
		edge_index = model->surfedges[surface->firstedge + i];
		if (edge_index >= 0)
			source = &model->vertexes[model->edges[edge_index].v[0]];
		else
			source = &model->vertexes[model->edges[-edge_index].v[1]];
		}

		dest = &poly->verts[i];
		VectorCopy(source->position, dest->position);

		s = DotProduct(source->position, surface->texinfo->vecs[0]) +
			surface->texinfo->vecs[0][3];
		t = DotProduct(source->position, surface->texinfo->vecs[1]) +
			surface->texinfo->vecs[1][3];

		/* Base texture coordinates match GLQuake and naturally repeat. */
		dest->texcoord[0] = s / surface->texinfo->texture->width;
		dest->texcoord[1] = t / surface->texinfo->texture->height;

		/*
		 * Keep lightmap coordinates local to the surface for now.  The atlas
		 * allocator will add its block offset when lightmaps are uploaded.
		 */
		dest->lightmapcoord[0] =
			(s - surface->texturemins[0] + 8.0f) /
			(surface->extents[0] + 16.0f);
		dest->lightmapcoord[1] =
			(t - surface->texturemins[1] + 8.0f) /
			(surface->extents[1] + 16.0f);
	}

	surface->ps2_gs_poly = poly;
	mesh_stats.surfaces++;
	mesh_stats.vertices += poly->numverts;
	mesh_stats.triangles += poly->numtriangles;
	mesh_stats.bytes += alloc_size;
}
