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

//shader_compiler/test/test_shader_compiler_create_refused.cpp

#include "formats/oiSH.hpp"
#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "shader_compiler/compiler.h"
	#include "types/base/error.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_shaderCompilerCreateRefused(Test *t) {

	Test_setModule(t, "Compiler/createRefused");

	Compiler compiler{};

	if(!Test_assert(t, "create", Compiler_create(t->alloc, &compiler, &t->err)))
		return;

	const Compiler before = compiler;
	Error err = Error_none();
	const Bool again = Compiler_create(t->alloc, &compiler, &err);

	Test_assert(t, "secondCreateRefused", !again);
	Test_assert(t, "secondCreateError", err.genericError == EGenericError_AlreadyDefined);

	const Bool unchanged = Buffer_eq(
		Buffer_createRefConst(&before, sizeof(before)), Buffer_createRefConst(&compiler, sizeof(compiler))
	);

	if(!Test_assert(t, "compilerUnchanged", unchanged))
		return;

	CompilerSettings settings{};
	settings.string = CharString_createRefCStrConst("[[oxc::stage(\"compute\")]] [numthreads(1, 1, 1)] void main() {}\n");
	settings.path = CharString_createRefCStrConst("create_refused.hlsl");
	settings.format = ECompilerFormat_HLSL;
	settings.outputType = EGfxBinaryType_SPIRV;

	CompileResult result{};
	const Bool parsed = Compiler_parse(&compiler, &settings, t->alloc, &result, &t->err);
	Test_assert(t, "stillParses", parsed && result.isSuccess);

	CompileResult_free(&result, t->alloc);
	Compiler_free(&compiler, t->alloc);
}
