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

//formats/png/test/test_png_rejects.cpp

#include "types/container/string.hpp"
#include "test_png_shared.h"

namespace oxc { namespace c {
	#include "formats/png/png.h"
	#include "../png_internal.h"
	#include "formats/inflate/inflate.h"
	#include "types/base/endianness.h"
}}

using namespace oxc;

void Test_PngRejectsCorrupt(Test *t) {

	for(U32 i = 0; i < pngBadFixtureCount; ++i) {

		const PngBadFixture *fx = &pngBadFixtures[i];

		Error decodeErr = Error_none();
		PngInfo info = { 7, 8, 3, 4, 5, 6, 0.5f, 9, 10 };
		const PngInfo before = info;
		oxc::Buffer pixels(*t->alloc);

		//The decode hands the pixel buffer over only once the whole image is known good, so a
		// rejected file must leave the caller's info and pixels untouched. PngInfo has no padding.
		Bool good = !Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixels.handle(), &decodeErr) &&
			decodeErr.genericError == fx->genericError &&
			decodeErr.paramId == fx->paramId &&
			decodeErr.errorSubId == fx->errorSubId &&
			!pixels.handle().ptr &&
			Buffer_eq(Buffer_createRefConst(&info, sizeof(info)), Buffer_createRefConst(&before, sizeof(before)));

		//The info-only pass is always run, even when the decode already failed above.
		Error infoErr = Error_none();
		PngInfo infoOnly = before;
		const Bool infoOk = Png_readInfo(fx->data, fx->dataLen, &infoOnly, &infoErr);

		if(fx->infoRejects)
			good = good && !infoOk &&
				infoErr.genericError == fx->genericError &&
				infoErr.paramId == fx->paramId &&
				infoErr.errorSubId == fx->infoSubId &&
				Buffer_eq(Buffer_createRefConst(&infoOnly, sizeof(infoOnly)), Buffer_createRefConst(&before, sizeof(before)));

		else good = good && infoOk;

		Test_assert(t, fx->name, good);
	}
}

void Test_PngRejectsNull(Test *t) {

	PngInfo info{};
	oxc::Buffer pixels(*t->alloc);
	const PngFixture *fx = &pngFixtures[0];

	for(U32 i = 0; i < 5; ++i) {

		static const C8 *const names[] = {
			"decode null data", "decode null alloc", "decode null pixelsOut", "info null data", "info null infoOut"
		};

		static const U32 params[] = { 0, 2, 4, 0, 2 };
		Error local = Error_none();
		const U8 *data = i == 0 || i == 3 ? NULL : fx->data;
		const Bool ok = i < 3 ?
			Png_decode(data, fx->dataLen, i == 1 ? NULL : t->alloc, &info, i == 2 ? NULL : &pixels.handle(), &local) :
			Png_readInfo(data, fx->dataLen, i == 4 ? NULL : &info, &local);

		Test_assert(t, names[i], !ok && local.genericError == EGenericError_NullPointer &&
			local.paramId == params[i] && !local.errorSubId
		);
	}
}

//Deterministic mutation fuzz over the valid fixtures: flips IDAT bytes (chunk CRC repaired) and rewraps
// the decompressed filtered stream as stored DEFLATE blocks; a decode may succeed or fail, never crash.
static U64 fuzz_nextState(U64 *state) {
	*state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
	return *state >> 33;
}

static U32 fuzz_crc32(const U8 *d, U64 len) {
	return png_crc(0xFFFFFFFFu, d, len) ^ 0xFFFFFFFFu;
}

static Bool fuzz_isIdat(const U8 *f, U64 off) {
	return f[off + 4] == 'I' && f[off + 5] == 'D' && f[off + 6] == 'A' && f[off + 7] == 'T';
}

//Collect up to max IDAT chunks of a valid fixture as (payload offset, length) pairs.
static U32 fuzz_collectIdat(const U8 *f, U64 len, U64 *slots, U32 max) {

	U64 off = 8;
	U32 count = 0;

	while(off + 12 <= len && count < max) {

		const U64 chunkLen = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(f, len), off, NULL, NULL));

		if(off + 12 + chunkLen > len)
			break;

		if(fuzz_isIdat(f, off) && chunkLen > 0) {
			slots[2 * count] = off + 8;
			slots[2 * count + 1] = chunkLen;
			++count;
		}

		off += 12 + chunkLen;
	}

	return count;
}

static void fuzz_decode(Test *t, const U8 *data, U64 len, U64 *okCount) {

	PngInfo info;
	oxc::Buffer pixels(*t->alloc);
	Error local = Error_none();

	if(Png_decode(data, len, t->alloc, &info, &pixels.handle(), &local))
		++*okCount;
}

void Test_PngMutationFuzz(Test *t) {

	const U64 perMode = 32;
	U64 attempts = 0, okCount = 0;

	for(U32 f = 0; f < pngFixtureCount; ++f) {

		const PngFixture *fx = &pngFixtures[f];
		U64 state = 0x9E3779B97F4A7C15ULL ^ ((U64) f * 0x100000001B3ULL);

		//Mode A: compressed-byte mutation with chunk CRC repair.
		for(U64 m = 0; m < perMode; ++m) {

			oxc::Buffer copyBytes(*t->alloc);

			if(!copyBytes.createUninitializedBytes(fx->dataLen, &t->err)) {
				Test_assert(t, "copy allocated", false);
				return;
			}

			auto copy = copyBytes.handle();

			Buffer_memcpy(Buffer_createRef(copy.ptrNonConst, fx->dataLen),
				Buffer_createRefConst(fx->data, fx->dataLen)
			);

			U64 slots[64];
			const U32 idats = fuzz_collectIdat(fx->data, fx->dataLen, slots, 32);

			if(idats > 0) {

				const U64 which = fuzz_nextState(&state) % idats;
				const U64 chunkStart = slots[2 * which] - 8;
				const U64 chunkLen = slots[2 * which + 1];
				const U64 pos = slots[2 * which] + fuzz_nextState(&state) % chunkLen;

				copy.ptrNonConst[pos] ^= (U8) (fuzz_nextState(&state) | 1);

				const U32 crc = fuzz_crc32(copy.ptr + chunkStart + 4, 4 + chunkLen);

				if(!Buffer_writeU32(copy, chunkStart + 8 + chunkLen, U32_swapEndianness(crc), &t->err)) {
					Test_assert(t, "crc", false);
					return;
				}

				fuzz_decode(t, copy.ptr, fx->dataLen, &okCount);
				++attempts;
			}
		}
	}

	//Mode B: filtered-stream mutation on the small fixtures, re-wrapped as stored blocks.
	for(U32 f = 0; f < pngFixtureCount; ++f) {

		const PngFixture *fx = &pngFixtures[f];

		if(fx->dataLen > 4096)
			continue;

		U64 slots[64];
		const U32 idats = fuzz_collectIdat(fx->data, fx->dataLen, slots, 32);

		if(idats == 0)
			continue;

		U64 idatTotal = 0;

		for(U32 c = 0; c < idats; ++c)
			idatTotal += slots[2 * c + 1];

		oxc::Buffer idatBytes(*t->alloc);

		if(!idatBytes.createUninitializedBytes(idatTotal, &t->err)) {
			Test_assert(t, "idat allocated", false);
			return;
		}

		auto idat = idatBytes.handle();

		U64 ip = 0;

		for(U32 c = 0; c < idats; ++c) {

			Buffer_memcpy(Buffer_createRef(idat.ptrNonConst + ip, slots[2 * c + 1]),
				Buffer_createRefConst(fx->data + slots[2 * c], slots[2 * c + 1])
			);

			ip += slots[2 * c + 1];
		}

		U64 rawLen = 0;
		oxc::Buffer rawBytes(*t->alloc);

		if(!rawBytes.createUninitializedBytes(idatTotal * 64 + 1024, &t->err)) {
			Test_assert(t, "raw allocated", false);
			return;
		}

		auto raw = rawBytes.handle();

		const Bool inflated = Inflate_zlib(idat.ptr, idatTotal, raw.ptrNonConst,
			Buffer_length(raw), &rawLen, NULL
		);

		if(!inflated || !rawLen)
			continue;

		U64 state = 0xA5A5A5A55A5A5A5AULL ^ ((U64) f * 0x9E3779B97F4A7C15ULL);

		for(U64 m = 0; m < perMode; ++m) {

			const U64 fileSize = fx->dataLen + rawLen + rawLen / 60000 * 5 + 128;
			oxc::Buffer fileBytes(*t->alloc);

			if(!fileBytes.createUninitializedBytes(fileSize, &t->err)) {
				Test_assert(t, "file allocated", false);
				return;
			}

			auto file = fileBytes.handle();

			oxc::Buffer filteredBytes(*t->alloc);

			if(!filteredBytes.createUninitializedBytes(rawLen, &t->err)) {
				Test_assert(t, "filtered allocated", false);
				return;
			}

			auto filtered = filteredBytes.handle();

			Buffer_memcpy(Buffer_createRef(filtered.ptrNonConst, rawLen), Buffer_createRefConst(raw.ptr, rawLen));
			const U64 hit = fuzz_nextState(&state) % rawLen;
			filtered.ptrNonConst[hit] ^= (U8) (fuzz_nextState(&state) | 1);

			//Copy every chunk except the IDATs, inserting one stored-block IDAT at the first.
			U64 src = 8, dst = 8;
			Buffer_memcpy(Buffer_createRef(file.ptrNonConst, 8), Buffer_createRefConst(fx->data, 8));
			Bool inserted = false;
			Bool ok = true;

			while(src + 12 <= fx->dataLen) {

				const auto source = Buffer_createRefConst(fx->data, fx->dataLen);
				const U64 chunkLen = U32_swapEndianness(Buffer_readU32(source, src, NULL, NULL));

				if(src + 12 + chunkLen > fx->dataLen)
					break;

				if(fuzz_isIdat(fx->data, src)) {

					if(!inserted) {

						inserted = true;
						U64 o = dst + 4;
						U8 *b = file.ptrNonConst;

						b[o++] = 'I'; b[o++] = 'D'; b[o++] = 'A'; b[o++] = 'T';
						b[o++] = 0x78; b[o++] = 0x9C;

						U64 p = 0;

						while(p < rawLen) {

							const U64 blk = (rawLen - p > 65535) ? 65535 : (rawLen - p);
							const Bool last = (p + blk) >= rawLen;

							b[o++] = last ? 1 : 0;
							if (
								!Buffer_writeU16(file, o, (U16) blk, &t->err) ||
								!Buffer_writeU16(file, o + 2, (U16) ~blk, &t->err)
							) {
								Test_assert(t, "block size", false);
								return;
							}

							o += 4;
							Buffer_memcpy(Buffer_createRef(b + o, blk), Buffer_createRefConst(filtered.ptr + p, blk));
							o += blk;
							p += blk;
						}

						const U32 ad = filteredBytes.adler32();
						const U32 newLen = (U32) (o - dst - 4);

						if (
							!Buffer_writeU32(file, o, U32_swapEndianness(ad), &t->err) ||
							!Buffer_writeU32(file, dst, U32_swapEndianness(newLen), &t->err)
						) {
							Test_assert(t, "size and hash", false);
							return;
						}

						const U32 crc = fuzz_crc32(b + dst + 4, 4 + newLen);

						if(!Buffer_writeU32(file, o + 4, U32_swapEndianness(crc), &t->err)) {
							Test_assert(t, "crc", false);
							return;
						}

						dst = o + 8;
					}
				}

				else {

					if(dst + 12 + chunkLen > Buffer_length(file)) {
						ok = false;
						break;
					}

					Buffer_memcpy(Buffer_createRef(file.ptrNonConst + dst, 12 + chunkLen),
						Buffer_createRefConst(fx->data + src, 12 + chunkLen)
					);

					dst += 12 + chunkLen;
				}

				src += 12 + chunkLen;
			}

			if(ok && inserted) {
				fuzz_decode(t, file.ptr, dst, &okCount);
				++attempts;
			}
		}
	}

	//Every attempt must have run to completion; the value of this pass is what the sanitizer
	// builds refuse to see. Some decodes succeed (benign pixel mutations), most fail.
	const Bool fuzzOk = attempts >= (U64) pngFixtureCount * perMode &&
		okCount > 0 && okCount < attempts;

	if(!fuzzOk) {

		String msg(*t->alloc);

		if(msg.format(NULL,
			"mutation fuzz: attempts %llu (want >= %llu), okCount %llu",
			(unsigned long long) attempts, (unsigned long long) ((U64) pngFixtureCount * perMode),
			(unsigned long long) okCount
		))
			Test_print(t, msg.data());
	}

	Test_assert(t, "mutation fuzz", fuzzOk);
}
