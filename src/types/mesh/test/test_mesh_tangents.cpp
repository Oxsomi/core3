/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
*  This is called dual licensing.
*/

//types/mesh/test/test_mesh_tangents.cpp

#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/mesh/mesh.h"
	#include "types/math/pack.h"
	#include "types/base/error.h"
}}

using namespace oxc::c;

struct TangentVertex {
	U32 normal;
	F32 uv[2];
	F32 tangent[4];
};

static const MeshAttributeEntry tangentEntries[3] = {
	{ .attribute = EMeshAttribute_Normal, .encoding = EMeshAttributeEncoding_Oct, .format = ETextureFormatId_R32u },
	{ .attribute = EMeshAttribute_Uv0, .encoding = EMeshAttributeEncoding_Raw, .format = ETextureFormatId_RG32f },
	{ .attribute = EMeshAttribute_Tangent, .encoding = EMeshAttributeEncoding_Raw, .format = ETextureFormatId_RGBA32f }
};

//Two triangles: 0, 1, 2 and 0, 2, 3

struct TangentMesh {

	F32 positions[4][3];
	U32 indices[6];
	TangentVertex vertices[4];
	MeshFlat mesh;

	TangentMesh(const F32 (&pos)[4][3], const F32 (&uvs)[4][2], const oxc::F32x4 &normal) :
		indices{ 0, 1, 2, 0, 2, 3 }, vertices{}, mesh{}
	{
		for(U8 i = 0; i < 4; ++i) {

			for(U8 j = 0; j < 3; ++j)
				positions[i][j] = pos[i][j];

			vertices[i].normal = U32_packOct32(normal.handle());
			vertices[i].uv[0] = uvs[i][0];
			vertices[i].uv[1] = uvs[i][1];
		}

		mesh.vertexCount = 4;
		mesh.triangleCount = 2;
		mesh.positionFormat = (U8) ETextureFormatId_RGB32f;
		mesh.positions = Buffer_createRef(positions, sizeof(positions));
		mesh.indices = Buffer_createRef(indices, sizeof(indices));
		mesh.attributes = Buffer_createRef(vertices, sizeof(vertices));
		mesh.attributeLayout = MeshAttributeLayout_create(tangentEntries, 3);
	}
};

static const F32 square[4][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } };
static const F32 squareUvs[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

//Plain floats: an F32x4 member after the arrays pads the struct, which MSVC on ARM64 refuses (C4324 as an error)

struct TangentRow {
	const C8 *name;
	F32 positions[4][3], uvs[4][2];
	F32 normal[3];
	F32 first[4], last[4];        //The tangents of vertex 0, which both triangles use, and vertex 3
};

static const TangentRow tangentRows[] = {
	{
		"square", { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } },
		{ 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }
	},
	{
		"mirroredUvs", { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } }, { { 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } },
		{ 0, 0, 1 }, { -1, 0, 0, -1 }, { -1, 0, 0, -1 }
	},
	{
		"tiltedNormal", { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } },
		{ 0.6f, 0, 0.8f }, { 0.8f, 0, -0.6f, 1 }, { 0.8f, 0, -0.6f, 1 }
	},
	{
		"noUvArea", { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } }, {},
		{ 0, 1, 0 }, { -1, 0, 0, 1 }, { -1, 0, 0, 1 }
	},
	{
		"twoDirections", { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0.5f, 1 } },
		{ 0, 0, 1 }, { 0.942809f, -0.333333f, 0, 1 }, { 0, -1, 0, 1 }
	},
	{
		//The second triangle has almost no area in uv space, so vertex 0 follows the first
		"tinyUvArea", { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
		{ { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1e-5f, 2 } },
		{ 0, 0, 1 }, { 1, 0, 0, 1 }, { 0, -1, 0, 1 }
	}
};

static void Test_tangentRefused(Test *t, const C8 *name, const MeshFlat &mesh, EGenericError error, U32 errorSubId) {
	Error err = Error_none();
	const Bool computed = MeshFlat_computeTangents(&mesh, t->alloc, &err);
	Test_assert(t, name, !computed);
	Test_assert(t, name, err.genericError == error && err.errorSubId == errorSubId);
}

extern "C" void Test_meshTangents(Test *t) {

	Test_setModule(t, "mesh/derive tangents");

	for(const TangentRow &row : tangentRows) {

		TangentMesh mesh(row.positions, row.uvs, oxc::F32x4(row.normal[0], row.normal[1], row.normal[2]));
		const Bool computed = MeshFlat_computeTangents(&mesh.mesh, t->alloc, &t->err);
		Test_assert(t, row.name, computed);

		const oxc::F32x4 first = oxc::F32x4::load(mesh.vertices[0].tangent), last = oxc::F32x4::load(mesh.vertices[3].tangent);
		Test_assert(t, row.name, first.eqApprox(oxc::F32x4::load(row.first), 0, 2e-3f));
		Test_assert(t, row.name, last.eqApprox(oxc::F32x4::load(row.last), 0, 2e-3f));
		Test_assert(t, row.name, mesh.vertices[3].uv[1] == row.uvs[3][1]);
	}

	//Refusals

	const TangentMesh source(square, squareUvs, oxc::F32x4(0, 0, 1));
	MeshFlat mesh = source.mesh;

	mesh.attributeLayout = MeshAttributeLayout_create(tangentEntries, 2);
	Test_tangentRefused(t, "noTangent", mesh, EGenericError_InvalidState, 2);

	MeshAttributeEntry entries[3] = { tangentEntries[0], tangentEntries[1], tangentEntries[2] };
	entries[2].format = ETextureFormatId_RGB32f;
	mesh.attributeLayout = MeshAttributeLayout_create(entries, 3);
	Test_tangentRefused(t, "threeChannelTangent", mesh, EGenericError_InvalidParameter, 3);

	mesh = source.mesh;
	mesh.attributes = Buffer_createRefConst(source.vertices, sizeof(source.vertices));
	Test_tangentRefused(t, "constAttributes", mesh, EGenericError_ConstData, 0);

	mesh.attributes = Buffer_createRefConst(source.vertices, sizeof(source.vertices) - 1);
	Test_tangentRefused(t, "shortAttributes", mesh, EGenericError_OutOfBounds, 0);
}
