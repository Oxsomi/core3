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

//formats/oiDL/test/test_oiDL_combine_settings.cpp
//Encrypted string oiDLs combine when their keys match; a different key still refuses

#include "types/container/memory_stream.hpp"
#include <stddef.h>

namespace oxc { namespace c {
	#include "formats/oiDL/dl_file.h"
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiDL/dl_load.h"
	#include "types/container/encryption_stream.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

const U32 kCombineKeySame[8] = {
	0x01234567, 0x89ABCDEF, 0xFEDCBA98, 0x76543210,
	0x11223344, 0x55667788, 0x99AABBCC, 0xDDEEFF00
};

const U32 kCombineKeyOther[8] = { 0xCAFEBABE, 0xDEAD1234, 0, 0, 0, 0, 0, 0 };

const C8 *kCombineWordsA[] = { "hello", "world" };
const C8 *kCombineWordsB[] = { "foo", "bar", "baz" };

//Writes a string oiDL to a stream and reads it back with the same key.
//The stream stays alive for the caller; the file written from is freed here.

static Bool Test_dlWriteReadBack(
	Test *t,
	const DLSettings settings,
	const U32 *key,
	const RefPtrType *memType,
	const RefPtrType *encType,
	const C8 *const *words,
	U64 count,
	StreamRef **stream,
	DLFile *out
) {

	*stream = NULL;

	DLFile f = { 0 };

	if(!Test_assert(t, "readback: create", DLFile_create(&settings, 0, t->alloc, &f, &t->err)))
		return false;

	for(U64 i = 0; i < count; ++i) {

		CharString str = CharString_createNull();

		if(!Test_assert(t, "readback: string copy", CharString_createCopy(
			CharString_createRefCStrConst(words[i]), t->alloc, &str, &t->err
		))) {
			CharString_free(&str, t->alloc);
			DLFile_free(&f, t->alloc);
			return false;
		}

		if(!Test_assert(t, "readback: string add", DLFile_addEntryString(&f, &str, t->alloc, &t->err))) {
			CharString_free(&str, t->alloc);
			DLFile_free(&f, t->alloc);
			return false;
		}

		CharString_free(&str, t->alloc);
	}

	if(!Test_assert(t, "readback: stream", MemoryStream_create(
		0, EMemoryStreamFlags_WriteResize, memType, stream, &t->err
	))) {
		DLFile_free(&f, t->alloc);
		return false;
	}

	U64 off = 0;

	if(!Test_assert(t, "readback: write", DLFile_write(
		&f, t->alloc, *stream, encType, I32x4_zero(), &off, &t->err
	))) {
		RefPtr_dec(stream);
		DLFile_free(&f, t->alloc);
		return false;
	}

	DLFile_free(&f, t->alloc);

	U64 readOff = 0;

	return Test_assert(t, "readback: read", DLFile_read(
		*stream, &readOff, key, I32x4_zero(), false, false, t->alloc, encType, out, &t->err
	));
}

extern "C" void Test_DLCombineSettings(Test *t) {

	Test_setModule(t, "DLFile_combine settings compare");

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	const RefPtrType encType = EncryptionStream_makeType(t->alloc);

	DLSettings sStr = {};

	sStr.compressionType = EXXCompressionType_None;
	sStr.encryptionType  = EXXEncryptionType_AES256GCM;
	sStr.dataType        = EDLDataType_String;

	Buffer_memcpy(
		Buffer_createRef(sStr.encryptionKey, sizeof(sStr.encryptionKey)),
		Buffer_createRefConst(kCombineKeySame, sizeof(kCombineKeySame))
	);

	DLSettings sStrOther = sStr;

	Buffer_memcpy(
		Buffer_createRef(sStrOther.encryptionKey, sizeof(sStrOther.encryptionKey)),
		Buffer_createRefConst(kCombineKeyOther, sizeof(kCombineKeyOther))
	);

	StreamRef *streamA = NULL;
	StreamRef *streamB = NULL;
	StreamRef *streamC = NULL;
	DLFile ra = { 0 }, rb = { 0 }, rc = { 0 }, combined = { 0 };
	Error refuse = Error_none();
	Bool contentOk = false;

	if(!Test_assert(t, "readback file a", Test_dlWriteReadBack(
		t, sStr, kCombineKeySame, &memType, &encType, kCombineWordsA, 2, &streamA, &ra
	)))
		goto clean;

	if(!Test_assert(t, "readback file b", Test_dlWriteReadBack(
		t, sStr, kCombineKeySame, &memType, &encType, kCombineWordsB, 3, &streamB, &rb
	)))
		goto clean;

	Test_assert(t, "same key files differ only in iv",
		Buffer_eq(
			Buffer_createRefConst(&ra.settings, offsetof(DLSettings, iv)),
			Buffer_createRefConst(&rb.settings, offsetof(DLSettings, iv))
		) &&
		Buffer_neq(
			Buffer_createRefConst(ra.settings.iv, sizeof(ra.settings.iv)),
			Buffer_createRefConst(rb.settings.iv, sizeof(rb.settings.iv))
		)
	);

	Test_assert(t, "same key combine ok", DLFile_combine(&ra, &rb, t->alloc, &combined, &t->err));
	Test_assert(t, "combined holds both entry lists", DLFile_entryCount(&combined) == 5);

	contentOk = DLFile_entryCount(&combined) == 5;

	for(U64 i = 0; i < 5 && contentOk; ++i) {

		CharString out = CharString_createNull();
		CharString exp = CharString_createRefCStrConst(i < 2 ? kCombineWordsA[i] : kCombineWordsB[i - 2]);

		contentOk = DLFile_loadedStringAtConst(&combined, i, &out, &t->err) &&
			CharString_equalsStringSensitive(&out, &exp);
	}

	Test_assert(t, "combined content correct", contentOk);

	if(!Test_assert(t, "readback file c", Test_dlWriteReadBack(
		t, sStrOther, kCombineKeyOther, &memType, &encType, kCombineWordsB, 3, &streamC, &rc
	)))
		goto clean;

	Test_assert(t, "other key combine refused", !DLFile_combine(&ra, &rc, t->alloc, &combined, &refuse) &&
		refuse.genericError == EGenericError_InvalidParameter && refuse.paramId == 1 && refuse.errorSubId == 0
	);

clean:
	DLFile_free(&combined, t->alloc);
	DLFile_free(&ra, t->alloc);
	DLFile_free(&rb, t->alloc);
	DLFile_free(&rc, t->alloc);
	RefPtr_dec(&streamA);
	RefPtr_dec(&streamB);
	RefPtr_dec(&streamC);
}
