/*
WEAPON_SCHEMATIC.C

Weapons as line drawings: the triangles of the weapon's own model seen from
its left side, drawn into a buffer of depths and directions, with a line where
either changes at once. So every weapon of every map has one, and one that a
mod brings has its own.
*/

#include "cseries.h"
#include "real_math.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "objects/objects.h"
#include "items/weapons.h"
#include "object_mesh.h"
#include "weapon_schematic.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	MAXIMUM_SCHEMATICS = 24,
	/* the buffer's pixels for one of the bitmap's, each way */
	OVERSAMPLE = 3,
	BUFFER_WIDTH = WEAPON_SCHEMATIC_WIDTH * OVERSAMPLE,
	BUFFER_HEIGHT = WEAPON_SCHEMATIC_HEIGHT * OVERSAMPLE,
	MARGIN = 3 * OVERSAMPLE,

	/* native bitmap format 11: A8R8G8B8 */
	SCHEMATIC_FORMAT = 11
};

#define NOTHING (-1e9f)

/* ---------- structures */

struct surface
{
	real depth;
	float normal[3];
};

/* ---------- globals */

static struct
{
	long definition_index;
	struct bitmap_data *bitmap;
	rectangle2d bounds;
} schematics[MAXIMUM_SCHEMATICS];
static short schematic_count;

/* ---------- private code */

static void triangle_draw(struct surface *buffer, real_point3d const corners[3])
{
	real ux = corners[1].x - corners[0].x, uy = corners[1].y - corners[0].y, uz = corners[1].z - corners[0].z;
	real vx = corners[2].x - corners[0].x, vy = corners[2].y - corners[0].y, vz = corners[2].z - corners[0].z;
	real nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
	real length = (real)sqrt(nx * nx + ny * ny + nz * nz), area = nz;
	short x0, x1, y0, y1, x, y;

	if (length < 1e-9f || fabs(area) < 1e-6f)
		return;
	/* (seen from either side) */
	length = nz < 0.f ? -length : length;
	x0 = (short)MAX(floor(MIN(MIN(corners[0].x, corners[1].x), corners[2].x)), 0.);
	x1 = (short)MIN(ceil(MAX(MAX(corners[0].x, corners[1].x), corners[2].x)), BUFFER_WIDTH - 1.);
	y0 = (short)MAX(floor(MIN(MIN(corners[0].y, corners[1].y), corners[2].y)), 0.);
	y1 = (short)MIN(ceil(MAX(MAX(corners[0].y, corners[1].y), corners[2].y)), BUFFER_HEIGHT - 1.);
	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			real px = x + .5f - corners[0].x, py = y + .5f - corners[0].y;
			real b = (px * vy - py * vx) / area, c = (py * ux - px * uy) / area, depth;
			struct surface *pixel = &buffer[y * BUFFER_WIDTH + x];

			if (b < -.001f || c < -.001f || b + c > 1.001f)
				continue;
			depth = corners[0].z + b * uz + c * vz;
			if (depth <= pixel->depth)
				continue;
			pixel->depth = depth;
			pixel->normal[0] = nx / length;
			pixel->normal[1] = ny / length;
			pixel->normal[2] = nz / length;
		}
	}
}

/* how much of a line there is between two neighbours */
static real edge(struct surface const *a, struct surface const *b)
{
	real turned;

	if (a->depth == NOTHING || b->depth == NOTHING)
		return a->depth == b->depth ? 0.f : 1.f;
	if (fabs(a->depth - b->depth) > 5.f * OVERSAMPLE)
		return .85f;
	turned = a->normal[0] * b->normal[0] + a->normal[1] * b->normal[1] + a->normal[2] * b->normal[2];
	return turned < .72f ? .62f : 0.f;
}

/* a point with the direction (`along_x`, `along_z`) turned forwards */
static real_point3d laid(real_point3d const *point, real along_x, real along_z)
{
	real_point3d out;

	out.x = point->x * along_x + point->z * along_z;
	out.y = point->y;
	out.z = point->z * along_x - point->x * along_z;
	return out;
}

/* the mesh's drawing in the bitmap's pixels; FALSE when there is nothing */
static boolean schematic_draw(struct object_mesh const *mesh, uint32_t *pixels, rectangle2d *bounds)
{
	real_point3d low = { 1e9f, 1e9f, 1e9f }, high = { -1e9f, -1e9f, -1e9f };
	struct surface *buffer;
	byte *lines;
	real scale, left, top, middle_x = 0.f, middle_z = 0.f, xx = 0.f, zz = 0.f, xz = 0.f, along_x = 1.f, along_z = 0.f;
	long index;
	short x, y;

	/* (one whose model is stood on end, as the flamethrower's: laid down along
	its length, its top to the left) */
	for (index = 0; index < mesh->vertex_count; index++)
	{
		middle_x += mesh->vertices[index].position.x / mesh->vertex_count;
		middle_z += mesh->vertices[index].position.z / mesh->vertex_count;
	}
	for (index = 0; index < mesh->vertex_count; index++)
	{
		real x_away = mesh->vertices[index].position.x - middle_x, z_away = mesh->vertices[index].position.z - middle_z;

		xx += x_away * x_away;
		zz += z_away * z_away;
		xz += x_away * z_away;
	}
	if (zz > xx * 2.f)
	{
		real angle = .5f * (real)atan2(2.f * xz, xx - zz);

		along_x = (real)cos(angle);
		along_z = (real)sin(angle);
		if (along_z < 0.f)
			along_x = -along_x, along_z = -along_z;
	}
	for (index = 0; index < mesh->vertex_count; index++)
	{
		real_point3d placed = laid(&mesh->vertices[index].position, along_x, along_z), *point = &placed;

		low.x = MIN(low.x, point->x), high.x = MAX(high.x, point->x);
		low.z = MIN(low.z, point->z), high.z = MAX(high.z, point->z);
	}
	if (high.x - low.x < .001f || high.z - low.z < .0005f)
		return FALSE;
	buffer = malloc(sizeof(*buffer) * BUFFER_WIDTH * BUFFER_HEIGHT);
	/* (cseries.h's malloc and free: there is no calloc of its) */
	lines = malloc(BUFFER_WIDTH * BUFFER_HEIGHT);
	if (!buffer || !lines)
	{
		free(buffer);
		free(lines);
		return FALSE;
	}
	memset(pixels, 0, WEAPON_SCHEMATIC_BITMAP_WIDTH * WEAPON_SCHEMATIC_HEIGHT * sizeof(*pixels));
	memset(lines, 0, BUFFER_WIDTH * BUFFER_HEIGHT);
	for (index = 0; index < BUFFER_WIDTH * BUFFER_HEIGHT; index++)
		buffer[index].depth = NOTHING;
	scale = MIN((BUFFER_WIDTH - 2.f * MARGIN) / (high.x - low.x), (BUFFER_HEIGHT - 2.f * MARGIN) / (high.z - low.z));
	left = MARGIN + high.x * scale;
	top = MARGIN + high.z * scale;
	for (index = 0; index < mesh->triangle_count; index++)
	{
		real_point3d corners[3];
		short corner;

		for (corner = 0; corner < 3; corner++)
		{
			real_point3d placed = laid(&mesh->vertices[mesh->triangles[index][corner]].position, along_x, along_z), *point = &placed;

			corners[corner].x = left - point->x * scale;
			corners[corner].y = top - point->z * scale;
			corners[corner].z = point->y * scale;
		}
		triangle_draw(buffer, corners);
	}
	for (y = 1; y < BUFFER_HEIGHT; y++)
	{
		for (x = 1; x < BUFFER_WIDTH; x++)
		{
			struct surface const *pixel = &buffer[y * BUFFER_WIDTH + x];
			real line = MAX(edge(pixel, pixel - 1), edge(pixel, pixel - BUFFER_WIDTH));
			long amount = (long)(line * 255.f), dx, dy;

			/* (a line of about a pixel and a half of the bitmap's) */
			if (!amount)
				continue;
			for (dy = -2; dy <= 1; dy++)
			{
				for (dx = -2; dx <= 1; dx++)
				{
					long at = (y + dy) * BUFFER_WIDTH + x + dx;

					if (y + dy >= 0 && y + dy < BUFFER_HEIGHT && x + dx >= 0 && x + dx < BUFFER_WIDTH && lines[at] < amount)
						lines[at] = (byte)amount;
				}
			}
		}
	}
	for (y = 0; y < WEAPON_SCHEMATIC_HEIGHT; y++)
	{
		for (x = 0; x < WEAPON_SCHEMATIC_WIDTH; x++)
		{
			long line = 0, inside = 0, dx, dy;
			uint32_t alpha;

			for (dy = 0; dy < OVERSAMPLE; dy++)
			{
				for (dx = 0; dx < OVERSAMPLE; dx++)
				{
					long at = (y * OVERSAMPLE + dy) * BUFFER_WIDTH + x * OVERSAMPLE + dx;

					line += lines[at];
					inside += buffer[at].depth != NOTHING;
				}
			}
			line /= OVERSAMPLE * OVERSAMPLE;
			alpha = (uint32_t)MIN(MAX(line, inside * 38 / (OVERSAMPLE * OVERSAMPLE)), 255);
			pixels[y * WEAPON_SCHEMATIC_BITMAP_WIDTH + x] = alpha << 24 | 0xFFFFFF;
		}
	}
	/* (half as large, its lines kept as bright) */
	for (y = 0; y < WEAPON_SCHEMATIC_HEIGHT / 2; y++)
	{
		for (x = 0; x < WEAPON_SCHEMATIC_WIDTH / 2; x++)
		{
			uint32_t const *from = &pixels[y * 2 * WEAPON_SCHEMATIC_BITMAP_WIDTH + x * 2];
			uint32_t sum = (from[0] >> 24) + (from[1] >> 24) + (from[WEAPON_SCHEMATIC_BITMAP_WIDTH] >> 24) +
				(from[WEAPON_SCHEMATIC_BITMAP_WIDTH + 1] >> 24);

			pixels[y * WEAPON_SCHEMATIC_BITMAP_WIDTH + WEAPON_SCHEMATIC_WIDTH + x] = MIN(sum * 3 / 8, 255) << 24 | 0xFFFFFF;
		}
	}
	set_rectangle2d(bounds, 0, 0, (short)MIN(ceil((2.f * MARGIN + (high.x - low.x) * scale) / OVERSAMPLE), WEAPON_SCHEMATIC_WIDTH),
		(short)MIN(ceil((2.f * MARGIN + (high.z - low.z) * scale) / OVERSAMPLE), WEAPON_SCHEMATIC_HEIGHT));
	free(buffer);
	free(lines);
	return TRUE;
}

static struct bitmap_data *schematic_get(short index, boolean small, rectangle2d *bounds)
{
	*bounds = schematics[index].bounds;
	if (small)
		set_rectangle2d(bounds, WEAPON_SCHEMATIC_WIDTH, 0, WEAPON_SCHEMATIC_WIDTH + (bounds->x1 + 1) / 2, (bounds->y1 + 1) / 2);
	return schematics[index].bitmap;
}

/* ---------- code */

void weapon_schematics_reset(
	void)
{
	short index;

	for (index = 0; index < schematic_count; index++)
	{
		if (schematics[index].bitmap)
			bitmap_delete(schematics[index].bitmap);
	}
	memset(schematics, 0, sizeof(schematics));
	schematic_count = 0;
}

struct bitmap_data *weapon_schematic(
	long weapon_index,
	boolean small,
	rectangle2d *bounds)
{
	long definition_index = weapon_get(weapon_index)->definition_index;
	struct object_mesh const *mesh;
	struct bitmap_data *bitmap;
	short index;

	for (index = 0; index < schematic_count; index++)
	{
		if (schematics[index].definition_index == definition_index)
			return schematic_get(index, small, bounds);
	}
	if (schematic_count == MAXIMUM_SCHEMATICS)
		return NULL;
	schematics[index].definition_index = definition_index;
	schematics[index].bitmap = NULL;
	schematic_count++;
	mesh = object_mesh_get(weapon_index);
	if (!mesh)
		return NULL;
	bitmap = bitmap_2d_new(WEAPON_SCHEMATIC_BITMAP_WIDTH, WEAPON_SCHEMATIC_HEIGHT, 0, SCHEMATIC_FORMAT);
	if (!bitmap)
		return NULL;
	if (bitmap->base_address && schematic_draw(mesh, bitmap->base_address, &schematics[index].bounds))
		bitmap_rebuild(bitmap);
	if (!bitmap->hardware_format)
	{
		bitmap_delete(bitmap);
		return NULL;
	}
	schematics[index].bitmap = bitmap;
	return schematic_get(index, small, bounds);
}
