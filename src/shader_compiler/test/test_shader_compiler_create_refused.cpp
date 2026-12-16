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

//A second create on a live Compiler refuses without releasing the live interfaces.

#include "formats/oiSH.hpp"
#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "shader_compiler/compiler.h"
	#include "types/base/error.h"
	#include "types/container/log.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_shaderCompilerCreateRefused(Test *t) {

	Test_setModule(t, "Compiler/createRefused");

	const Allocator *alloc = t->alloc;
	Error err = Error_none();

	//The small shader of the parse test, to prove a retained compiler still works
	static const C8 *src =
		"RWByteAddressBuffer buf;\n"
		"[[oxc::stage(\"compute\")]]\n"
		"[numthreads(1, 1, 1)]\n"
		"void main(uint id : SV_DispatchThreadID) { buf.Store<uint>(id * 4, 1); }\n";

	Compiler comp{};

	if(!Compiler_create(alloc, &comp, &err)) {
		Test_assert(t, "first create", false);
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
		return;
	}

	void *interfacesBefore[8] = { 0 };

	for(U64 i = 0; i < 8; ++i)
		interfacesBefore[i] = comp.interfaces[i];

	err = Error_none();
	const Bool secondRefused = !Compiler_create(alloc, &comp, &err);
	Test_assert(t, "second create refuses", secondRefused);
	Test_assert(t, "refusal is AlreadyDefined",
		err.genericError == EGenericError_AlreadyDefined && err.paramId == 0 && err.errorSubId == 1
	);

	Bool interfacesUnchanged = true;

	for(U64 i = 0; i < 8; ++i)
		interfacesUnchanged &= comp.interfaces[i] == interfacesBefore[i];

	Test_assert(t, "live interfaces unchanged", interfacesUnchanged);

	if(!interfacesUnchanged) {
		//The refusal released the interfaces; stop before using the object
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
		Compiler_free(&comp, alloc);
		return;
	}

	err = Error_none();
	Test_assert(t, "null error sink refuses", !Compiler_create(alloc, &comp, NULL));

	CompilerSettings settings = {
		.string = CharString_createRefCStrConst(src),
		.path = CharString_createRefCStrConst("test_entries.hlsl"),
		.format = ECompilerFormat_HLSL,
		.outputType = EGfxBinaryType_SPIRV
	};

	CompileResult result{};
	const Bool parsed = Compiler_parse(&comp, &settings, alloc, &result, &err);
	Test_assert(t, "retained compiler parses", parsed && result.isSuccess && result.shEntriesRuntime.length == 1);
	CompileResult_free(&result, alloc);

	Compiler_free(&comp, alloc);

	err = Error_none();
	Compiler fresh{};
	const Bool freshCreated = Compiler_create(alloc, &fresh, &err);
	Test_assert(t, "fresh create after release", freshCreated);

	if(!freshCreated)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	Compiler_free(&fresh, alloc);
}
