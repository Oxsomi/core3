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

//types/math/test/test_types_math_oiXX_size_type.cpp
//Migrated from .c to .cpp 12-06 (cpp_famC): same rows/asserts; C++ TU per CPP_MIGRATION.md.

//memory_stream.hpp is the C++ wrapper for memory_stream.h; it goes first at global scope so the system
//headers it needs land outside any namespace. Along the way it pulls buffer.hpp (buffer.h, error.h and
//allocator.h into oxc::c) plus ref_ptr.hpp and string.hpp. test.h, constants.h, basic_alloc.h and
//oiXX.h all carry their own extern "C" guards, so they go inside oxc::c beside the wrapper's C headers.
#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
	#include "types/container/test/basic_alloc.h"
	#include "formats/oiXX/oiXX.h"
}}

//The expected values below are laid out by hand, little endian, exactly as docs/file/oiXX.md specifies for
//on-disk size types; they are written out as literal C tables and are never derived from the functions
//under test, so the tables are an independent oracle rather than a restatement of the implementation.

//getRequiredType rows: the value and the type it must map to. These come straight from the brief
//(0, 255, 256, 65535, 65536, U32_MAX, U32_MAX+1, U64_MAX) plus the 2^63 boundary and the two top values.
//The tables and helpers live in an anonymous namespace: internal linkage keeps the names from colliding
//with any other TU; the extern "C" entry below is the only exported symbol besides the two callbacks.
namespace {

using namespace oxc::c;

static const U64 req_value[] = {
	0ULL, 1ULL, 255ULL, 256ULL, 65535ULL, 65536ULL, 4294967295ULL, 4294967296ULL,
	9223372036854775808ULL, 18446744073709551614ULL, 18446744073709551615ULL
};
static const EXXDataSizeType req_type[] = {
	EXXDataSizeType_U8, EXXDataSizeType_U8, EXXDataSizeType_U8, EXXDataSizeType_U16, EXXDataSizeType_U16,
	EXXDataSizeType_U32, EXXDataSizeType_U32, EXXDataSizeType_U64, EXXDataSizeType_U64, EXXDataSizeType_U64,
	EXXDataSizeType_U64
};

//Little endian bytes for each value, indexed by width in {1,2,4,8}. Every width keeps exactly three rows so
//each row tests something new: row 0 the zero value, row 1 the width limit (every bit set), row 2 a
//byte-order pattern whose bytes are all distinct so a wrong endianness or a zeroed value cannot pass.
//At width 1 byte order is trivial, so row 2 is a mid-range single byte distinct from both other rows.
static const U64 le_value_1[] = { 0ULL, 255ULL, 0x5AULL };
static const U8  le_bytes_1[][8] = { { 0x00 }, { 0xFF }, { 0x5A } };
static const U64 le_value_2[] = { 0ULL, 65535ULL, 13330ULL };
static const U8  le_bytes_2[][8] = { { 0x00, 0x00 }, { 0xFF, 0xFF }, { 0x12, 0x34 } };
static const U64 le_value_4[] = { 0ULL, 4294967295ULL, 287454020ULL };
static const U8  le_bytes_4[][8] = { { 0x00, 0x00, 0x00, 0x00 }, { 0xFF, 0xFF, 0xFF, 0xFF },
	{ 0x44, 0x33, 0x22, 0x11 } };
static const U64 le_value_8[] = { 0ULL, 18446744073709551615ULL, 72623859790382856ULL };
static const U8  le_bytes_8[][8] = {
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
	{ 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01 },
};

static const U8 (*const leBytes[4])[8] = { le_bytes_1, le_bytes_2, le_bytes_4, le_bytes_8 };
static const U64 *const leValues[4] = { le_value_1, le_value_2, le_value_4, le_value_8 };
static const U64 leRowCount[4] = {
	sizeof(le_bytes_1) / sizeof(le_bytes_1[0]), sizeof(le_bytes_2) / sizeof(le_bytes_2[0]),
	sizeof(le_bytes_4) / sizeof(le_bytes_4[0]), sizeof(le_bytes_8) / sizeof(le_bytes_8[0]),
};

//Truncation: a value wider than the type stores only its low `width` bytes, little endian. Widths 1/2/4 take
//a value wider than the type; no U64 is wider than width 8, so its row stores a full value of distinct bytes. Shared
//by the forceWrite and the cursor append truncation rows so both prove the same rule against the same bytes.
static const U64 truncValue[4] = { 0x1234, 0x123456, 0x123456789, 0x0203040506070899 };
static const U8  truncBytes[4][8] = {
	{ 0x34 }, { 0x56, 0x34 }, { 0x89, 0x67, 0x45, 0x23 }, { 0x99, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02 },
};

} // namespace

//The cursor and stream tests allocate through the shared tracked test allocator (BasicAllocator), so every
//allocation is accounted for and BasicAllocator_checkLeakedMem can prove that nothing leaked.

//The two callbacks below are stored by the C side (failAlloc is handed to StreamCursor_create, which keeps
//the pointer), so CPP_MIGRATION.md gives them C linkage. "extern "C" static" is not valid C++, and both
//names are unique to this TU, so plain extern "C" definitions at global scope are the form; the types are
//fully qualified because the C headers live inside oxc::c.
extern "C" oxc::c::Bool oixxFailAlloc(void *allocator, oxc::c::U64 length, oxc::c::Buffer *output, oxc::c::Error *e_rr) {

	oxc::c::Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, oxc::c::Error_outOfMemory(0, "oixxFailAlloc() simulated OOM"));

clean:
	return s_uccess;
}

extern "C" void oixxFailFree(void *allocator, oxc::c::Buffer buf) {

	(void) allocator;
	(void) buf;
}

namespace {

using namespace oxc::c;

static void Test_oixxRequiredType(Test *test) {

	Test_setModule(test, "oiXX getRequiredType");

	const U64 count = sizeof(req_value) / sizeof(req_value[0]);

	for (U64 i = 0; i < count; ++i)
		Test_assert(test, "getRequiredType", EXXDataSizeType_getRequiredType(req_value[i]) == req_type[i]);
}

static void Test_oixxBufferConsume(Test *test) {

	Test_setModule(test, "oiXX Buffer_consumeSizeType");

	for (U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type = (EXXDataSizeType) w;

		for (U64 r = 0; r < leRowCount[w]; ++r) {

			//Exact fit: a buffer of exactly `width` bytes holds the value and drains to empty. Row 0 is the zero
			//value, row 1 the width limit, row 2 the byte-order pattern (see the table comment above).
			U8 data[8] = { 0 };

			for (U64 b = 0; b < width; ++b)
				data[b] = leBytes[w][r][b];

			Buffer buf = Buffer_createRef(data, width);
			U64 result = 0xDEADBEEF;
			Error err = Error_none();

			Test_assert(test, "consume exact fit",
				Buffer_consumeSizeType(&buf, type, &result, &err) && result == leValues[w][r] &&
				Buffer_length(buf) == 0
			);
		}

		//One byte short: the consume must refuse, leave buf untouched and zero *result. This is the same code
		//path for every row, so it is run once per width (on the byte-order pattern row) rather than per row.
		//At width 1 that buffer is empty, which Buffer reports as a null pointer rather than out of bounds.
		U8 shortData[8] = { 0 };

		for (U64 b = 0; b + 1 < width; ++b)
			shortData[b] = leBytes[w][2][b];

		Buffer shortBuf = Buffer_createRef(shortData, width - 1);
		U64 shortResult = 0xDEADBEEF;
		Error shortErr = Error_none();
		const EGenericError shortKind = width == 1 ? EGenericError_NullPointer : EGenericError_OutOfBounds;

		Test_assert(test, "consume one short fails", !Buffer_consumeSizeType(&shortBuf, type, &shortResult, &shortErr));
		Test_assert(test, "consume one short kind", shortErr.genericError == shortKind);
		Test_assert(test, "consume one short result zero", shortResult == 0);
		Test_assert(test, "consume one short buf unchanged", Buffer_length(shortBuf) == width - 1);

		//The same short-buffer refusal with a NULL Error must still return false and still leave buf alone;
		//*result is zeroed by the function before it reads, so it is 0 here too.
		Buffer shortBuf2 = Buffer_createRef(shortData, width - 1);
		U64 shortResult2 = 0xDEADBEEF;

		Test_assert(test, "consume one short null e_rr", !Buffer_consumeSizeType(&shortBuf2, type, &shortResult2, NULL) &&
			shortResult2 == 0 && Buffer_length(shortBuf2) == width - 1
		);

		//NULL rows for every checked pointer and the invalid enum; *result is preset to 0 only after the NULL guard
		U8 data[8] = { 0 };

		for (U64 b = 0; b < width; ++b)
			data[b] = leBytes[w][2][b];

		Buffer buf = Buffer_createRef(data, sizeof(data));
		U64 result = 0xDEADBEEF;
		Error err = Error_none();

		Test_assert(test, "consume null buf", !Buffer_consumeSizeType(NULL, type, &result, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 0 && result == 0xDEADBEEF
		);

		err = Error_none();
		Test_assert(test, "consume null result", !Buffer_consumeSizeType(&buf, type, NULL, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 2 &&
			Buffer_length(buf) == sizeof(data)
		);

		err = Error_none();
		Test_assert(test, "consume invalid enum", !Buffer_consumeSizeType(&buf, EXXDataSizeType_Count, &result, &err) &&
			err.genericError == EGenericError_InvalidEnum && err.paramId == 1 && result == 0 &&
			Buffer_length(buf) == sizeof(data)
		);

		//The invalid-enum refusal with a NULL Error must still return false, zero *result and leave buf alone
		err = Error_none();
		Test_assert(test, "consume invalid enum null e_rr",
			!Buffer_consumeSizeType(&buf, EXXDataSizeType_Count, &result, NULL) &&
			result == 0 && Buffer_length(buf) == sizeof(data)
		);

		//A success row with a NULL Error must not crash and must still read the value
		err = Error_none();
		Test_assert(test, "consume null e_rr success", Buffer_consumeSizeType(&buf, type, &result, NULL) &&
			result == leValues[w][2]
		);
	}
}
static void Test_oixxForceRW(Test *test) {

	Test_setModule(test, "oiXX Buffer_forceRead/WriteSizeType");

	for (U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type = (EXXDataSizeType) w;

		for (U64 r = 0; r < leRowCount[w]; ++r) {

			//Exact-size heap buffers so a read or write past the type's width is visible to ASan
			Buffer heapBuf;
			Error heapErr = Error_none();

			if (!BasicAllocator_instance.alloc(NULL, width, &heapBuf, &heapErr)) {
				Test_assert(test, "force heap alloc", false);
				continue;
			}

			U8 *heap = heapBuf.ptrNonConst;

			for (U64 b = 0; b < width; ++b)
				heap[b] = leBytes[w][r][b];

			Test_assert(test, "forceRead little endian", Buffer_forceReadSizeType(heap, type) == leValues[w][r]);

			//forceWrite must store the same little endian bytes back and report the width
			for (U64 b = 0; b < width; ++b)
				heap[b] = 0;

			Test_assert(test, "forceWrite returns width", Buffer_forceWriteSizeType(heap, type, leValues[w][r]) == width);

			Bool bytesOk = true;

			for (U64 b = 0; b < width; ++b)
				if (heap[b] != leBytes[w][r][b]) {
					bytesOk = false;
					break;
				}

			Test_assert(test, "forceWrite little endian", bytesOk);

			BasicAllocator_instance.free(NULL, heapBuf);
		}

		//Truncation (shared truncValue/truncBytes tables): forceWrite stores the low `width` bytes of the value
		Buffer truncBuf;
		Error truncErr = Error_none();

		if (!BasicAllocator_instance.alloc(NULL, width, &truncBuf, &truncErr)) {
			Test_assert(test, "force trunc heap alloc", false);
			continue;
		}

		U8 *heap = truncBuf.ptrNonConst;

		for (U64 b = 0; b < width; ++b)
			heap[b] = 0;

		Test_assert(test, "forceWrite truncates", Buffer_forceWriteSizeType(heap, type, truncValue[w]) == width);

		Bool truncOk = true;

		for (U64 b = 0; b < width; ++b)
			if (heap[b] != truncBytes[w][b]) {
				truncOk = false;
				break;
			}

		Test_assert(test, "forceWrite truncated bytes", truncOk);

		BasicAllocator_instance.free(NULL, truncBuf);

		//NULL ptr and invalid type both read as 0; a write reports 0 and stores nothing
		Test_assert(test, "forceRead null ptr", Buffer_forceReadSizeType(NULL, type) == 0);
		Test_assert(test, "forceRead invalid type", Buffer_forceReadSizeType((const U8*) "", EXXDataSizeType_Count) == 0);

		U8 pattern[8];

		for (U64 b = 0; b < sizeof(pattern); ++b)
			pattern[b] = 0xAA;

		Test_assert(test, "forceWrite null ptr", Buffer_forceWriteSizeType(NULL, type, 1) == 0);
		Test_assert(test, "forceWrite invalid type", Buffer_forceWriteSizeType(pattern, EXXDataSizeType_Count, 1) == 0);

		Bool patternOk = true;

		for (U64 b = 0; b < sizeof(pattern); ++b)
			if (pattern[b] != 0xAA) {
				patternOk = false;
				break;
			}

		Test_assert(test, "forceWrite invalid type stores nothing", patternOk);
	}
}

static Bool Test_oixxReadCursor(
	Test *test, const U8 *data, U64 len, const RefPtrType *type, const Allocator *alloc,
	MemoryStreamRef **stream, StreamCursor *cursor
) {

	if (!MemoryStream_createFromBufferRegion(Buffer_createRefConst(data, len), 0, len,
		EMemoryStreamFlags_None, type, stream, &test->err
	)) {
		Test_assert(test, "read stream create", false);
		return false;
	}

	if (!StreamCursor_create(*stream, 0, false, alloc, cursor, &test->err)) {
		Test_assert(test, "read cursor create", false);
		RefPtr_dec(stream);
		return false;
	}

	return true;
}
static void Test_oixxStreamCursorConsume(Test *test) {

	Test_setModule(test, "oiXX StreamCursor_consumeSizeType");

	const Allocator alloc = BasicAllocator_instance;
	const RefPtrType type = MemoryStream_makeType(&alloc);

	for (U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type_ = (EXXDataSizeType) w;

		//Two back-to-back non-zero values: the width limit (row 1) then the byte-order pattern (row 2). Both are
		//non-zero, so a consume that wrongly yields 0 cannot pass; the pattern row also proves byte order.
		U8 data[16] = { 0 };
		//data holds the two rows back to back: 2*width bytes. SIZE_BYTE_TYPE is {1,2,4,8}, so width <= 8;
		//lim restates that cap so the optimiser can prove both fills stay inside data[16].
		const U64 lim = width <= 8 ? width : 8;

		for (U64 b = 0; b < lim; ++b) {
			data[b] = leBytes[w][1][b];
			data[lim + b] = leBytes[w][2][b];
		}

		MemoryStreamRef *stream = NULL;
		StreamCursor cursor = { 0 };

		if (!Test_oixxReadCursor(test, data, 2 * width, &type, &alloc, &stream, &cursor))
			continue;

		//Exact fit at offset 0 reads the width-limit value and advances *it by the width
		U64 it = 0, result = 0xDEADBEEF;
		Error err = Error_none();

		Test_assert(test, "cursor consume limit row",
			StreamCursor_consumeSizeType(&cursor, &it, type_, &result, &alloc, &err) && result == leValues[w][1] &&
			it == width
		);

		//The next exact fit reads the byte-order pattern value at offset `width`
		err = Error_none();
		Test_assert(test, "cursor consume pattern row",
			StreamCursor_consumeSizeType(&cursor, &it, type_, &result, &alloc, &err) && result == leValues[w][2] &&
			it == 2 * width
		);

		//Limit+1: consuming again starts past the stream end and must refuse, leaving *it unchanged
		U64 resultAfter = 0xDEADBEEF;
		err = Error_none();

		Test_assert(test, "cursor consume past end fails",
			!StreamCursor_consumeSizeType(&cursor, &it, type_, &resultAfter, &alloc, &err) &&
			err.genericError == EGenericError_OutOfBounds && it == 2 * width
		);

		//The same past-end refusal with a NULL Error must still return false and leave *it alone; *result is
		//zeroed by the function before it reads, so it is 0 here
		U64 resultNull = 0xDEADBEEF;
		U64 itBeforeNull = it;

		Test_assert(test, "cursor consume past end null e_rr",
			!StreamCursor_consumeSizeType(&cursor, &it, type_, &resultNull, &alloc, NULL) &&
			resultNull == 0 && it == itBeforeNull
		);

		//A success row with a NULL Error must still work and still read a non-zero value; rewind to offset 0
		it = 0;
		result = 0xDEADBEEF;

		Test_assert(test, "cursor consume null e_rr",
			StreamCursor_consumeSizeType(&cursor, &it, type_, &result, &alloc, NULL) && result == leValues[w][1] &&
			it == width
		);

		//NULL rows for every checked pointer and the invalid enum, each leaving *it unchanged
		U64 itNull = 0xDEADBEEF;
		err = Error_none();
		Test_assert(test, "cursor consume null cursor",
			!StreamCursor_consumeSizeType(NULL, &itNull, type_, &result, &alloc, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 0 && itNull == 0xDEADBEEF
		);

		err = Error_none();
		Test_assert(test, "cursor consume null it",
			!StreamCursor_consumeSizeType(&cursor, NULL, type_, &result, &alloc, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 1
		);

		err = Error_none();
		Test_assert(test, "cursor consume null result",
			!StreamCursor_consumeSizeType(&cursor, &itNull, type_, NULL, &alloc, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 3 && itNull == 0xDEADBEEF
		);

		err = Error_none();
		Test_assert(test, "cursor consume invalid enum",
			!StreamCursor_consumeSizeType(&cursor, &itNull, EXXDataSizeType_Count, &result, &alloc, &err) &&
			err.genericError == EGenericError_InvalidEnum && err.paramId == 2 && itNull == 0xDEADBEEF
		);

		//The invalid-enum refusal with a NULL Error must still return false and leave *it and *result alone; the
		//enum guard fires before the function touches *result, so result keeps its preset value
		U64 resultUntouched = 0xDEADBEEF;
		U64 itUntouched = 0xDEADBEEF;

		Test_assert(test, "cursor consume invalid enum null e_rr",
			!StreamCursor_consumeSizeType(&cursor, &itUntouched, EXXDataSizeType_Count, &resultUntouched, &alloc, NULL) &&
			itUntouched == 0xDEADBEEF && resultUntouched == 0xDEADBEEF
		);

		StreamCursor_close(&cursor, &alloc);
		RefPtr_dec(&stream);
	}
}
static void Test_oixxStreamCursorAppend(Test *test) {

	Test_setModule(test, "oiXX StreamCursor_appendSizeType");

	const Allocator alloc = BasicAllocator_instance;
	const RefPtrType type = MemoryStream_makeType(&alloc);

	for (U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type_ = (EXXDataSizeType) w;

		//A fixed writable (non resizable) stream twice the type width: appending the width-limit value then the
		//byte-order pattern fills it, so a third append must refuse. Both values are non-zero and the stored bytes
		//are compared back, so an append that wrongly stored 0 cannot pass.
		MemoryStreamRef *stream = NULL;
		StreamCursor cursor = { 0 };

		if (!MemoryStream_create(2 * width, EMemoryStreamFlags_IsWritable, &type, &stream, &test->err)) {
			Test_assert(test, "append stream create", false);
			continue;
		}

		if (!StreamCursor_create(stream, 0, true, &alloc, &cursor, &test->err)) {
			Test_assert(test, "append cursor create", false);
			RefPtr_dec(&stream);
			continue;
		}

		U64 it = 0;
		Error err = Error_none();

		Test_assert(test, "cursor append limit row",
			StreamCursor_appendSizeType(&cursor, &it, leValues[w][1], type_, &alloc, &err) && it == width
		);

		Test_assert(test, "cursor append pattern row",
			StreamCursor_appendSizeType(&cursor, &it, leValues[w][2], type_, &alloc, &err) && it == 2 * width
		);

		//Limit+1: the next append runs past the fixed stream end and must refuse, leaving *it alone
		U64 itBefore = it;
		err = Error_none();

		Test_assert(test, "cursor append past end fails",
			!StreamCursor_appendSizeType(&cursor, &it, leValues[w][2], type_, &alloc, &err) &&
			err.genericError == EGenericError_OutOfBounds && it == itBefore
		);

		//The same past-end refusal with a NULL Error must still return false and leave *it alone
		Test_assert(test, "cursor append past end null e_rr",
			!StreamCursor_appendSizeType(&cursor, &it, leValues[w][2], type_, &alloc, NULL) && it == itBefore
		);

		StreamCursor_close(&cursor, &alloc);

		//Reading the backing buffer after the flush proves the stored bytes are the non-zero little endian limit
		//and pattern rows, independent of the reader
		const MemoryStream *ms = RefPtr_data(stream, MemoryStream);
		Bool bytesOk = ms->parent.size >= 2 * width;

		for (U64 b = 0; bytesOk && b < width; ++b)
			if (ms->data.ptr[b] != leBytes[w][1][b]) {
				bytesOk = false;
			}

		for (U64 b = 0; bytesOk && b < width; ++b)
			if (ms->data.ptr[width + b] != leBytes[w][2][b]) {
				bytesOk = false;
			}

		Test_assert(test, "append stored little endian limit+pattern", bytesOk);

		RefPtr_dec(&stream);

		//A second fixed stream proves a success append driven with a NULL Error still stores the non-zero pattern
		//bytes, so the NULL-e_rr success path is checked against the bytes and not just the return value
		MemoryStreamRef *stream2 = NULL;
		StreamCursor cursor2 = { 0 };

		if (!MemoryStream_create(width, EMemoryStreamFlags_IsWritable, &type, &stream2, &test->err)) {
			Test_assert(test, "append null e_rr stream create", false);
			continue;
		}

		if (!StreamCursor_create(stream2, 0, true, &alloc, &cursor2, &test->err)) {
			Test_assert(test, "append null e_rr cursor create", false);
			RefPtr_dec(&stream2);
			continue;
		}

		U64 itNull = 0;

		Test_assert(test, "cursor append null e_rr",
			StreamCursor_appendSizeType(&cursor2, &itNull, leValues[w][2], type_, &alloc, NULL) && itNull == width
		);

		StreamCursor_close(&cursor2, &alloc);

		const MemoryStream *ms2 = RefPtr_data(stream2, MemoryStream);
		Bool bytesOk2 = ms2->parent.size >= width;

		for (U64 b = 0; bytesOk2 && b < width; ++b)
			if (ms2->data.ptr[b] != leBytes[w][2][b]) {
				bytesOk2 = false;
			}

		Test_assert(test, "append null e_rr stored bytes", bytesOk2);

		RefPtr_dec(&stream2);

		//A third fixed stream carries the NULL/invalid-enum rows and the truncation row: a value wider than the
		//type stores only its low `width` bytes, checked against the shared truncBytes table
		MemoryStreamRef *stream3 = NULL;
		StreamCursor cursor3 = { 0 };

		if (!MemoryStream_create(width, EMemoryStreamFlags_IsWritable, &type, &stream3, &test->err)) {
			Test_assert(test, "append trunc stream create", false);
			continue;
		}

		if (!StreamCursor_create(stream3, 0, true, &alloc, &cursor3, &test->err)) {
			Test_assert(test, "append trunc cursor create", false);
			RefPtr_dec(&stream3);
			continue;
		}

		U64 itNull3 = 0xDEADBEEF;
		err = Error_none();
		Test_assert(test, "cursor append null cursor",
			!StreamCursor_appendSizeType(NULL, &itNull3, 1, type_, &alloc, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 0 && itNull3 == 0xDEADBEEF
		);

		err = Error_none();
		Test_assert(test, "cursor append null it",
			!StreamCursor_appendSizeType(&cursor3, NULL, 1, type_, &alloc, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 1
		);

		err = Error_none();
		Test_assert(test, "cursor append invalid enum",
			!StreamCursor_appendSizeType(&cursor3, &itNull3, 1, EXXDataSizeType_Count, &alloc, &err) &&
			err.genericError == EGenericError_InvalidEnum && err.paramId == 3 && itNull3 == 0xDEADBEEF
		);

		//Truncation: append a value wider than the type; only the low `width` bytes are stored
		U64 itTrunc = 0;

		Test_assert(test, "cursor append truncation",
			StreamCursor_appendSizeType(&cursor3, &itTrunc, truncValue[w], type_, &alloc, &err) && itTrunc == width
		);

		//The stream is now full; a further append with a NULL Error and an invalid enum with a NULL Error must
		//both refuse and leave *it alone
		Test_assert(test, "cursor append past end null e_rr trunc",
			!StreamCursor_appendSizeType(&cursor3, &itTrunc, 1, type_, &alloc, NULL) && itTrunc == width
		);

		Test_assert(test, "cursor append invalid enum null e_rr",
			!StreamCursor_appendSizeType(&cursor3, &itTrunc, 1, EXXDataSizeType_Count, &alloc, NULL) &&
			itTrunc == width
		);

		StreamCursor_close(&cursor3, &alloc);

		const MemoryStream *ms3 = RefPtr_data(stream3, MemoryStream);
		Bool bytesOk3 = ms3->parent.size >= width;

		for (U64 b = 0; bytesOk3 && b < width; ++b)
			if (ms3->data.ptr[b] != truncBytes[w][b]) {
				bytesOk3 = false;
			}

		Test_assert(test, "append truncation stored bytes", bytesOk3);

		RefPtr_dec(&stream3);
	}
}
static void Test_oixxAllocFail(Test *test) {

	Test_setModule(test, "oiXX allocation failure");

	//The size type functions allocate nothing themselves; the allocation in their call path is the cursor cache.
	//Drive it with a failing allocator rather than assuming, and confirm the refusal is reported, not swallowed.
	const Allocator alloc = BasicAllocator_instance;
	const Allocator failAlloc = { .ptr = NULL, .alloc = oixxFailAlloc, .free = oixxFailFree };
	const RefPtrType type = MemoryStream_makeType(&alloc);

	MemoryStreamRef *stream = NULL;
	StreamCursor cursor = { 0 };
	Error err = Error_none();

	if (!MemoryStream_create(64, EMemoryStreamFlags_IsWritable, &type, &stream, &err)) {
		Test_assert(test, "oom setup stream", false);
		return;
	}

	err = Error_none();
	Test_assert(test, "cursor create fails under OOM",
		!StreamCursor_create(stream, 0, false, &failAlloc, &cursor, &err) &&
		err.genericError == EGenericError_OutOfMemory
	);

	RefPtr_dec(&stream);
}

} // namespace

extern "C" void Test_oiXXSizeType(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_oixxRequiredType(test);
	Test_oixxBufferConsume(test);
	Test_oixxForceRW(test);
	Test_oixxStreamCursorConsume(test);
	Test_oixxStreamCursorAppend(test);
	Test_oixxAllocFail(test);

	//Every stream, cursor and exact-size buffer above came from BasicAllocator, so the shared tracked
	//counters must be back at zero once the suite is done
	BasicAllocator_checkLeakedMem(test);

	Test_setModule(test, NULL);
}
