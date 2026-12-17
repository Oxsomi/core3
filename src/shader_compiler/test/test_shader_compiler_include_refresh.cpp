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

//shader_compiler/test/test_shader_compiler_include_refresh.cpp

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

static Bool writeInclude(const C8 *path, const C8 *text, Error *e_rr) {
	const CharString file = CharString_createRefCStrConst(path);
	const Buffer data = CharString_bufferConst(CharString_createRefCStrConst(text));
	return File_write(&data, &file, 0, Buffer_length(data), 1 * SECOND, true, NULL, e_rr);
}

static Bool compileIncludes(const Compiler *compiler, const C8 *source, CompileResult *result, Error *e_rr) {

	const SHBinaryIdentifier identifier{
		.entrypoint = CharString_createRefCStrConst("main"),
		.shaderVersion = OISH_SHADER_MODEL(6, 7),
		.stageType = EGfxPipelineStage_Compute
	};

	const CompilerSettings settings{
		.string = CharString_createRefCStrConst(source),
		.path = CharString_createRefCStrConst("include_refresh.hlsl"),
		.format = ECompilerFormat_HLSL,
		.outputType = EGfxBinaryType_SPIRV,
		.infoAboutIncludes = true
	};

	return Compiler_compile(compiler, &settings, &identifier, Platform_instance->alloc, result, e_rr);
}

static U64 includeCounter(const ListIncludeInfo *includes, const C8 *path) {

	const CharString name = CharString_createRefCStrConst(path);

	for(U64 i = 0; i < includes->length; ++i)
		if(CharString_endsWithStringSensitive(&includes->ptr[i].file, &name, 0))
			return includes->ptr[i].counter;

	return 0;
}

//A changes between two compiles on the same compiler. The second one includes B before A, so a record that moved
// would mix them up.

extern "C" void Test_shaderCompilerIncludeRefresh(Test *t) {

	Test_setModule(t, "Compiler include refresh");

	static const C8 *const pathA = "include_refresh_a.hlsli";
	static const C8 *const pathB = "include_refresh_b.hlsli";
	static const C8 *const pathC = "include_refresh_c.hlsli";

	static const C8 *const first =
		"#include \"include_refresh_a.hlsli\"\n#include \"include_refresh_b.hlsli\"\n#include \"include_refresh_c.hlsli\"\n"
		"RWByteAddressBuffer output;\n[numthreads(1, 1, 1)] void main() { output.Store(0, VALUE_A + valueB() + valueC()); }\n";

	static const C8 *const second =
		"#include \"include_refresh_b.hlsli\"\n#include \"include_refresh_a.hlsli\"\n#include \"include_refresh_c.hlsli\"\n"
		"RWByteAddressBuffer output;\n[numthreads(1, 1, 1)] void main() { output.Store(0, NEW_A + valueB() + valueC()); }\n";

	const Allocator *alloc = Platform_instance->alloc;
	Error *e_rr = &t->err;

	Compiler compiler{};

	if(!Test_assert(t, "createCompiler", Compiler_create(alloc, &compiler, e_rr)))
		return;

	const Bool wroteA = writeInclude(pathA, "#define VALUE_A 1\n", e_rr);
	const Bool wroteB = writeInclude(pathB, "uint valueB() { return 2; }\n", e_rr);
	const Bool wroteC = writeInclude(pathC, "uint valueC() { return 3; }\n", e_rr);
	Test_assert(t, "writeIncludes", wroteA && wroteB && wroteC);

	CompileResult result{};
	const Bool compiledFirst = compileIncludes(&compiler, first, &result, e_rr);
	Test_assert(t, "firstCompile", compiledFirst && result.isSuccess);
	CompileResult_free(&result, alloc);

	const Bool changedA = writeInclude(pathA, "#define NEW_A 4\n#define UNUSED_A 5\n", e_rr);
	Test_assert(t, "changeInclude", changedA);

	result = CompileResult{};
	const Bool compiledSecond = compileIncludes(&compiler, second, &result, e_rr);
	Test_assert(t, "secondCompile", compiledSecond && result.isSuccess);
	Test_assert(t, "secondIncludeCount", result.includeInfo.length == 3);
	CompileResult_free(&result, alloc);

	//The changed file starts counting again, the others were used by both compiles

	ListIncludeInfo merged{};
	const Bool didMerge = Compiler_mergeIncludeInfo(&compiler, alloc, &merged, e_rr);
	Test_assert(t, "mergeIncludes", didMerge);
	Test_assert(t, "changedCounter", includeCounter(&merged, pathA) == 1);
	Test_assert(t, "unchangedCounterB", includeCounter(&merged, pathB) == 2);
	Test_assert(t, "unchangedCounterC", includeCounter(&merged, pathC) == 2);
	ListIncludeInfo_freeUnderlying(&merged, alloc);

	static const C8 *const paths[] = { pathA, pathB, pathC };

	for(const C8 *path : paths) {
		const CharString file = CharString_createRefCStrConst(path);
		Test_assert(t, "removeInclude", File_remove(&file, 1 * SECOND, alloc, e_rr));
	}

	Compiler_free(&compiler, alloc);
}
