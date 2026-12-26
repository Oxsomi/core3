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

//formats/oiPL/test/test_oiPL_main.c

#include "types/test/test.h"
#include "types/container/test/basic_alloc.h"
#include "types/container/memory_stream.h"
#include "types/container/string.h"
#include "types/base/error.h"
#include "formats/oiPL/pl_file.h"
#include "types/container/test/failing_stream.h"

void Test_PLSamplerEnumValues(Test *t);
void Test_PLSamplerValidateValid(Test *t);
void Test_PLSamplerValidateRefusals(Test *t);
void Test_PLListFreeUnderlying(Test *t);

static Bool buildLayout(Test *t, PLFile *pl) {

	if(!Test_assert(t, "create", PLFile_create(EPLSettingsFlags_None, t->alloc, pl, &t->err)))
		return false;

	CharString name = CharString_createRefCStrConst("verts");
	U32 nameId = U32_MAX;

	if(!Test_assert(t, "addString", PLFile_addString(pl, &name, t->alloc, &nameId, &t->err)))
		return false;

	PLDescriptorBinding unbounded = (PLDescriptorBinding) {
		.registerType = EGfxRegisterType_Texture2D,
		.count = 0,
		.bindings = GfxBindings_dummy(),
		.visibility = 1,
		.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Supplied)
	};

	unbounded.bindings.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .space = 2, .binding = 0 };

	PLDescriptorBinding buffer = (PLDescriptorBinding) {
		.registerType = EGfxRegisterType_StructuredBuffer,
		.count = 1,
		.bindings = GfxBindings_dummy(),
		.visibility = 1,
		.name24_source8 = PLDescriptorBinding_pack(nameId, EPLSource_Derived)
	};

	buffer.bindings.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .space = 1, .binding = 3 };
	buffer.strideOrLength = 16;

	PLDescriptorBinding baked = (PLDescriptorBinding) {
		.registerType = EGfxRegisterType_Sampler,
		.count = 1,
		.bindings = GfxBindings_dummy(),
		.visibility = 1,
		.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Supplied)
	};

	baked.bindings.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .space = 0, .binding = 2 };
	baked.samplerId = 1;               //1 + sampler pool index 0

	const PLSamplerInfo sampler = (PLSamplerInfo) { .filter = ESamplerFilterMode_Linear, .aniso = 8 };

	pl->pushConstant = (PLDescriptorBinding) {
		.registerType = EGfxRegisterType_PushConstants,
		.count = 1,
		.bindings = GfxBindings_dummy(),
		.visibility = 1,
		.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Derived)
	};

	pl->pushConstant.strideOrLength = 32;
	pl->hasPushConstant = true;

	return
		Test_assert(t, "push0", ListPLDescriptorBinding_pushBack(&pl->bindings, unbounded, t->alloc, &t->err)) &&
		Test_assert(t, "push1", ListPLDescriptorBinding_pushBack(&pl->bindings, buffer, t->alloc, &t->err)) &&
		Test_assert(t, "push2", ListPLDescriptorBinding_pushBack(&pl->bindings, baked, t->alloc, &t->err)) &&
		Test_assert(t, "pushSampler", ListPLSamplerInfo_pushBack(&pl->samplers, sampler, t->alloc, &t->err));
}

//A parent format reserves through the NULL stream form, so it has to agree with the streamed write
//from any starting offset, including the unaligned one an embedded layout gets.

static void Test_PLSizeOnlyParity(Test *t) {

	Test_setModule(t, "PLFile: a NULL stream reserves exactly what a streamed write commits");

	PLFile pl = (PLFile) { 0 };
	StreamRef *stream = NULL;
	const RefPtrType msType = MemoryStream_makeType(t->alloc);

	if(!buildLayout(t, &pl))
		goto clean;

	if(!Test_assert(t, "finalize", PLFile_finalize(&pl, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "createStream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		goto clean;

	U64 off = 0;

	if(!Test_assert(t, "firstWrite", PLFile_write(&pl, t->alloc, stream, &off, &t->err)))
		goto clean;

	const U64 mid = off;
	U64 sizeOnly = mid;

	Test_assert(t, "sizeOnly", PLFile_write(&pl, t->alloc, NULL, &sizeOnly, &t->err));
	Test_assert(t, "secondWrite", PLFile_write(&pl, t->alloc, stream, &off, &t->err));
	Test_assert(t, "parity", sizeOnly == off);

clean:
	RefPtr_dec(&stream);
	PLFile_free(&pl, t->alloc);
}

static void Test_PLRoundTrip(Test *t) {

	Test_setModule(t, "PLFile: round trip keeps rows, samplers, push constant and hash");

	PLFile pl = (PLFile) { 0 };

	if(!buildLayout(t, &pl))
		goto clean;

	Test_assert(t, "finalize", PLFile_finalize(&pl, t->alloc, &t->err));

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	StreamRef *stream = NULL;

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		goto clean;

	U64 off = 0;

	if (Test_assert(t, "write", PLFile_write(&pl, t->alloc, stream, &off, &t->err))) {

		PLFile reread = (PLFile) { 0 };
		U64 readOff = 0;

		if (Test_assert(t, "read", PLFile_read(stream, &readOff, false, t->alloc, &reread, &t->err))) {

			Test_assert(t, "rows", reread.bindings.length == 3);
			Test_assert(t, "unboundedSurvives", reread.bindings.ptr[0].count == 0);
			Test_assert(t, "sourceSurvives", PLDescriptorBinding_source(reread.bindings.ptr[1]) == EPLSource_Derived);
			Test_assert(t, "samplerSurvives", reread.samplers.length == 1 && reread.samplers.ptr[0].aniso == 8);
			Test_assert(t, "pcSurvives", reread.hasPushConstant && reread.pushConstant.strideOrLength == 32);
			Test_assert(t, "nameSurvives", reread.names.entryStrings.length == 1);
			Test_assert(t, "hashMatches", reread.hash == pl.hash);
		}

		//A file that was only created already owns memory

		PLFile created = (PLFile) { 0 };
		U64 createdOff = 0;

		if(Test_assert(t, "create output", PLFile_create(EPLSettingsFlags_None, t->alloc, &created, &t->err))) {
			Test_assert(t, "read into a created file", !PLFile_read(stream, &createdOff, false, t->alloc, &created, NULL));
			PLFile_free(&created, t->alloc);
		}

		PLFile_free(&reread, t->alloc);
	}

	RefPtr_dec(&stream);

clean:
	PLFile_free(&pl, t->alloc);
}

static void Test_PLCopy(Test *t) {

	Test_setModule(t, "PLFile: a copy is deep and hashes the same");

	PLFile pl = (PLFile) { 0 };
	PLFile copy = (PLFile) { 0 };

	if(!buildLayout(t, &pl))
		goto clean;

	Test_assert(t, "finalize", PLFile_finalize(&pl, t->alloc, &t->err));

	if (Test_assert(t, "copy", PLFile_copy(&pl, t->alloc, &copy, &t->err))) {

		Test_assert(t, "copyRows", copy.bindings.length == pl.bindings.length);
		Test_assert(t, "copyNames", copy.names.entryStrings.length == 1);
		Test_assert(t, "copyOwnsStrings", copy.names.entryStrings.ptr[0].ptr != pl.names.entryStrings.ptr[0].ptr);

		Test_assert(t, "refinalize", PLFile_finalize(&copy, t->alloc, &t->err));
		Test_assert(t, "copyHash", copy.hash == pl.hash);
	}

clean:
	PLFile_free(&copy, t->alloc);
	PLFile_free(&pl, t->alloc);
}

static Bool tamper(Test *t, const C8 *label, StreamRef *stream, U64 offset, U8 value) {

	MemoryStream *ms = RefPtr_data(stream, MemoryStream);

	if(offset >= ms->parent.size)
		return Test_assert(t, label, false);

	const U8 previous = ms->data.ptr[offset];
	ms->data.ptrNonConst[offset] = value;

	PLFile bad = (PLFile) { 0 };
	U64 readOff = 0;
	const Bool refused = !PLFile_read(stream, &readOff, false, t->alloc, &bad, NULL);

	PLFile_free(&bad, t->alloc);
	ms->data.ptrNonConst[offset] = previous;
	return Test_assert(t, label, refused);
}

static void Test_PLTamper(Test *t) {

	Test_setModule(t, "PLFile: tampered records are refused on read");

	PLFile pl = (PLFile) { 0 };
	StreamRef *stream = NULL;

	if(!buildLayout(t, &pl))
		goto clean;

	const RefPtrType msType = MemoryStream_makeType(t->alloc);

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		goto clean;

	U64 off = 0;

	if(!Test_assert(t, "write", PLFile_write(&pl, t->alloc, stream, &off, &t->err)))
		goto clean;

	{
		PLFile good = (PLFile) { 0 };
		U64 readOff = 0;
		Test_assert(t, "readsUntouched", PLFile_read(stream, &readOff, false, t->alloc, &good, &t->err));
		PLFile_free(&good, t->alloc);
	}

	const U64 H = 4;                          //PLHeader after the magic
	const U64 B = H + 4;                      //bindings[] (PLHeader is 4 bytes)

	tamper(t, "badVersion", stream, H + 0, 9);
	tamper(t, "unsupportedFlags", stream, H + 1, 0xFF);
	tamper(t, "bindingCountPastData", stream, H + 2, 0xFF);

	//The baked sampler row is the third (B + 80); samplerId at row offset 28 references sampler 1 + index

	tamper(t, "samplerRefOutOfBounds", stream, B + 80 + 28, 9);

	//The buffer row's packed name (low 24 bits at row offset 32) points past the single pooled string

	tamper(t, "nameOutOfBounds", stream, B + 40 + 32, 5);

	//The buffer row's source (the packed field's high byte) exceeds EPLSource_Count

	tamper(t, "sourceInvalid", stream, B + 40 + 35, 9);

	//The sampler pool sits after the three rows and the push constant row (B + 160)

	tamper(t, "samplerFilterInvalid", stream, B + 160 + 0, 0xFF);
	tamper(t, "samplerBoolInvalid", stream, B + 160 + 7, 2);

clean:
	RefPtr_dec(&stream);
	PLFile_free(&pl, t->alloc);
}

static void Test_PLValidate(Test *t) {

	Test_setModule(t, "PLFile: validate names duplicate rows, bad strides and unbounded arrays");

	PLFile pl = (PLFile) { 0 };
	ListCharString issues = (ListCharString) { 0 };

	if(!buildLayout(t, &pl))
		goto clean;

	//The built layout is clean apart from its deliberate unbounded array

	if(!Test_assert(t, "validate", PLFile_validate(&pl, t->alloc, &issues, &t->err)))
		goto clean;

	Test_assert(t, "unboundedIssue", issues.length == 1);
	ListCharString_freeUnderlying(&issues, t->alloc);

	//A zero stride and a same namespace collision each add their own line

	pl.bindings.ptrNonConst[1].strideOrLength = 0;

	const PLDescriptorBinding duplicate = pl.bindings.ptr[1];

	if(!Test_assert(t, "pushDuplicate", ListPLDescriptorBinding_pushBack(&pl.bindings, duplicate, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "revalidate", PLFile_validate(&pl, t->alloc, &issues, &t->err)))
		goto clean;

	//Unbounded + two zero strides + the collision

	Test_assert(t, "namesEveryProblem", issues.length == 4);
	ListCharString_freeUnderlying(&issues, t->alloc);

	//A DXIL array occupies a register range, so an unbounded row reaches every register above it

	pl.bindings.ptrNonConst[0].bindings.arr[EGfxBinaryType_DXIL] = (GfxBinding) { .space = 0, .binding = 0 };
	pl.bindings.ptrNonConst[1].bindings.arr[EGfxBinaryType_DXIL] = (GfxBinding) { .space = 0, .binding = 5 };

	if(!Test_assert(t, "validateRanges", PLFile_validate(&pl, t->alloc, &issues, &t->err)))
		goto clean;

	Test_assert(t, "rangeCollision", issues.length == 5);

	//The write flag on a sampler is refused by the shared row rule, which the reader also runs

	pl.bindings.ptrNonConst[2].registerType |= EGfxRegisterType_IsWrite;

	Error writeErr = Error_none();
	Test_assert(t, "writeFlagRefused", !PLDescriptorBinding_validate(&pl.bindings.ptr[2], U64_MAX, U64_MAX, false, &writeErr) &&
		writeErr.genericError == EGenericError_InvalidState && writeErr.paramId == 0 && writeErr.errorSubId == 8
	);

	pl.bindings.ptrNonConst[2].registerType &= ~(U32) EGfxRegisterType_IsWrite;
	pl.bindings.ptrNonConst[2].bindings.arr[EGfxBinaryType_SPIRV].space = OXC3_RESERVED_SPACE;

	Error reservedErr = Error_none();
	Test_assert(t, "reservedRefused",
		!PLDescriptorBinding_validate(&pl.bindings.ptr[2], U64_MAX, U64_MAX, false, &reservedErr) &&
		reservedErr.genericError == EGenericError_InvalidState && reservedErr.paramId == 0 && reservedErr.errorSubId == 6
	);

	Test_assert(t, "reservedExempt", PLDescriptorBinding_validate(&pl.bindings.ptr[2], U64_MAX, U64_MAX, true, NULL));

	PLDescriptorBinding half = pl.bindings.ptr[1];
	half.strideOrLength = 16;
	half.bindings.arr[EGfxBinaryType_SPIRV].space = U32_MAX;
	Test_assert(t, "halfPairRefused", !PLDescriptorBinding_validate(&half, U64_MAX, U64_MAX, false, NULL));

	half.bindings = GfxBindings_dummy();
	Test_assert(t, "absentEverywhereRefused", !PLDescriptorBinding_validate(&half, U64_MAX, U64_MAX, false, NULL));
	Test_assert(t, "pcNeedsNoPair", PLDescriptorBinding_validate(&pl.pushConstant, U64_MAX, U64_MAX, false, NULL));

	PLDescriptorBinding flags = pl.bindings.ptr[1];
	flags.strideOrLength = 16;
	flags.registerType |= 0x80000000;
	Test_assert(t, "unknownBitsRefused", !PLDescriptorBinding_validate(&flags, U64_MAX, U64_MAX, false, NULL));

	//A SubpassInput visible to any stage other than the pixel is refused

	PLDescriptorBinding subpass = pl.bindings.ptr[1];
	subpass.registerType = EGfxRegisterType_SubpassInput;
	subpass.visibility = 1u << EGfxPipelineStage_Compute;

	Error subpassErr = Error_none();
	Test_assert(t, "subpassStageRefused", !PLDescriptorBinding_validate(&subpass, U64_MAX, U64_MAX, false, &subpassErr) &&
		subpassErr.genericError == EGenericError_InvalidState && subpassErr.paramId == 0 && subpassErr.errorSubId == 9
	);

	subpass.visibility = 1u << EGfxPipelineStage_Pixel;
	Test_assert(t, "subpassPixelAccepted", PLDescriptorBinding_validate(&subpass, U64_MAX, U64_MAX, false, NULL));

	flags.registerType = EGfxRegisterType_StructuredBuffer | EGfxRegisterType_IsArray;
	Test_assert(t, "textureFlagOnBufferRefused", !PLDescriptorBinding_validate(&flags, U64_MAX, U64_MAX, false, NULL));

	//Only the whole pair is the absence sentinel; a lone U32_MAX member is a real, if odd, location

	const GfxBinding halfPair = (GfxBinding) { .space = U32_MAX, .binding = 3 };
	const GfxBinding absent = (GfxBinding) { .space = U32_MAX, .binding = U32_MAX };

	Test_assert(
		t, "halfPairStillCollides",
		GfxBinding_overlaps(
			halfPair, EGfxRegisterType_Texture2D, 1, halfPair, EGfxRegisterType_Texture2D, 1, EGfxBinaryType_SPIRV
		)
	);

	Test_assert(
		t, "absentNeverCollides",
		!GfxBinding_overlaps(
			absent, EGfxRegisterType_Texture2D, 1, absent, EGfxRegisterType_Texture2D, 1, EGfxBinaryType_SPIRV
		)
	);

clean:
	ListCharString_freeUnderlying(&issues, t->alloc);
	PLFile_free(&pl, t->alloc);
}

//Padding is part of the record: a file whose padding differs from what the writer produces is not one it wrote

static void Test_PLPadding(Test *t) {

	Test_setModule(t, "PLFile: nonzero padding is refused on read");

	PLFile pl = (PLFile) { 0 };
	StreamRef *stream = NULL;

	if(!buildLayout(t, &pl))
		goto clean;

	const RefPtrType msType = MemoryStream_makeType(t->alloc);

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		goto clean;

	U64 off = 0;

	if(!Test_assert(t, "write", PLFile_write(&pl, t->alloc, stream, &off, &t->err)))
		goto clean;

	const U64 B = 4 + 4;

	tamper(t, "bindingPadding", stream, B + 40 + 36, 1);
	tamper(t, "pushConstantPadding", stream, B + 120 + 36, 1);
	tamper(t, "samplerPadding", stream, B + 160 + 14, 1);

clean:
	RefPtr_dec(&stream);
	PLFile_free(&pl, t->alloc);
}

//Rows that bind one register twice, or a push constant that isn't a push constant, are not a layout

static void Test_PLStructure(Test *t) {

	Test_setModule(t, "PLFile: overlapping rows and a bad push constant are refused on write and read");

	for(U8 pass = 0; pass < 2; ++pass) {

		PLFile pl = (PLFile) { 0 };
		StreamRef *stream = NULL;
		PLFile reread = (PLFile) { 0 };

		if(!buildLayout(t, &pl))
			goto next;

		if(pass == 0)
			Test_assert(t, "duplicateRow", ListPLDescriptorBinding_pushBack(
				&pl.bindings, pl.bindings.ptr[1], t->alloc, &t->err
			));

		else {
			pl.pushConstant.registerType = EGfxRegisterType_Texture2D;
			pl.pushConstant.bindings.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .space = 0, .binding = 0 };
		}

		const RefPtrType msType = MemoryStream_makeType(t->alloc);

		if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
			goto next;

		U64 off = 0, readOff = 0;
		Error structureErr = Error_none();

		Test_assert(
			t, "invalid structure refused by writer",
			!PLFile_write(&pl, t->alloc, stream, &off, &structureErr) &&
			structureErr.genericError == EGenericError_InvalidState && structureErr.errorSubId == (pass ? 1u : 0u)
		);

		Test_assert(t, "failure preserves offset", off == 0);
		Test_assert(t, "invalid structure refused in size mode", !PLFile_write(&pl, t->alloc, NULL, &off, NULL));
		Test_assert(t, "size failure preserves offset", off == 0);

		if (pass == 0)
			ListPLDescriptorBinding_popBack(&pl.bindings, NULL, NULL);

		else pl.pushConstant.registerType = EGfxRegisterType_PushConstants;

		off = 0;

		if(Test_assert(t, "write", PLFile_write(&pl, t->alloc, stream, &off, &t->err))) {

			MemoryStream *memory = RefPtr_data(stream, MemoryStream);
			const U64 base = sizeof(U32) + sizeof(PLHeader);
			const U64 target = base + (pass ? pl.bindings.length : 2) * sizeof(PLDescriptorBinding);
			PLDescriptorBinding invalid = pass ? pl.pushConstant : pl.bindings.ptr[1];

			if (pass)
				invalid.registerType = EGfxRegisterType_Texture2D;

			Buffer_memcpy(Buffer_createRef(memory->data.ptrNonConst + target, sizeof(invalid)),
				Buffer_createRefConst(&invalid, sizeof(invalid))
			);

			structureErr = Error_none();

			Test_assert(
				t, pass ? "pushConstantNotPush" : "overlap",
				!PLFile_read(stream, &readOff, false, t->alloc, &reread, &structureErr) &&
				structureErr.genericError == EGenericError_InvalidState && structureErr.errorSubId == (pass ? 1u : 0u)
			);
		}

	next:
		PLFile_free(&reread, t->alloc);
		RefPtr_dec(&stream);
		PLFile_free(&pl, t->alloc);
	}
}

//A write that fails anywhere has to fail the writer, the cursor's own flush included

static void Test_PLWriteFailures(Test *t) {

	Test_setModule(t, "PLFile write: every failing write is reported");

	PLFile pl = (PLFile) { 0 };

	if(!buildLayout(t, &pl))
		goto clean;

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	StreamRef *stream = NULL;
	U64 off = 0;

	Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err));
	FailingStream_arm(stream, 0);
	Test_assert(t, "counting write", PLFile_write(&pl, t->alloc, stream, &off, &t->err));

	const U64 writes = FailingStream_writes();

	RefPtr_dec(&stream);
	Test_assert(t, "the writer writes", writes > 0);

	for(U64 i = 1; i <= writes; ++i) {

		off = 0;
		Test_assert(t, "stream again", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err));
		FailingStream_arm(stream, i);

		const Bool ok = PLFile_write(&pl, t->alloc, stream, &off, NULL);

		Test_assert(t, "the write was reached", FailingStream_failed());
		Test_assert(t, "a failed write fails the writer", !ok);
		Test_assert(t, "a failed write leaves the offset", !off);
		RefPtr_dec(&stream);
	}

clean:
	PLFile_free(&pl, t->alloc);
}

//The refusal rows live in test_oiPL_binding_refusals.cpp

void Test_PLBindingRefusals(Test *t);

//The reader refuses longer names, so the writer has to as well

static void Test_PLWriteLongName(Test *t) {

	Test_setModule(t, "PLFile write: name length");

	for(U32 tooLong = 0; tooLong < 2; ++tooLong) {

		PLFile file = (PLFile) { 0 };
		CharString name = CharString_createNull();
		U32 id = 0;

		const Bool setup =
			PLFile_create(EPLSettingsFlags_None, t->alloc, &file, &t->err) &&
			CharString_create('a', DLFile_smallLen - 1 + tooLong, t->alloc, &name, &t->err) &&
			PLFile_addString(&file, &name, t->alloc, &id, &t->err);

		U64 off = 0;
		Test_assert(t, "setup", setup);
		Test_assert(
			t, tooLong ? "a name that's too long is refused" : "the longest name is written",
			setup && PLFile_write(&file, t->alloc, NULL, &off, NULL) == !tooLong
		);

		CharString_free(&name, t->alloc);
		PLFile_free(&file, t->alloc);
	}
}

OXC3_TEST_MAIN(formats_oiPL) {

	const Allocator alloc = BasicAllocator_instance;

	Test t = (Test) { 0 };
	t.alloc = &alloc;

	Test_PLRoundTrip(&t);
	Test_PLSizeOnlyParity(&t);
	Test_PLCopy(&t);
	Test_PLTamper(&t);
	Test_PLValidate(&t);
	Test_PLBindingRefusals(&t);
	Test_PLPadding(&t);
	Test_PLStructure(&t);
	Test_PLWriteFailures(&t);
	Test_PLSamplerEnumValues(&t);
	Test_PLSamplerValidateValid(&t);
	Test_PLSamplerValidateRefusals(&t);
	Test_PLListFreeUnderlying(&t);
	Test_PLWriteLongName(&t);

	BasicAllocator_checkLeakedMem(&t);
	return Test_end(&t);
}
