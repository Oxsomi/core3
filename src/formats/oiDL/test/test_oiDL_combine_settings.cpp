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

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "test_oiDL_shared.h"
	#include "formats/oiDL/dl_file.h"
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiDL/dl_load.h"
	#include "types/container/encryption_stream.h"
	#include "types/base/string_read_helper.h"
}}

using namespace oxc::c;

//An encrypted file with one string, written and read back

static Bool createEncrypted(Test *t, const C8 *text, DLFile *result) {

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	const RefPtrType encType = EncryptionStream_makeType(t->alloc);

	DLSettings settings{};
	settings.encryptionType = EXXEncryptionType_AES256GCM;
	settings.dataType = EDLDataType_String;
	settings.encryptionKey[0] = 1;

	DLFile file{};
	CharString copy = CharString_createNull();

	const Bool created =
		DLFile_create(&settings, 0, t->alloc, &file, &t->err) &&
		CharString_createCopy(CharString_createRefCStrConst(text), t->alloc, &copy, &t->err) &&
		DLFile_addEntryString(&file, &copy, t->alloc, &t->err) &&
		DLFile_testRoundtrip(&file, false, settings.encryptionKey, &encType, &memType, t, result);

	CharString_free(&copy, t->alloc);
	DLFile_free(&file, t->alloc);
	return created;
}

extern "C" void Test_DLCombineSettings(Test *t) {

	Test_setModule(t, "DLFile_combine settings compare");

	DLFile a{}, b{}, combined{};

	const Bool createdA = createEncrypted(t, "hello", &a);
	const Bool createdB = createEncrypted(t, "world", &b);
	Test_assert(t, "create", createdA && createdB);

	const Bool sameKey = DLFile_combine(&a, &b, t->alloc, &combined, &t->err);

	if(Test_assert(t, "sameKey", sameKey) && Test_assert(t, "entryCount", DLFile_entryCount(&combined) == 2)) {
		CharString second = CharString_createNull();
		const Bool loaded = DLFile_loadedStringAtConst(&combined, 1, &second, &t->err);
		Test_assert(t, "secondEntry", loaded && CharString_equalsCStringSensitive(&second, "world"));
	}

	DLFile_free(&combined, t->alloc);

	b.settings.encryptionKey[0] = 2;

	Error err = Error_none();
	const Bool otherKey = DLFile_combine(&a, &b, t->alloc, &combined, &err);
	Test_assert(t, "otherKey", !otherKey);
	Test_assert(t, "otherKeyError", err.genericError == EGenericError_InvalidParameter && err.paramId == 1);

	DLFile_free(&a, t->alloc);
	DLFile_free(&b, t->alloc);
}
