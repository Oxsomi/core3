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

//shader_compiler/test/test_shader_compiler_entries.cpp
//Include-cache refresh: a changed cached include is replaced in its own slot; later entries keep valid isPresent bits.

#include "test_shader_compiler_shared.h"

#include "platforms/platform.h"
#include "platforms/file.h"

#include "types/base/constants.h"
#include "types/base/error.h"
#include "types/base/string_read_helper.h"
#include "types/container/buffer.h"
#include "types/container/string.h"

#include "formats/gfx_util/gfx_util.h"
#include "shader_compiler/compiler.h"

//A is rewritten between the priming and the refresh compile; sizes measured externally (21 -> 48 bytes).
static const C8 *const entriesAFirst = "#define VALUE_A 1.0f\n";
static const C8 *const entriesASecond = "#define VALUE_A 2.0f\n#define VALUE_A_EXTRA 3.0f\n";
static const U64 entriesAFirstSize = 21;
static const U64 entriesASecondSize = 48;

//B has no pragma once and #errors when its body is expanded twice (154 bytes).
static const C8 *const entriesB =
	"#ifdef B_EXPANDED_TWICE\n#error B body expanded more than once\n#endif\n"
	"#define B_EXPANDED_TWICE 1\nfloat4 bodyB() { return float4(0.0f, 0.0f, 0.0f, 1.0f); }\n";
static const U64 entriesBSize = 154;

//C declares what every shader below calls (54 bytes).
static const C8 *const entriesC = "float3 uniqueC() { return float3(1.0f, 0.0f, 0.0f); }\n";
static const U64 entriesCSize = 54;

//Priming shader: includes A, B and C in that order and uses all three.
static const C8 *const entriesShaderFirst =
	"#include \"entries_includes/entries_a.hlsli\"\n"
	"#include \"entries_includes/entries_b.hlsli\"\n"
	"#include \"entries_includes/entries_c.hlsli\"\n"
	"RWByteAddressBuffer entriesOut;\n[numthreads(1, 1, 1)]\n"
	"void main() {\n\tentriesOut.Store(0, bodyB() + float4(uniqueC(), 1.0f) * VALUE_A);\n}\n";

//Refresh shader: B, A and C, each once, B's slot below A's; only the NEW A defines VALUE_A_EXTRA.
//DXC resolves a repeated include of one path itself, so the second B request comes from compile 3 below.
static const C8 *const entriesShaderRefresh =
	"#include \"entries_includes/entries_b.hlsli\"\n"
	"#include \"entries_includes/entries_a.hlsli\"\n"
	"#include \"entries_includes/entries_c.hlsli\"\n"
	"RWByteAddressBuffer entriesOut;\n[numthreads(1, 1, 1)]\n"
	"void main() {\n\tentriesOut.Store(0, bodyB() + float4(uniqueC(), 1.0f) * (VALUE_A + VALUE_A_EXTRA));\n}\n";

static const C8 *const entriesPathA = "entries_includes/entries_a.hlsli";
static const C8 *const entriesPathB = "entries_includes/entries_b.hlsli";
static const C8 *const entriesPathC = "entries_includes/entries_c.hlsli";
static const C8 *const entriesNameA = "entries_a.hlsli";
static const C8 *const entriesNameB = "entries_b.hlsli";
static const C8 *const entriesNameC = "entries_c.hlsli";

static Bool writeEntriesFixture(const C8 *path, const C8 *content, U64 len, Error *e_rr) {
	const CharString loc = CharString_createRefCStrConst(path);
	const Buffer buf = Buffer_createRefConst(content, len);
	return File_write(&buf, &loc, 0, len, 1 * SECOND, true, NULL, e_rr);
}

static Bool removeEntriesFixture(const C8 *path, Error *e_rr) {
	const CharString loc = CharString_createRefCStrConst(path);
	return File_remove(&loc, 1 * SECOND, Platform_instance->alloc, e_rr);
}

//Find a cached include by its file-name suffix; NULL when the entry is absent.
static const IncludeInfo *findEntriesInclude(const ListIncludeInfo *infos, const C8 *name) {
	const CharString nameStr = CharString_createRefCStrConst(name);

	for(U64 i = 0; i < infos->length; ++i)
		if(CharString_endsWithStringSensitive(&infos->ptr[i].file, &nameStr, 0))
			return infos->ptr + i;

	return NULL;
}

//One compile of `src` through `comp` with include info on; Compiler_compile frees `result` when it returns false.
static Bool compileEntriesShader(const Compiler *comp, const C8 *src, CompileResult *result, Error *e_rr) {
	SHBinaryIdentifier identifier{
		.entrypoint = CharString_createRefCStrConst("main"),
		.shaderVersion = OISH_SHADER_MODEL(6, 7),
		.stageType = EGfxPipelineStage_Compute
	};

	CompilerSettings settings{
		.string = CharString_createRefCStrConst(src),
		.path = CharString_createRefCStrConst("entries_main.hlsl"),
		.format = ECompilerFormat_HLSL,
		.outputType = EGfxBinaryType_SPIRV,
		.infoAboutIncludes = true
	};

	return Compiler_compile(comp, &settings, &identifier, Platform_instance->alloc, result, e_rr);
}

extern "C" void Test_shaderCompilerEntries(Test *t) {

	Test_setModule(t, "Compiler entries");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none(), *e_rr = &err;

	Compiler comp{};

	if(!Test_assert(t, "create compiler", Compiler_create(alloc, &comp, e_rr)))
		return;

	//--- Fixtures: A short, B and C ---

	if(!Test_assert(t, "write fixtures",
		writeEntriesFixture(entriesPathA, entriesAFirst, entriesAFirstSize, e_rr) &&
		writeEntriesFixture(entriesPathB, entriesB, entriesBSize, e_rr) &&
		writeEntriesFixture(entriesPathC, entriesC, entriesCSize, e_rr)
	)) {
		Compiler_free(&comp, alloc);
		return;
	}

	//--- Compile 1: prime the cache with A (short), B and C ---

	CompileResult result{};
	Bool ok = compileEntriesShader(&comp, entriesShaderFirst, &result, e_rr);

	Test_assert(t, "prime compile", ok && result.isSuccess);

	if(ok && result.isSuccess) {

		Test_assert(t, "prime include count", result.includeInfo.length == 3);

		const IncludeInfo *a = findEntriesInclude(&result.includeInfo, entriesNameA);
		const IncludeInfo *b = findEntriesInclude(&result.includeInfo, entriesNameB);
		const IncludeInfo *c = findEntriesInclude(&result.includeInfo, entriesNameC);

		Test_assert(t, "prime A cached short", a && a->fileSize == entriesAFirstSize);
		Test_assert(t, "prime B cached", b && b->fileSize == entriesBSize);
		Test_assert(t, "prime C cached", c && c->fileSize == entriesCSize);
		Test_assert(t, "prime each counted once", a && b && c && a->counter == 1 && b->counter == 1 && c->counter == 1);
	}

	if(ok)
		CompileResult_free(&result, alloc);

	result = CompileResult{};

	//--- Rewrite A to different content and length; the cache entry is stale ---

	if(!Test_assert(t, "rewrite A",
		writeEntriesFixture(entriesPathA, entriesASecond, entriesASecondSize, e_rr)
	)) {
		Compiler_free(&comp, alloc);
		return;
	}

	//--- Compile 2: B, A, C on the same compiler; only the NEW A defines VALUE_A_EXTRA ---

	ok = compileEntriesShader(&comp, entriesShaderRefresh, &result, e_rr);

	Test_assert(t, "refresh compile", ok && result.isSuccess);

	if(ok && result.isSuccess) {

		Test_assert(t, "refresh include count", result.includeInfo.length == 3);

		const IncludeInfo *a = findEntriesInclude(&result.includeInfo, entriesNameA);
		const IncludeInfo *b = findEntriesInclude(&result.includeInfo, entriesNameB);
		const IncludeInfo *c = findEntriesInclude(&result.includeInfo, entriesNameC);

		//The new A contents are in the cache record; VALUE_A_EXTRA compiling proves they reached DXC.
		Test_assert(t, "refresh A new contents", a && a->fileSize == entriesASecondSize);

		//C was served, not suppressed by a stale isPresent bit.
		Test_assert(t, "refresh C present", c && c->fileSize == entriesCSize && c->counter == 1);

		//B kept its own record and was counted once; its #error proves the body expanded once.
		Test_assert(t, "refresh B stable", b && b->fileSize == entriesBSize && b->counter == 1);
	}

	if(ok)
		CompileResult_free(&result, alloc);

	result = CompileResult{};

	//The uses of the old A don't count for the new one, B and C were used by both compiles

	ListIncludeInfo merged{};
	const Bool didMerge = Compiler_mergeIncludeInfo(&comp, alloc, &merged, e_rr);

	if(Test_assert(t, "refresh merge", didMerge)) {

		const IncludeInfo *a = findEntriesInclude(&merged, entriesNameA);
		const IncludeInfo *b = findEntriesInclude(&merged, entriesNameB);
		const IncludeInfo *c = findEntriesInclude(&merged, entriesNameC);

		Test_assert(t, "refresh merge A restarts", a && a->fileSize == entriesASecondSize && a->counter == 1);
		Test_assert(t, "refresh merge B continues", b && b->counter == 2);
		Test_assert(t, "refresh merge C continues", c && c->counter == 2);
	}

	ListIncludeInfo_freeUnderlying(&merged, alloc);

	//--- Compile 3: unchanged files again; the refreshed cache must serve cleanly ---

	ok = compileEntriesShader(&comp, entriesShaderRefresh, &result, e_rr);

	Test_assert(t, "follow-up compile", ok && result.isSuccess);

	if(ok && result.isSuccess) {

		Test_assert(t, "follow-up include count", result.includeInfo.length == 3);

		const IncludeInfo *a = findEntriesInclude(&result.includeInfo, entriesNameA);
		const IncludeInfo *b = findEntriesInclude(&result.includeInfo, entriesNameB);
		const IncludeInfo *c = findEntriesInclude(&result.includeInfo, entriesNameC);

		Test_assert(t, "follow-up A new contents", a && a->fileSize == entriesASecondSize);
		Test_assert(t, "follow-up C present", c && c->fileSize == entriesCSize && c->counter == 1);
		Test_assert(t, "follow-up B stable", b && b->fileSize == entriesBSize && b->counter == 1);
	}

	if(ok)
		CompileResult_free(&result, alloc);

	//--- Fixtures out ---

	Test_assert(t, "remove fixtures",
		removeEntriesFixture(entriesPathA, e_rr) &&
		removeEntriesFixture(entriesPathB, e_rr) &&
		removeEntriesFixture(entriesPathC, e_rr)
	);

	Compiler_free(&comp, alloc);
}
