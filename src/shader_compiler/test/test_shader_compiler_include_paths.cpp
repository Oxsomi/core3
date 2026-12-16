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

//shader_compiler/test/test_shader_compiler_include_paths.cpp
//Include rows for @ inside include paths: physical @ paths stay paths, only a final component starting with @ is built-in.
#include "types/container/string.h"
#include "types/container/log.h"
#include "types/base/c8.h"
#include "platforms/platform.h"
#include "shader_compiler/compiler.h"

extern "C" {
	#include "test_shader_compiler_shared.h"
}

//Parse src under path on comp; clean only when the compile succeeded, which here means every
// include they name loaded.
static Bool parseIncludesOk(const Compiler *comp, const C8 *src, const C8 *path, const Allocator *alloc) {

	Error err = Error_none();

	CompilerSettings settings = {
		.string = CharString_createRefCStrConst(src),
		.path = CharString_createRefCStrConst(path),
		.format = ECompilerFormat_HLSL,
		.outputType = EGfxBinaryType_SPIRV
	};

	CompileResult result = {};
	Bool ok = Compiler_parse(comp, &settings, alloc, &result, &err);
	Bool clean = ok && !err.genericError && result.isSuccess;

	if(!clean)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	CompileResult_free(&result, alloc);

	return clean;
}

//The three built-in rows share one body; F32 only exists when @types.hlsli loaded, so the row
// fails when the include does not reach the built-in table.
#define INCLUDE_PATH_TYPES_BODY \
	"RWByteAddressBuffer buf;\n" \
	"[[oxc::stage(\"compute\")]]\n" \
	"[numthreads(1, 1, 1)]\n" \
	"void main(uint id : SV_DispatchThreadID) { F32 v = (F32) id; buf.Store<uint>(id * 4, (uint) v); }\n"

extern "C" void Test_shaderCompilerIncludePaths(Test *t) {

	Test_setModule(t, "Compiler include paths");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none(), *e_rr = &err;
	Bool s_uccess = true;

	Compiler comp = {};
	Bool created = false;

	gotoIfError3(clean, Compiler_create(alloc, &comp, e_rr));
	created = true;

	static const C8 *const srcMarker =
		"#include \"" TEST_SHADER_ROOT "job@2/marker.hlsli\"\n"
		"#if TEST_AT2_MARKER != 42\n"
		"#error TEST_AT2_MARKER missing\n"
		"#endif\n"
		"RWByteAddressBuffer buf;\n"
		"[[oxc::stage(\"compute\")]]\n"
		"[numthreads(1, 1, 1)]\n"
		"void main(uint id : SV_DispatchThreadID) { buf.Store<uint>(id * 4, TEST_AT2_MARKER); }\n";

	static const C8 *const srcDirectory =
		"#include \"" TEST_SHADER_ROOT "@job/marker.hlsli\"\n"
		"#if TEST_AT_JOB != 25\n"
		"#error TEST_AT_JOB missing\n"
		"#endif\n"
		"RWByteAddressBuffer buf;\n"
		"[[oxc::stage(\"compute\")]]\n"
		"[numthreads(1, 1, 1)]\n"
		"void main(uint id : SV_DispatchThreadID) { buf.Store<uint>(id * 4, TEST_AT_JOB); }\n";

	static const C8 *const srcLighting =
		"#include \"" TEST_SHADER_ROOT "job@2/lighting@2.hlsli\"\n"
		"#if TEST_AT2_LIGHTING != 7\n"
		"#error TEST_AT2_LIGHTING missing\n"
		"#endif\n"
		"RWByteAddressBuffer buf;\n"
		"[[oxc::stage(\"compute\")]]\n"
		"[numthreads(1, 1, 1)]\n"
		"void main(uint id : SV_DispatchThreadID) { buf.Store<uint>(id * 4, TEST_AT2_LIGHTING); }\n";

	static const C8 *const srcTypesAlone =
		"#include \"@types.hlsli\"\n"
		INCLUDE_PATH_TYPES_BODY;

	//A directory prefix in front of the built-in leaf must not hide it from the built-in table.
	static const C8 *const srcTypesSlash =
		"#include \"" TEST_SHADER_ROOT "job@2/@types.hlsli\"\n"
		INCLUDE_PATH_TYPES_BODY;

	//The same with the other slash style: both separators end a path component.
	static const C8 *const srcTypesBackslash =
		"#include \"" TEST_SHADER_ROOT "job@2\\@types.hlsli\"\n"
		INCLUDE_PATH_TYPES_BODY;

	Test_assert(
		t, "physical include under a @ directory compiles",
		parseIncludesOk(&comp, srcMarker, "test_include_marker.hlsl", alloc)
	);

	Test_assert(
		t, "directory beginning with @ compiles",
		parseIncludesOk(&comp, srcDirectory, "test_include_directory.hlsl", alloc)
	);

	Test_assert(
		t, "physical leaf with @ in its name compiles",
		parseIncludesOk(&comp, srcLighting, "test_include_lighting.hlsl", alloc)
	);

	Test_assert(
		t, "builtin alone still compiles",
		parseIncludesOk(&comp, srcTypesAlone, "test_include_builtin.hlsl", alloc)
	);

	Test_assert(
		t, "builtin under a slash-prefixed dir compiles",
		parseIncludesOk(&comp, srcTypesSlash, "test_include_builtin_slash.hlsl", alloc)
	);

	Test_assert(
		t, "builtin under a backslash-prefixed dir compiles",
		parseIncludesOk(&comp, srcTypesBackslash, "test_include_builtin_backslash.hlsl", alloc)
	);

clean:

	Test_assert(t, "include path setup produced no error", s_uccess);

	if(created)
		Compiler_free(&comp, alloc);

	Test_setModule(t, NULL);
}
