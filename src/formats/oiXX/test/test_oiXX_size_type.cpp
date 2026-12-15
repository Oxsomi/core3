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

//formats/oiXX/test/test_oiXX_size_type.cpp
//Tests the oiXX size type APIs against hand laid out little endian tables and NULL/invalid-enum guard rows.

//memory_stream.hpp is the C++ wrapper for memory_stream.h; it goes first at global scope so the system
// headers it needs land outside any namespace.
#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
	#include "types/container/test/basic_alloc.h"
	#include "formats/oiXX/oiXX.h"
}}

using namespace oxc::c;

//The expected values below are laid out by hand, little endian, per docs/file/oiXX.md, and are never
// derived from the functions under test.

//getRequiredType rows: the value and the type it must map to, covering every width boundary. The tables
// and helpers live in an anonymous namespace for internal linkage.
namespace {

static const U64 req_value[] = {
	0ULL, 1ULL, 255ULL, 256ULL, 65535ULL, 65536ULL, 4294967295ULL, 4294967296ULL,
	9223372036854775808ULL, 18446744073709551614ULL, 18446744073709551615ULL
};

static const EXXDataSizeType req_type[] = {
	EXXDataSizeType_U8, EXXDataSizeType_U8, EXXDataSizeType_U8, EXXDataSizeType_U16, EXXDataSizeType_U16,
	EXXDataSizeType_U32, EXXDataSizeType_U32, EXXDataSizeType_U64, EXXDataSizeType_U64, EXXDataSizeType_U64,
	EXXDataSizeType_U64
};

//Little endian bytes for each value, indexed by width in {1,2,4,8}. Each width keeps three rows: the zero
// value, the width limit, and a byte-order pattern with all bytes distinct.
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

//Truncation: a value wider than the type stores only its low `width` bytes, little endian. Used by the
// forceWrite truncation row.
static const U64 truncValue[4] = { 0x1234, 0x123456, 0x123456789, 0x0203040506070899 };
static const U8  truncBytes[4][8] = {
	{ 0x34 }, { 0x56, 0x34 }, { 0x89, 0x67, 0x45, 0x23 }, { 0x99, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02 },
};

} // namespace

//The cursor and stream tests allocate through the shared tracked test allocator (BasicAllocator), so every
// allocation is accounted for and BasicAllocator_checkLeakedMem can prove that nothing leaked.

//The two callbacks need C linkage (the C side stores the pointer); extern "C" { static ... } gives both C
// and internal linkage for the bundled builds.
extern "C" {

static Bool oixxFailAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;
	retError(clean, Error_outOfMemory(0, "oixxFailAlloc() simulated OOM"));

clean:
	return s_uccess;
}

static void oixxFailFree(void *allocator, Buffer buf) {
	(void) allocator;
	(void) buf;
}

} // extern "C"

namespace {

static void Test_oixxRequiredType(Test *test) {

	Test_setModule(test, "oiXX getRequiredType");

	const U64 count = sizeof(req_value) / sizeof(req_value[0]);
	Bool requiredOk = true;

	for(U64 i = 0; i < count; ++i)
		requiredOk = requiredOk && EXXDataSizeType_getRequiredType(req_value[i]) == req_type[i];

	Test_assert(test, "getRequiredType all rows", requiredOk);
}

static void Test_oixxBufferConsume(Test *test) {

	Test_setModule(test, "oiXX Buffer_consumeSizeType");

	Bool exactFitOk = true;
	Bool shortOk = true;
	Bool shortNullErrOk = true;

	for(U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type = (EXXDataSizeType) w;

		for(U64 r = 0; r < leRowCount[w]; ++r) {

			//Exact fit: a buffer of exactly `width` bytes holds the value and drains to empty. Row 0 is the zero
			// value, row 1 the width limit, row 2 the byte-order pattern (see the table comment above).
			U8 data[8] = { 0 };

			for(U64 b = 0; b < width; ++b)
				data[b] = leBytes[w][r][b];

			Buffer buf = Buffer_createRef(data, width);
			U64 result = 0xDEADBEEF;
			Error err = Error_none();

			exactFitOk = exactFitOk && Buffer_consumeSizeType(&buf, type, &result, &err) && result == leValues[w][r] &&
				Buffer_length(buf) == 0;
		}

		//One byte short: the consume must refuse, leave buf untouched and zero *result. Run once per width
		// (on the byte-order pattern row).
		U8 shortData[8] = { 0 };

		for(U64 b = 0; b + 1 < width; ++b)
			shortData[b] = leBytes[w][2][b];

		Buffer shortBuf = Buffer_createRef(shortData, width - 1);
		U64 shortResult = 0xDEADBEEF;
		Error shortErr = Error_none();

		const Bool shortRefused = !Buffer_consumeSizeType(&shortBuf, type, &shortResult, &shortErr);

		//U8 refuses with NullPointer paramId 0, every other width with OutOfBounds paramId 1.
		const Bool shortErrOk = width == 1 ?
			shortErr.genericError == EGenericError_NullPointer && shortErr.paramId == 0 :
			shortErr.genericError == EGenericError_OutOfBounds && shortErr.paramId == 1;

		shortOk = shortOk && shortRefused && shortResult == 0 &&
			Buffer_length(shortBuf) == width - 1 && shortErrOk;

		//The same short-buffer refusal with a NULL Error must still return false and still leave buf alone;
		//*result is zeroed by the function before it reads, so it is 0 here too.
		Buffer shortBuf2 = Buffer_createRef(shortData, width - 1);
		U64 shortResult2 = 0xDEADBEEF;

		shortNullErrOk = shortNullErrOk && !Buffer_consumeSizeType(&shortBuf2, type, &shortResult2, NULL) &&
			shortResult2 == 0 && Buffer_length(shortBuf2) == width - 1;
	}

	Test_assert(test, "consume exact fit all widths", exactFitOk);
	Test_assert(test, "consume one short refused all widths", shortOk);
	Test_assert(test, "consume one short null e_rr all widths", shortNullErrOk);
}
static void Test_oixxForceRW(Test *test) {

	Test_setModule(test, "oiXX Buffer_forceRead/WriteSizeType");

	Bool forceReadOk = true;
	Bool forceWriteOk = true;
	Bool truncOk = true;
	Bool readRefusedOk = true;
	Bool writeRefusedOk = true;

	for(U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type = (EXXDataSizeType) w;

		for(U64 r = 0; r < leRowCount[w]; ++r) {

			//Exact-size heap buffers so a read or write past the type's width is visible to ASan
			Buffer heapBuf;
			Error heapErr = Error_none();

			if(!BasicAllocator_instance.alloc(NULL, width, &heapBuf, &heapErr)) {
				forceReadOk = false;
				forceWriteOk = false;
				continue;
			}

			U8 *heap = heapBuf.ptrNonConst;

			for(U64 b = 0; b < width; ++b)
				heap[b] = leBytes[w][r][b];

			forceReadOk = forceReadOk && Buffer_forceReadSizeType(heap, type) == leValues[w][r];

			//forceWrite must store the same little endian bytes back and report the width
			for(U64 b = 0; b < width; ++b)
				heap[b] = 0;

			const U64 written = Buffer_forceWriteSizeType(heap, type, leValues[w][r]);
			Bool bytesOk = written == width;

			for(U64 b = 0; bytesOk && b < width; ++b)
				if(heap[b] != leBytes[w][r][b])
					bytesOk = false;

			forceWriteOk = forceWriteOk && bytesOk;

			BasicAllocator_instance.free(NULL, heapBuf);
		}

		//Truncation (shared truncValue/truncBytes tables): forceWrite stores the low `width` bytes of the value
		Buffer truncBuf;
		Error truncErr = Error_none();

		if(!BasicAllocator_instance.alloc(NULL, width, &truncBuf, &truncErr)) {
			truncOk = false;
			continue;
		}

		U8 *heap = truncBuf.ptrNonConst;

		for(U64 b = 0; b < width; ++b)
			heap[b] = 0;

		const U64 truncWritten = Buffer_forceWriteSizeType(heap, type, truncValue[w]);
		Bool truncBytesOk = truncWritten == width;

		for(U64 b = 0; truncBytesOk && b < width; ++b)
			if(heap[b] != truncBytes[w][b])
				truncBytesOk = false;

		truncOk = truncOk && truncBytesOk;

		BasicAllocator_instance.free(NULL, truncBuf);

		//NULL ptr and invalid type both read as 0; a write reports 0 and stores nothing
		readRefusedOk = readRefusedOk && Buffer_forceReadSizeType(NULL, type) == 0 &&
			Buffer_forceReadSizeType((const U8*) "", EXXDataSizeType_Count) == 0;

		U8 pattern[8];

		for(U64 b = 0; b < sizeof(pattern); ++b)
			pattern[b] = 0xAA;

		const U64 nullWrite = Buffer_forceWriteSizeType(NULL, type, 1);
		const U64 invalidWrite = Buffer_forceWriteSizeType(pattern, EXXDataSizeType_Count, 1);
		Bool patternOk = true;

		for(U64 b = 0; b < sizeof(pattern); ++b)
			if(pattern[b] != 0xAA)
				patternOk = false;

		writeRefusedOk = writeRefusedOk && nullWrite == 0 && invalidWrite == 0 && patternOk;
	}

	Test_assert(test, "forceRead little endian all rows", forceReadOk);
	Test_assert(test, "forceWrite little endian all rows", forceWriteOk);
	Test_assert(test, "forceWrite truncates all widths", truncOk);
	Test_assert(test, "forceRead refusals all widths", readRefusedOk);
	Test_assert(test, "forceWrite refusals all widths", writeRefusedOk);
}

static Bool Test_oixxReadCursor(
	Test *test,
	const U8 *data,
	U64 len,
	const RefPtrType *type,
	const Allocator *alloc,
	StreamCursor *cursor
) {
	MemoryStreamRef *raw = nullptr;

	if(!MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(data, len), 0, len, EMemoryStreamFlags_None, type, &raw, &test->err
	)) {
		Test_assert(test, "read stream create", false);
		return false;
	}

	const auto stream = oxc::RefPtr<MemoryStream>::adopt(raw);

	if(!StreamCursor_create(stream.handle(), 0, false, alloc, cursor, &test->err)) {
		Test_assert(test, "read cursor create", false);
		return false;
	}

	return true;
}

static void Test_oixxStreamCursorConsume(Test *test) {

	Test_setModule(test, "oiXX StreamCursor_consumeSizeType");

	const Allocator alloc = BasicAllocator_instance;
	const RefPtrType type = MemoryStream_makeType(&alloc);

	Bool limitOk = true;
	Bool patternOk = true;
	Bool pastEndOk = true;
	Bool nullErrOk = true;

	for(U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type_ = (EXXDataSizeType) w;

		//Two back-to-back non-zero values: the width limit (row 1) then the byte-order pattern (row 2). Both are
		// non-zero, so a consume that wrongly yields 0 cannot pass; the pattern row also proves byte order.
		U8 data[16] = { 0 };

		//data holds the two rows back to back: 2*width bytes. SIZE_BYTE_TYPE is {1,2,4,8}, so width <= 8;
		//lim restates that cap so the optimiser can prove both fills stay inside data[16].
		const U64 lim = width <= 8 ? width : 8;

		for(U64 b = 0; b < lim; ++b) {
			data[b] = leBytes[w][1][b];
			data[lim + b] = leBytes[w][2][b];
		}

		StreamCursor cursor = { 0 };

		if(!Test_oixxReadCursor(test, data, 2 * width, &type, &alloc, &cursor))
			continue;

		//Exact fit at offset 0 reads the width-limit value and advances *it by the width
		U64 it = 0, result = 0xDEADBEEF;
		Error err = Error_none();

		limitOk = limitOk && StreamCursor_consumeSizeType(&cursor, &it, type_, &result, &alloc, &err) &&
			result == leValues[w][1] && it == width;

		//The next exact fit reads the byte-order pattern value at offset `width`
		err = Error_none();

		patternOk = patternOk && StreamCursor_consumeSizeType(&cursor, &it, type_, &result, &alloc, &err) &&
			result == leValues[w][2] && it == 2 * width;

		//Limit+1: consuming again starts past the stream end and must refuse, leaving *it unchanged; the refusal
		// is out of bounds at paramId 2 (StreamCursor_read).
		U64 resultAfter = 0xDEADBEEF;
		err = Error_none();

		pastEndOk = pastEndOk && !StreamCursor_consumeSizeType(&cursor, &it, type_, &resultAfter, &alloc, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramId == 2 && !err.errorSubId && !resultAfter &&
			it == 2 * width;

		//The same past-end refusal with a NULL Error must still return false and leave *it alone; *result is
		// zeroed by the function before it reads, so it is 0 here
		U64 resultNull = 0xDEADBEEF;
		U64 itBeforeNull = it;

		pastEndOk = pastEndOk && !StreamCursor_consumeSizeType(&cursor, &it, type_, &resultNull, &alloc, NULL) &&
			resultNull == 0 && it == itBeforeNull;

		//A success row with a NULL Error must still work and still read a non-zero value; rewind to offset 0
		it = 0;
		result = 0xDEADBEEF;

		nullErrOk = nullErrOk && StreamCursor_consumeSizeType(&cursor, &it, type_, &result, &alloc, NULL) &&
			result == leValues[w][1] && it == width;

		StreamCursor_close(&cursor, &alloc);
	}

	Test_assert(test, "cursor consume limit row all widths", limitOk);
	Test_assert(test, "cursor consume pattern row all widths", patternOk);
	Test_assert(test, "cursor consume past end all widths", pastEndOk);
	Test_assert(test, "cursor consume null e_rr all widths", nullErrOk);
}

static void Test_oixxStreamCursorAppend(Test *test) {

	Test_setModule(test, "oiXX StreamCursor_appendSizeType");

	const Allocator alloc = BasicAllocator_instance;
	const RefPtrType type = MemoryStream_makeType(&alloc);

	Bool limitOk = true;
	Bool patternOk = true;
	Bool pastEndOk = true;
	Bool storedOk = true;
	Bool nullErrOk = true;

	for(U64 w = 0; w < 4; ++w) {

		const U64 width = SIZE_BYTE_TYPE[w];
		const EXXDataSizeType type_ = (EXXDataSizeType) w;

		//A fixed writable stream twice the type width: appending the width-limit value then the byte-order
		// pattern fills it, so a third append must refuse; the stored bytes are compared back.
		MemoryStreamRef *raw = nullptr;
		StreamCursor cursor = { 0 };

		if(!MemoryStream_create(2 * width, EMemoryStreamFlags_IsWritable, &type, &raw, &test->err)) {
			Test_assert(test, "append stream create", false);
			continue;
		}

		const auto stream = oxc::RefPtr<MemoryStream>::adopt(raw);

		if(!StreamCursor_create(stream.handle(), 0, true, &alloc, &cursor, &test->err)) {
			Test_assert(test, "append cursor create", false);
			continue;
		}

		U64 it = 0;
		Error err = Error_none();

		limitOk = limitOk && StreamCursor_appendSizeType(&cursor, &it, leValues[w][1], type_, &alloc, &err) &&
			it == width;

		patternOk = patternOk && StreamCursor_appendSizeType(&cursor, &it, leValues[w][2], type_, &alloc, &err) &&
			it == 2 * width;

		//Limit+1: the next append runs past the fixed stream end and must refuse, leaving *it alone; the refusal
		// is out of bounds at paramId 3 (StreamCursor_write).
		U64 itBefore = it;
		err = Error_none();

		pastEndOk = pastEndOk && !StreamCursor_appendSizeType(&cursor, &it, leValues[w][2], type_, &alloc, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramId == 3 && !err.errorSubId && it == itBefore;

		//The same past-end refusal with a NULL Error must still return false and leave *it alone
		pastEndOk = pastEndOk && !StreamCursor_appendSizeType(&cursor, &it, leValues[w][2], type_, &alloc, NULL) &&
			it == itBefore;

		StreamCursor_close(&cursor, &alloc);

		//Reading the backing buffer after the flush proves the stored bytes are the non-zero little endian limit
		// and pattern rows, independent of the reader
		const MemoryStream *ms = stream.data();
		Bool bytesOk = ms->parent.size >= 2 * width;

		for(U64 b = 0; bytesOk && b < width; ++b)
			if(ms->data.ptr[b] != leBytes[w][1][b])
				bytesOk = false;

		for(U64 b = 0; bytesOk && b < width; ++b)
			if(ms->data.ptr[width + b] != leBytes[w][2][b])
				bytesOk = false;

		storedOk = storedOk && bytesOk;

		//A second fixed stream proves a success append driven with a NULL Error still stores the non-zero pattern
		// bytes, so the NULL-e_rr success path is checked against the bytes and not just the return value
		MemoryStreamRef *raw2 = nullptr;
		StreamCursor cursor2 = { 0 };

		if(!MemoryStream_create(width, EMemoryStreamFlags_IsWritable, &type, &raw2, &test->err)) {
			Test_assert(test, "append null e_rr stream create", false);
			continue;
		}

		const auto stream2 = oxc::RefPtr<MemoryStream>::adopt(raw2);

		if(!StreamCursor_create(stream2.handle(), 0, true, &alloc, &cursor2, &test->err)) {
			Test_assert(test, "append null e_rr cursor create", false);
			continue;
		}

		U64 itNull = 0;

		nullErrOk = nullErrOk && StreamCursor_appendSizeType(&cursor2, &itNull, leValues[w][2], type_, &alloc, NULL) &&
			itNull == width;

		StreamCursor_close(&cursor2, &alloc);

		const MemoryStream *ms2 = stream2.data();
		Bool bytesOk2 = ms2->parent.size >= width;

		for(U64 b = 0; bytesOk2 && b < width; ++b)
			if(ms2->data.ptr[b] != leBytes[w][2][b])
				bytesOk2 = false;

		nullErrOk = nullErrOk && bytesOk2;
	}

	Test_assert(test, "cursor append limit row all widths", limitOk);
	Test_assert(test, "cursor append pattern row all widths", patternOk);
	Test_assert(test, "cursor append past end all widths", pastEndOk);
	Test_assert(test, "append stored little endian all widths", storedOk);
	Test_assert(test, "cursor append null e_rr all widths", nullErrOk);
}

//The guard rows drive every checked pointer of the three size type functions with NULL and pass the
// invalid enum; each row names its width in a column.
enum EGuardFn {
	EGuardFn_BufferConsume,
	EGuardFn_CursorConsume,
	EGuardFn_CursorAppend
};

enum EGuardRow {
	EGuardRow_InvalidEnum,        //Refuses the invalid enum; pins only where the review does not question it
	EGuardRow_InvalidEnumNull,    //The same refusal with a NULL Error
	EGuardRow_NullFirst,          //NULL first checked argument; pins kind, paramId and the untouched state
	EGuardRow_NullSecond,         //NULL second checked argument; pins kind, paramId and the untouched state
	EGuardRow_NullThird,          //NULL third checked argument, cursor consume only; pins kind, paramId and state
	EGuardRow_NullErrSuccess      //A valid call driven with a NULL Error must still succeed
};

struct GuardRow {
	const C8 *name;        //Row label, shown when the row fails
	EGuardFn fn;           //Which function the row drives
	U64 w;                 //Width column: index into SIZE_BYTE_TYPE, the type the row passes
	EGuardRow row;         //Which argument is NULL, the invalid enum, or the success row
	EGenericError kind;    //Expected refusal kind for the NULL rows
	U32 paramId;           //Expected paramId for the NULL rows
};

static const GuardRow guardRows[] = {

	//Buffer_consumeSizeType: NULL buf, NULL result, the invalid enum with and without an Error, and the
	// NULL Error success. The invalid enum row asserts only the failure (the *result zeroing is open).
	{ "buffer consume null buf", EGuardFn_BufferConsume, 0, EGuardRow_NullFirst, EGenericError_NullPointer, 0 },
	{ "buffer consume null result", EGuardFn_BufferConsume, 2, EGuardRow_NullSecond, EGenericError_NullPointer, 2 },
	{ "buffer consume invalid enum", EGuardFn_BufferConsume, 3, EGuardRow_InvalidEnum, EGenericError_None, 0 },
	{ "buffer consume invalid enum null e_rr", EGuardFn_BufferConsume, 1, EGuardRow_InvalidEnumNull,
		EGenericError_None, 0
	},
	{ "buffer consume null e_rr success", EGuardFn_BufferConsume, 2, EGuardRow_NullErrSuccess,
		EGenericError_None, 0
	},

	//StreamCursor_consumeSizeType: NULL cursor, NULL it, NULL result, the invalid enum with and without an
	// Error. The invalid enum row with a NULL Error asserts only the failure (the *result leaving is open).
	{ "cursor consume null cursor", EGuardFn_CursorConsume, 2, EGuardRow_NullFirst, EGenericError_NullPointer, 0 },
	{ "cursor consume null it", EGuardFn_CursorConsume, 3, EGuardRow_NullSecond, EGenericError_NullPointer, 1 },
	{ "cursor consume null result", EGuardFn_CursorConsume, 1, EGuardRow_NullThird, EGenericError_NullPointer, 3 },
	{ "cursor consume invalid enum", EGuardFn_CursorConsume, 0, EGuardRow_InvalidEnum,
		EGenericError_InvalidEnum, 2
	},
	{ "cursor consume invalid enum null e_rr", EGuardFn_CursorConsume, 3, EGuardRow_InvalidEnumNull,
		EGenericError_None, 0
	},

	//StreamCursor_appendSizeType: NULL cursor, NULL it, the invalid enum with and without an Error. The rows
	// drive a writable stream, as the original rows did, so a refusal comes from the guard and not the stream.
	{ "cursor append null cursor", EGuardFn_CursorAppend, 1, EGuardRow_NullFirst, EGenericError_NullPointer, 0 },
	{ "cursor append null it", EGuardFn_CursorAppend, 2, EGuardRow_NullSecond, EGenericError_NullPointer, 1 },
	{ "cursor append invalid enum", EGuardFn_CursorAppend, 3, EGuardRow_InvalidEnum,
		EGenericError_InvalidEnum, 3
	},
	{ "cursor append invalid enum null e_rr", EGuardFn_CursorAppend, 0, EGuardRow_InvalidEnumNull,
		EGenericError_None, 0
	},
};

//Runs one guard row and returns whether it passed. The cursor rows need a live stream and cursor, which
// are created and released here so every row is independent; the buffer rows need only a stack buffer.
static Bool Test_oixxGuardRun(Test *test, const GuardRow *row, const RefPtrType *type, const Allocator *alloc) {

	const U64 width = SIZE_BYTE_TYPE[row->w];
	Bool ok = false;

	switch(row->fn) {

	case EGuardFn_BufferConsume: {

		U8 data[8] = { 0 };

		for(U64 b = 0; b < width; ++b)
			data[b] = leBytes[row->w][2][b];

		Buffer buf = Buffer_createRef(data, width);
		U64 result = 0xDEADBEEF;
		Error err = Error_none();

		if(row->row == EGuardRow_NullFirst) {
			ok = !Buffer_consumeSizeType(NULL, (EXXDataSizeType) row->w, &result, &err) &&
				result == 0xDEADBEEF && err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_NullSecond) {
			ok = !Buffer_consumeSizeType(&buf, (EXXDataSizeType) row->w, NULL, &err) &&
				Buffer_length(buf) == width && err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_InvalidEnum) {
			ok = !Buffer_consumeSizeType(&buf, EXXDataSizeType_Count, &result, &err);
		}
		else if(row->row == EGuardRow_InvalidEnumNull) {
			ok = !Buffer_consumeSizeType(&buf, EXXDataSizeType_Count, &result, NULL) &&
				Buffer_length(buf) == width;
		}
		else {
			ok = Buffer_consumeSizeType(&buf, (EXXDataSizeType) row->w, &result, NULL) &&
				result == leValues[row->w][2];
		}

		break;
	}

	case EGuardFn_CursorConsume: {

		U8 data[8] = { 0 };

		for(U64 b = 0; b < width; ++b)
			data[b] = leBytes[row->w][2][b];

		StreamCursor cursor = { 0 };

		if(!Test_oixxReadCursor(test, data, width, type, alloc, &cursor))
			return false;

		U64 it = 0xDEADBEEF;
		U64 result = 0xDEADBEEF;
		Error err = Error_none();

		if(row->row == EGuardRow_NullFirst) {
			ok = !StreamCursor_consumeSizeType(NULL, &it, (EXXDataSizeType) row->w, &result, alloc, &err) &&
				it == 0xDEADBEEF && err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_NullSecond) {
			ok = !StreamCursor_consumeSizeType(&cursor, NULL, (EXXDataSizeType) row->w, &result, alloc, &err) &&
				err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_NullThird) {
			ok = !StreamCursor_consumeSizeType(&cursor, &it, (EXXDataSizeType) row->w, NULL, alloc, &err) &&
				it == 0xDEADBEEF && err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_InvalidEnum) {
			ok = !StreamCursor_consumeSizeType(&cursor, &it, EXXDataSizeType_Count, &result, alloc, &err) &&
				it == 0xDEADBEEF && err.genericError == EGenericError_InvalidEnum && err.paramId == 2;
		}
		else {
			ok = !StreamCursor_consumeSizeType(&cursor, &it, EXXDataSizeType_Count, &result, alloc, NULL);
		}

		StreamCursor_close(&cursor, alloc);
		break;
	}

	case EGuardFn_CursorAppend: {

		//A writable stream: the guard rows must refuse on the guard, not on the stream's writability
		MemoryStreamRef *raw = nullptr;
		StreamCursor cursor = { 0 };

		if(!MemoryStream_create(width, EMemoryStreamFlags_IsWritable, type, &raw, &test->err)) {
			Test_assert(test, "guard append stream create", false);
			return false;
		}

		const auto stream = oxc::RefPtr<MemoryStream>::adopt(raw);

		if(!StreamCursor_create(stream.handle(), 0, true, alloc, &cursor, &test->err)) {
			Test_assert(test, "guard append cursor create", false);
			return false;
		}

		U64 it = 0xDEADBEEF;
		Error err = Error_none();

		if(row->row == EGuardRow_NullFirst) {
			ok = !StreamCursor_appendSizeType(NULL, &it, 1, (EXXDataSizeType) row->w, alloc, &err) &&
				it == 0xDEADBEEF && err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_NullSecond) {
			ok = !StreamCursor_appendSizeType(&cursor, NULL, 1, (EXXDataSizeType) row->w, alloc, &err) &&
				err.genericError == row->kind && err.paramId == row->paramId;
		}
		else if(row->row == EGuardRow_InvalidEnum) {
			ok = !StreamCursor_appendSizeType(&cursor, &it, 1, EXXDataSizeType_Count, alloc, &err) &&
				it == 0xDEADBEEF && err.genericError == EGenericError_InvalidEnum && err.paramId == 3;
		}
		else {
			ok = !StreamCursor_appendSizeType(&cursor, &it, 1, EXXDataSizeType_Count, alloc, NULL) &&
				it == 0xDEADBEEF;
		}

		StreamCursor_close(&cursor, alloc);
		break;
	}
	}

	return ok;
}

static void Test_oixxGuards(Test *test) {

	Test_setModule(test, "oiXX guard rows");

	const Allocator alloc = BasicAllocator_instance;
	const RefPtrType type = MemoryStream_makeType(&alloc);

	for(U64 i = 0; i < sizeof(guardRows) / sizeof(guardRows[0]); ++i)
		Test_assert(test, guardRows[i].name, Test_oixxGuardRun(test, &guardRows[i], &type, &alloc));
}

static void Test_oixxAllocFail(Test *test) {

	Test_setModule(test, "oiXX allocation failure");

	//The size type functions allocate nothing themselves; the allocation in their call path is the cursor cache.
	//Drive it with a failing allocator rather than assuming, and confirm the refusal is reported, not swallowed.
	const Allocator alloc = BasicAllocator_instance;
	const Allocator failAlloc = { .ptr = NULL, .alloc = oixxFailAlloc, .free = oixxFailFree };
	const RefPtrType type = MemoryStream_makeType(&alloc);

	MemoryStreamRef *raw = nullptr;
	StreamCursor cursor = { 0 };
	Error err = Error_none();

	if(!MemoryStream_create(64, EMemoryStreamFlags_IsWritable, &type, &raw, &err)) {
		Test_assert(test, "oom setup stream", false);
		return;
	}

	const auto stream = oxc::RefPtr<MemoryStream>::adopt(raw);
	err = Error_none();
	const Bool created = StreamCursor_create(stream.handle(), 0, false, &failAlloc, &cursor, &err);

	Test_assert(test, "cursor create fails under OOM",
		!created && err.genericError == EGenericError_OutOfMemory && !err.paramId && !err.errorSubId
	);

	if(created)
		StreamCursor_close(&cursor, &failAlloc);
}

} // namespace

extern "C" void Test_oiXXSizeType(Test *test) {

	Test_oixxRequiredType(test);
	Test_oixxBufferConsume(test);
	Test_oixxForceRW(test);
	Test_oixxStreamCursorConsume(test);
	Test_oixxStreamCursorAppend(test);
	Test_oixxGuards(test);
	Test_oixxAllocFail(test);

	//Every stream, cursor and exact-size buffer above came from BasicAllocator, so the shared tracked
	// counters must be back at zero once the suite is done
	BasicAllocator_checkLeakedMem(test);

	Test_setModule(test, NULL);
}
