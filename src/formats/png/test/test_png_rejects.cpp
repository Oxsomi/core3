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

//Corrupt files must fail the decode; expected failures route their Error to a local so the
// harness keeps counting asserts. Fixtures with broken headers must also fail the info-only pass.

#include "test_png_shared.h"
#include "formats/png/png.h"
#include "formats/inflate/inflate.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/base/string_read_helper.h"
#include "types/container/buffer.h"
#include "types/container/string.h"

//Fixtures whose break is visible before the first IDAT, so the info-only pass must refuse them
// too. Everything else (bomb bounds, filter bytes, zlib/trailer faults) only fails a full decode.
static const C8 *const s_infoReject[] = {
	"bad_signature", "no_ihdr", "ihdr_not_first", "ihdr_bad_len", "ihdr_twice", "ihdr_zero_width",
	"ihdr_zero_height", "ihdr_dim_too_big", "ihdr_bad_depth", "rgb_depth1", "ga_depth1", "rgba_depth1",
	"pal_bad_depth", "ihdr_bad_compression", "ihdr_bad_filter", "ihdr_bad_interlace", "bad_crc_ihdr",
	"bad_crc_idat", "gray_with_plte", "pal_no_plte", "plte_bad_len", "plte_too_many",
	"plte_too_many_for_depth", "trns_type6", "trns_before_plte", "trns_empty_before_plte",
	"trns_longer_than_plte", "trns_gray_bad_len", "trns_rgb_bad_len", "trns_twice", "truncated",
	"chunk_len_huge", "unknown_critical"
};

//The subId each fixture's Error must carry: the break has to be the check that fires, not an
// earlier one that happens to refuse the same file. 0 leaves the failure site unpinned.
static const C8 *const s_subIdNames[] = {
	"ihdr_pixel_wrap", "ihdr_just_under_bound", "trns_gray_bad_len", "trns_rgb_bad_len",
	"trns_twice", "plte_too_many_for_depth", "trailing_after_iend", "idat_trailing_data",
	"idat_trailing_trailer", "pal_index_oob"
};

static const U32 s_subIdValues[] = { 3, 5, 30, 31, 34, 23, 44, 6, 6, 8 };

static Bool pngTest_nameEquals(const C8 *a, const C8 *b) {

	CharString ca = CharString_createRefCStrConst(a);

	return CharString_equalsCStringSensitive(&ca, b);
}

static Bool pngTest_infoRejects(const C8 *name) {

	for(U32 i = 0; i < sizeof(s_infoReject) / sizeof(s_infoReject[0]); ++i) {

		if(pngTest_nameEquals(name, s_infoReject[i]))
			return true;
	}

	return false;
}

static U32 pngTest_expectedSubId(const C8 *name) {

	for(U32 i = 0; i < sizeof(s_subIdNames) / sizeof(s_subIdNames[0]); ++i) {

		if(pngTest_nameEquals(name, s_subIdNames[i]))
			return s_subIdValues[i];
	}

	return 0;
}

void Test_PngRejectsCorrupt(Test *t) {

	Bool allOk = true;

	for(U32 i = 0; i < pngBadFixtureCount; ++i) {

		const PngBadFixture *fx = &pngBadFixtures[i];
		Error local = Error_none();
		PngInfo info;
		Buffer pixels = Buffer_createNull();

		const Bool rejected = !Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixels, &local);

		//The decode hands the pixel buffer over only once the whole image is known good, so a
		// rejected file must leave the caller's pixelsOut untouched.
		const Bool untouched = pixels.ptr == NULL;

		if(pixels.ptr)
			t->alloc->free(t->alloc->ptr, pixels);

		const U32 wantSubId = pngTest_expectedSubId(fx->name);
		const Bool subIdOk = wantSubId == 0 || local.errorSubId == wantSubId;

		const Bool infoOk = !pngTest_infoRejects(fx->name)
			|| !Png_readInfo(fx->data, fx->dataLen, &info, &local);

		if(!rejected || !untouched || !subIdOk || !infoOk) {

			Test_print(t, fx->name);
			allOk = false;
		}
	}

	Test_assert(t, "corrupt fixtures rejected", allOk);
}

void Test_PngRejectsNull(Test *t) {

	Error local = Error_none();
	PngInfo info;
	Buffer pixels = Buffer_createNull();
	const PngFixture *fx = &pngFixtures[0];

	Test_assert(t, "decode null data", !Png_decode(NULL, 100, t->alloc, &info, &pixels, &local));
	Test_assert(t, "decode null alloc", !Png_decode(fx->data, fx->dataLen, NULL, &info, &pixels, &local));
	Test_assert(t, "decode null pixelsOut", !Png_decode(fx->data, fx->dataLen, t->alloc, &info, NULL, &local));
	Test_assert(t, "info null data", !Png_readInfo(NULL, 100, &info, &local));
	Test_assert(t, "info null infoOut", !Png_readInfo(fx->data, fx->dataLen, NULL, &local));

	if(pixels.ptr)
		t->alloc->free(t->alloc->ptr, pixels);
}

//Deterministic mutation fuzz over the valid fixtures: flips IDAT bytes (chunk CRC repaired) and rewraps
// the decompressed filtered stream as stored DEFLATE blocks; a decode may succeed or fail, never crash.
static U64 fuzz_nextState(U64 *state) {

	*state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
	return *state >> 33;
}

static U32 fuzz_crc32(const U8 *d, U64 len) {

	U32 crc = 0xFFFFFFFFu;

	for(U64 i = 0; i < len; ++i) {

		crc ^= d[i];

		for(U32 k = 0; k < 8; ++k)
			crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
	}

	return crc ^ 0xFFFFFFFFu;
}

static Bool fuzz_isIdat(const U8 *f, U64 off) {

	return f[off + 4] == 'I' && f[off + 5] == 'D' && f[off + 6] == 'A' && f[off + 7] == 'T';
}

//Collect up to max IDAT chunks of a valid fixture as (payload offset, length) pairs.
static U32 fuzz_collectIdat(const U8 *f, U64 len, U64 *slots, U32 max) {

	U64 off = 8;
	U32 count = 0;

	while(off + 12 <= len && count < max) {

		const U64 chunkLen = ((U64) f[off] << 24) | ((U64) f[off + 1] << 16) |
			((U64) f[off + 2] << 8) | f[off + 3];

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

static void fuzz_decodeAndFree(Test *t, const U8 *data, U64 len, U64 *okCount) {

	PngInfo info;
	Buffer pixels = Buffer_createNull();
	Error local = Error_none();

	if(Png_decode(data, len, t->alloc, &info, &pixels, &local))
		++*okCount;

	if(pixels.ptr)
		t->alloc->free(t->alloc->ptr, pixels);
}

void Test_PngMutationFuzz(Test *t) {

	const U64 perMode = 32;
	U64 attempts = 0, okCount = 0;

	for(U32 f = 0; f < pngFixtureCount; ++f) {

		const PngFixture *fx = &pngFixtures[f];
		U64 state = 0x9E3779B97F4A7C15ULL ^ ((U64) f * 0x100000001B3ULL);

		//Mode A: compressed-byte mutation with chunk CRC repair.
		for(U64 m = 0; m < perMode; ++m) {

			Buffer copy;

			if(!t->alloc->alloc(t->alloc->ptr, fx->dataLen, &copy, NULL))
				continue;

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

				copy.ptrNonConst[chunkStart + 8 + chunkLen] = (U8) (crc >> 24);
				copy.ptrNonConst[chunkStart + 9 + chunkLen] = (U8) (crc >> 16);
				copy.ptrNonConst[chunkStart + 10 + chunkLen] = (U8) (crc >> 8);
				copy.ptrNonConst[chunkStart + 11 + chunkLen] = (U8) crc;

				fuzz_decodeAndFree(t, copy.ptr, fx->dataLen, &okCount);
				++attempts;
			}

			t->alloc->free(t->alloc->ptr, copy);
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

		Buffer idat;

		if(!t->alloc->alloc(t->alloc->ptr, idatTotal, &idat, NULL))
			continue;

		U64 ip = 0;

		for(U32 c = 0; c < idats; ++c) {

			Buffer_memcpy(Buffer_createRef(idat.ptrNonConst + ip, slots[2 * c + 1]),
				Buffer_createRefConst(fx->data + slots[2 * c], slots[2 * c + 1])
			);

			ip += slots[2 * c + 1];
		}

		Buffer raw;
		U64 rawLen = 0;

		if(!t->alloc->alloc(t->alloc->ptr, idatTotal * 64 + 1024, &raw, NULL)) {

			t->alloc->free(t->alloc->ptr, idat);
			continue;
		}

		const Bool inflated = Inflate_zlib(idat.ptr, idatTotal, raw.ptrNonConst,
			Buffer_length(raw), &rawLen, NULL
		);

		t->alloc->free(t->alloc->ptr, idat);

		if(!inflated || rawLen == 0) {

			t->alloc->free(t->alloc->ptr, raw);
			continue;
		}

		U64 state = 0xA5A5A5A55A5A5A5AULL ^ ((U64) f * 0x9E3779B97F4A7C15ULL);

		for(U64 m = 0; m < perMode; ++m) {

			Buffer file;

			if(!t->alloc->alloc(t->alloc->ptr, fx->dataLen + rawLen + rawLen / 60000 * 5 + 128,
				&file, NULL
			))
				continue;

			Buffer filtered;

			if(!t->alloc->alloc(t->alloc->ptr, rawLen, &filtered, NULL)) {

				t->alloc->free(t->alloc->ptr, file);
				continue;
			}

			Buffer_memcpy(Buffer_createRef(filtered.ptrNonConst, rawLen), Buffer_createRefConst(raw.ptr, rawLen));
			const U64 hit = fuzz_nextState(&state) % rawLen;
			filtered.ptrNonConst[hit] ^= (U8) (fuzz_nextState(&state) | 1);

			//Copy every chunk except the IDATs, inserting one stored-block IDAT at the first.
			U64 src = 8, dst = 8;
			Buffer_memcpy(Buffer_createRef(file.ptrNonConst, 8), Buffer_createRefConst(fx->data, 8));
			Bool inserted = false;
			Bool ok = true;

			while(src + 12 <= fx->dataLen) {

				const U64 chunkLen = ((U64) fx->data[src] << 24) | ((U64) fx->data[src + 1] << 16) |
					((U64) fx->data[src + 2] << 8) | fx->data[src + 3];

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
							b[o++] = (U8) blk;
							b[o++] = (U8) (blk >> 8);
							b[o++] = (U8) (~blk);
							b[o++] = (U8) (~blk >> 8);
							Buffer_memcpy(Buffer_createRef(b + o, blk), Buffer_createRefConst(filtered.ptr + p, blk));
							o += blk;
							p += blk;
						}

						const U32 ad = Buffer_adler32(Buffer_createRefConst(filtered.ptr, rawLen));
						b[o++] = (U8) (ad >> 24);
						b[o++] = (U8) (ad >> 16);
						b[o++] = (U8) (ad >> 8);
						b[o++] = (U8) ad;

						const U64 newLen = o - (dst + 8);
						b[dst] = (U8) (newLen >> 24);
						b[dst + 1] = (U8) (newLen >> 16);
						b[dst + 2] = (U8) (newLen >> 8);
						b[dst + 3] = (U8) newLen;

						const U32 crc = fuzz_crc32(b + dst + 4, 4 + newLen);
						b[o++] = (U8) (crc >> 24);
						b[o++] = (U8) (crc >> 16);
						b[o++] = (U8) (crc >> 8);
						b[o++] = (U8) crc;

						dst = o;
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

				fuzz_decodeAndFree(t, file.ptr, dst, &okCount);
				++attempts;
			}

			t->alloc->free(t->alloc->ptr, filtered);
			t->alloc->free(t->alloc->ptr, file);
		}

		t->alloc->free(t->alloc->ptr, raw);
	}

	//Every attempt must have run to completion; the value of this pass is what the sanitizer
	// builds refuse to see. Some decodes succeed (benign pixel mutations), most fail.
	const Bool fuzzOk = attempts >= (U64) pngFixtureCount * perMode
		&& okCount > 0 && okCount < attempts;

	if(!fuzzOk) {

		CharString msg = CharString_createNull();

		if(CharString_format(t->alloc, &msg, NULL,
			"mutation fuzz: attempts %llu (want >= %llu), okCount %llu",
			(unsigned long long) attempts, (unsigned long long) ((U64) pngFixtureCount * perMode),
			(unsigned long long) okCount
		))
			Test_print(t, msg.ptr);

		CharString_free(&msg, t->alloc);
	}

	Test_assert(t, "mutation fuzz", fuzzOk);
}
