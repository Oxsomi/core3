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

//formats/oiDL/test/test_oiDL_shared.h

#pragma once
#include "types/test/test.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct DLFile DLFile;
typedef struct RefPtrType RefPtrType;

void Test_DLCreateFree(Test *t);
void Test_DLAddEntries(Test *t);
void Test_DLCopy(Test *t);
void Test_DLReserve(Test *t);
void Test_DLSet(Test *t);
void Test_DLInsertEntries(Test *t);
void Test_DLRemoveEntries(Test *t);
void Test_DLLoadedAt(Test *t);
void Test_DLCreateFromList(Test *t);
void Test_DLRoundtripPlain(Test *t);
void Test_DLRoundtripEncrypted(Test *t);
void Test_DLCombine(Test *t);
void Test_DLCombineSettings(Test *t);
void Test_DLFindLoadedString(Test *t);
void Test_DLStreams(Test *t);
void Test_DLStress(Test *t);
void Test_DLWriteSizeConsistency(Test *t);
void Test_DLWriteSizeConsistencyEncrypted(Test *t);
void Test_DLReview(Test *t);
void Test_DLStringNames(Test *t);
void Test_DLValidateNames(Test *t);

//Writes the file to a memory stream and reads it back

Bool DLFile_testRoundtrip(
	const DLFile *dlFile,
	Bool isSubFile,
	const U32 encryptionKey[8],
	const RefPtrType *encStreamType,
	const RefPtrType *memoryStreamType,
	Test *t,
	DLFile *out
);

#ifdef __cplusplus
	}
#endif
