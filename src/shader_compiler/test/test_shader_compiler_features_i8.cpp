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

//shader_compiler/test/test_shader_compiler_features_i8.cpp

#include "types/base/lock.hpp"
#include "platforms/file.hpp"
#include "types/container/list.hpp"
#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "shader_compiler/compiler.h"
	extern "C" {
		#include "test_shader_compiler_shared.h"
	}
} }

using namespace oxc::c;

OXC_BIND_LIST_UNDERLYING(ListBuffer, ListBuffer_freeUnderlying(&l, &a))

static const C8 *const i8Undeclared = TEST_SHADER_ROOT "features/int8_undeclared.hlsl";

static void Test_i8Undeclared(
	Test *t,
	const Compiler &compiler,
	const oxc::Buffer &source,
	CompileResult &parsed,
	CompileResult &binary
) {

	CompilerSettings settings{};
	settings.path = oxc::StringView(i8Undeclared).handle();
	settings.string = oxc::StringView((const C8*) source.handle().ptr, Buffer_length(source.handle())).handle();
	settings.format = ECompilerFormat_HLSL;
	settings.outputType = EGfxBinaryType_SPIRV;

	const Bool ready = Compiler_parse(&compiler, &settings, t->alloc, &parsed, &t->err) && parsed.isSuccess &&
		parsed.type == ECompileResultType_SHEntryRuntime && parsed.shEntriesRuntime.length == 1;

	if(!Test_assert(t, "parse undeclared I8 shader", ready))
		return;

	const SHEntryRuntime &entry = parsed.shEntriesRuntime.ptr[0];
	SHBinaryIdentifier id{};

	if(!Test_assert(t, "I8 absent from identifier",
		SHEntryRuntime_asBinaryIdentifier(&entry, 0, &id, &t->err) && !id.extensions2
	))
		return;

	settings.containsGfxOrComp = SHEntryRuntime_containsGfxOrComp(entry);

	if(!Test_assert(t, "compile undeclared I8 to SPIR-V",
		Compiler_compile(&compiler, &settings, &id, t->alloc, &binary, &t->err) &&
		binary.isSuccess && binary.type == ECompileResultType_Binary && Buffer_length(binary.binary)
	))
		return;

	const auto process = [&](Error *err) {
		return Compiler_process(
			&compiler, EGfxBinaryType_SPIRV, &binary.binary, &binary.registers, false, false, &id, nullptr,
			&parsed.shEntriesRuntime, false, &binary.demotion, &binary.demotion2, &binary.compileErrors, t->alloc, err
		);
	};

	Error refusal = Error_none();
	const Bool accepted = process(&refusal);

	if(!Test_assert(t, "SPIR-V refuses undeclared I8",
		!accepted && refusal.genericError == EGenericError_InvalidState && !refusal.paramId && refusal.errorSubId == 2
	))
		return;

	id.extensions2 = ESHExtension2_I8;
	Test_assert(t, "I8 alone admits the same SPIR-V module", process(&t->err));
}

extern "C" void Test_shaderCompilerI8(Test *t) {

	Test_setModule(t, "Compiler I8");

	const C8 *path = "features/int8_declared.hlsl";
	oxc::List<ListBuffer> spirv(*t->alloc), dxil(*t->alloc);
	oxc::SHFile file(*t->alloc);

	if(Test_assert(t, "I8 produces one SPIR-V binary",
		compileFileShader(t->alloc, path, EGfxBinaryType_SPIRV, true, false, &spirv.handle(), &t->err) &&
		spirv.size() == 1 && readOiSH(t->alloc, spirv[0], &file.handle(), &t->err) && file.handle().binaries.length == 1
	)) {

		const SHBinaryInfo &bin = file.handle().binaries.ptr[0];

		Test_assert(t, "I8 in second extension mask only",
			!bin.identifier.extensions && bin.identifier.extensions2 == ESHExtension2_I8
		);

		Test_assert(t, "only IntegerDot4x8 is dormant", bin.dormantExtensions2 == ESHExtension2_IntegerDot4x8);
		Test_assert(t, "I8 oiSH round trip", oiSHRoundtrips(t->alloc, spirv[0], &t->err));
	}

	Test_assert(t, "I8 skips DXIL without an error",
		compileFileShader(t->alloc, path, EGfxBinaryType_DXIL, false, false, &dxil.handle(), &t->err) &&
		dxil.size() == 1 && !Buffer_length(dxil[0])
	);

	const oxc::file::Types types(t->alloc);
	oxc::Buffer source(*t->alloc);

	if(!Test_assert(t, "read undeclared I8 shader", oxc::file::read(i8Undeclared, types, source, 0, 0, 0, &t->err)))
		return;

	Compiler compiler{};

	if(!Test_assert(t, "create I8 compiler", Compiler_create(t->alloc, &compiler, &t->err)))
		return;

	CompileResult parsed{}, binary{};
	Test_i8Undeclared(t, compiler, source, parsed, binary);

	CompileResult_free(&binary, t->alloc);
	CompileResult_free(&parsed, t->alloc);
	Compiler_free(&compiler, t->alloc);
}
