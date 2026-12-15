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

//types/mesh/test/mesh_mutation.hpp
//The five mutation helpers both the OBJ and the PLY mutation corpora share.

#pragma once

namespace oxc { namespace c {
	inline U64 Test_meshMutRand(U64 *state) {

		U64 x = *state;

		x ^= x << 13;
		x ^= x >> 7;
		x ^= x << 17;

		*state = x;
		return x;
	}

	inline Bool Test_meshMutTokenChar(C8 c) {
		return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E';
	}

	//Whether the input already names a NaN: an F32 NaN pattern at any alignment or "nan" in any case.
	//An infinity parses to an infinity, so it does not lift the no-NaN invariant.

	inline Bool Test_meshMutInputHasNaN(const U8 *bytes, U64 len) {

		for(U64 i = 0; i + 4 <= len; ++i) {

			const U32 w = (U32) bytes[i] | ((U32) bytes[i + 1] << 8) | ((U32) bytes[i + 2] << 16) |
				((U32) bytes[i + 3] << 24);

			if((w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu))
				return true;
		}

		for(U64 i = 0; i + 3 <= len; ++i)
			if (
				(C8) (bytes[i] | 0x20) == 'n' && (C8) (bytes[i + 1] | 0x20) == 'a' && (C8) (bytes[i + 2] | 0x20) == 'n'
			)
				return true;

		return false;
	}

	//Whether the positions buffer carries a NaN at any of its F32 slots.

	inline Bool Test_meshMutPositionsHaveNaN(const Buffer positions) {

		const U64 len = Buffer_length(positions);

		for(U64 i = 0; i + 4 <= len; i += 4) {

			const U32 w = (U32) positions.ptr[i] | ((U32) positions.ptr[i + 1] << 8) |
				((U32) positions.ptr[i + 2] << 16) | ((U32) positions.ptr[i + 3] << 24);

			if((w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu))
				return true;
		}

		return false;
	}

	//Every index inside the vertex count the positions buffer holds, and indexCount a multiple of three.

	inline Bool Test_meshMutIndicesWellFormed(const MeshResult *r) {

		if(r->info.indexCount % 3)
			return false;

		const U64 count = (U64) r->info.vertexCount;
		const U32 *const indices = (const U32*) r->indices.ptr;

		for(U64 i = 0; i < r->info.indexCount; ++i)
			if((U64) indices[i] >= count)
				return false;

		return true;
	}

} }
