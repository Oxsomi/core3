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

#pragma once

#include "types/math/vec4f.hpp"
#include "types/container/buffer.hpp"
#include "types/container/string.hpp"

namespace oxc { namespace c {
	extern "C" {
		#include "types/mesh/test/mesh_test.h"
	}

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

		if(r->info.indexCount % 3 || Buffer_length(r->indices) != (U64) r->info.indexCount * sizeof(U32))
			return false;

		const U64 count = (U64) r->info.vertexCount;
		const U32 *const indices = (const U32*) r->indices.ptr;

		for(U64 i = 0; i < r->info.indexCount; ++i)
			if((U64) indices[i] >= count)
				return false;

		return true;
	}

	static const U64 meshMutIterations = 1500;
	static const U64 meshMutSeed = 0x9E3779B97F4A7C15ULL;

	using MeshMutToken = U64 (*)(const U8*, U64, U64*);

	struct MeshMutSeed {
		const C8 *name, *bytes;
		MeshWriteFunc write;
		Bool attributes;
		U64 length;
	};

	inline CharString Test_meshMutLine(const C8 *bytes, U64 len, U64 *pos) {

		const U64 start = *pos;

		while(*pos < len && bytes[*pos] != '\n')
			++*pos;

		U64 end = *pos;

		if(*pos < len)
			++*pos;

		if(end > start && bytes[end - 1] == '\r')
			--end;

		return CharString_createRefSizedConst(bytes + start, end - start, false);
	}

	inline U64 Test_meshMutApply(U64 *rand, U8 *bytes, U64 len, U64 cap, MeshMutToken tokenStart) {

		if(!len)
			return len;

		switch(Test_meshMutRand(rand) % 7) {

		case 0: {

			const U64 flips = 1 + Test_meshMutRand(rand) % 3;

			for(U64 i = 0; i < flips; ++i)
				bytes[Test_meshMutRand(rand) % len] ^= (U8) (1ULL << (Test_meshMutRand(rand) % 8));

			break;
		}

		case 1: {
			static const U8 values[4] = { 0x00, 0xFF, 0x7F, 0x80 };
			bytes[Test_meshMutRand(rand) % len] = values[Test_meshMutRand(rand) % 4];
			break;
		}

		case 2:

			return Test_meshMutRand(rand) % (len + 1);

		case 3: {

			const U64 start = Test_meshMutRand(rand) % len;
			const U64 size = 1 + Test_meshMutRand(rand) % (len - start);

			Buffer_memmove(
				Buffer_createRef(bytes + start, len - start), Buffer_createRef(bytes + start + size, len - start - size)
			);

			return len - size;
		}

		case 4: {

			const U64 start = Test_meshMutRand(rand) % len;
			const U64 size = 1 + Test_meshMutRand(rand) % (len - start);

			if(len + size <= cap) {
				Buffer_memmove(
					Buffer_createRef(bytes + len, size), Buffer_createRef(bytes + start, size)
				);

				return len + size;
			}

			break;
		}

		case 5: {

			static const U32 values[3] = { 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF };

			if(len >= 4) {

				const U32 v = values[Test_meshMutRand(rand) % 3];
				const U64 pos = Test_meshMutRand(rand) % (len - 3);

				for(U8 i = 0; i < 4; ++i)
					bytes[pos + i] = (U8) (v >> (8 * i));
			}

			break;
		}

		default: {

			static const C8 *const tokens[4] = { "99999999999", "-1", "1e999", "nan" };

			U64 starts[32];
			U64 count = 0;

			for(U64 i = 0; i < len && count < 32; ++i)
				if(Test_meshMutTokenChar((C8) bytes[i]) && (!i || !Test_meshMutTokenChar((C8) bytes[i - 1])))
					starts[count++] = i;

			if(count) {

				const Bool aimFace = tokenStart && (Test_meshMutRand(rand) & 1) != 0;
				const U64 faceStart = aimFace ? tokenStart(bytes, len, rand) : U64_MAX;
				const U64 start = faceStart != U64_MAX ? faceStart : starts[Test_meshMutRand(rand) % count];

				U64 end = start;

				while(end < len && Test_meshMutTokenChar((C8) bytes[end]))
					++end;

				const C8 *const token = tokens[Test_meshMutRand(rand) % 4];
				const U64 tokenLen = CharString_calcStrLen(token, U64_MAX);

				if(len + tokenLen - (end - start) <= cap) {

					Buffer_memmove(
						Buffer_createRef(bytes + start + tokenLen, len - end),
						Buffer_createRefConst(bytes + end, len - end)
					);

					Buffer_memmove(
						Buffer_createRef(bytes + start, tokenLen), Buffer_createRefConst(token, tokenLen)
					);

					len = len + tokenLen - (end - start);
				}
			}

			break;
		}
		}

		return len;
	}

	template<typename Counts>
	inline void Test_meshMutFail(
		Test *t,
		Counts *counts,
		U64 *field,
		const C8 *which,
		const C8 *seedName,
		U64 iter,
		U64 rand
	) {

		++*field;

		if(counts->firstFailSeen)
			return;

		counts->firstFailSeen = true;
		oxc::String line(*t->alloc);

		if(line.format(
			nullptr, "mesh mutation %s: seed=%s iter=%llu rand=0x%llx", which, seedName,
			(unsigned long long) iter, (unsigned long long) rand
		))
			Test_print(t, line.data());
	}

	template<typename Counts, typename Check>
	inline void Test_meshMutRun(
		Test *t,
		const MeshMutSeed &seed,
		MeshReadFunc read,
		MeshMutToken tokenStart,
		U64 *rand,
		Counts *counts,
		Check check
	) {

		const U64 size = seed.length ? seed.length : CharString_calcStrLen(seed.bytes, U64_MAX);
		oxc::Buffer written(*t->alloc);
		Buffer source = Buffer_createRefConst(seed.bytes, size);

		if(seed.write) {

			MeshResult r = Test_meshRead(t, read, seed.bytes, size, EMeshFlags_None, seed.attributes, false, &t->err);

			if(r.ok)
				written.handle() = Test_meshWrite(t, seed.write, &r, EMeshFlags_None);

			MeshResult_free(t, &r);
			source = written.handle();
		}

		const U64 length = Buffer_length(source);

		if(!Test_assert(t, seed.name, length != 0))
			return;

		const U64 cap = length * 2 + 64;
		oxc::Buffer work(*t->alloc);

		if(!work.createUninitializedBytes(cap, &t->err) || Buffer_length(work.handle()) != cap) {
			++counts->workFails;
			return;
		}

		for(U64 i = 0; i < meshMutIterations; ++i) {

			Buffer_memcpy(Buffer_createRef(work.handle().ptrNonConst, length), source);
			const U64 before = *rand;
			const U64 len = Test_meshMutApply(rand, work.handle().ptrNonConst, length, cap, tokenStart);
			oxc::Buffer exact(*t->alloc);

			if(!exact.createUninitializedBytes(len, &t->err) || Buffer_length(exact.handle()) != len) {
				Test_meshMutFail(t, counts, &counts->exactFails, "exact", seed.name, i, before);
				continue;
			}

			Buffer_memcpy(exact.handle(), Buffer_createRefConst(work.handle().ptr, len));
			check(t, seed.name, i, before, exact, Test_meshMutInputHasNaN(exact.handle().ptr, len), counts);
		}
	}

} }
