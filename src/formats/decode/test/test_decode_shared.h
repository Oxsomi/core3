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

//formats/decode/test/test_decode_shared.h

#pragma once
#include "types/test/test.h"
#include "types/container/stream.h"

//C++ test TUs include this inside oxc::c, so the declarations need C linkage to match the C compiled
//definitions; without it the helpers below mangle as C++ and fail to link.

#ifdef __cplusplus
	extern "C" {
#endif

//Defined in the C++ TU test_decode_probe.cpp, with extern "C" so this C main resolves them.
void Test_DecodeProbeMagics(Test *t);
void Test_DecodeProbeId3(Test *t);
void Test_DecodeProbeStream(Test *t);
void Test_DecodeFormatTables(Test *t);

//Defined in the C++ TU test_decode_audio.cpp, with extern "C" so this C main resolves them.
void Test_DecodeFindBackend(Test *t);
void Test_DecodeWavFormats(Test *t);
void Test_DecodeWavReadSeek(Test *t);
void Test_DecodeWavOffsetAndErrors(Test *t);
void Test_DecodeWavCrafted(Test *t);
void Test_DecodeWavLargeRead(Test *t);
void Test_DecodeWavAllocFailures(Test *t);
void Test_DecodeWavAdversarial(Test *t);

//A read counter for the probe bound row (test_decode_counting_stream.c): the C++ test swaps a stream's
//read for TestDecode_countingRead, which counts every byte it serves and forwards to the base read the
//test saved in TestDecode_countedReadBase.

extern U64 TestDecode_countedBytes;
extern StreamFunc TestDecode_countedReadBase;

Bool TestDecode_countingRead(OxStream *stream, U64 offset, U64 length, Buffer buf, const Allocator *alloc, Error *e_rr);

#ifdef __cplusplus
	}
#endif
