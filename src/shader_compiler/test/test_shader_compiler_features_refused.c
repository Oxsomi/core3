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

//shader_compiler/test/test_shader_compiler_features_refused.c

#include "test_shader_compiler_shared.h"
#include "shader_compiler/compiler.h"
#include "formats/oiSH/sh_binaries.h"
#include "formats/oiSH/sh_file.h"
#include "platforms/platform.h"
#include "types/container/string.h"
#include "types/container/buffer.h"
#include "types/container/list_basic_types.h"
#include "types/container/log.h"
#include "types/base/string_read_helper.h"
#include "types/base/error.h"

void Test_shaderCompilerFeaturesRefused(Test *t) {

	Test_setModule(t, "Compiler features: refused");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	//GroupNonUniformClustered, GroupNonUniformShuffleRelative and GroupNonUniformRotateKHR have no oiSH extension: a shader
	// whose SPIR-V declares one is refused for the capability, whatever extension the shader declares.
	//The twin without the capability compiles, so the refusal is the capability's.

	{
		static const C8 *twin[1] = {

			"RWStructuredBuffer<uint> buf;\n"
			"[[oxc::extension(\"ShaderClockDevice\")]]\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = buf[id.x] + 1;\n}\n"
		};

		ListBuffer out = (ListBuffer) { 0 };
		Error plainErr = Error_none();

		const Bool plain = compileInlineShaders(
			alloc, twin, 1, EGfxBinaryType_SPIRV, 1, "clustered_plain", false, &out, &plainErr
		);

		Test_assert(t, "the clustered refusal's twin without the capability compiles (spirv)", plain);
		ListBuffer_freeUnderlying(&out, alloc);
		out = (ListBuffer) { 0 };

		const Bool refused = !compileFileShader(
			alloc, "features/subgroup_clustered_refused.hlsl", EGfxBinaryType_SPIRV, false, false, &out, &err
		);

		Test_assert(t, "a shader using the clustered subgroup capability is refused (spirv)", refused);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//The experiment's instruction survives to the binary: a pass that stripped its set would leave a module that
	// compiles and validates nothing, so only the disassembly can tell.

	{
		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		Compiler comp = (Compiler) { 0 };
		CharString disasm = CharString_createNull();
		Bool created = false;

		Bool ok =
			compileFileShader(alloc, "features/unsafe_experiment.hlsl", EGfxBinaryType_SPIRV, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length == 1 &&
			Compiler_create(alloc, &comp, &err);

		created = ok;

		ok = ok && Compiler_disassemble(
			&comp, EGfxBinaryType_SPIRV, shFile.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV], alloc, &disasm, &err
		);

		const CharString import = CharString_createRefCStrConst("OpExtInstImport \"NonSemantic.OxC3.Experiment\"");
		const CharString use = CharString_createRefCStrConst("OpExtInst %uint");

		const Bool kept =
			ok &&
			CharString_containsStringSensitive(&disasm, &import, 0, CharString_length(disasm)) &&
			CharString_containsStringSensitive(&disasm, &use, 0, CharString_length(disasm));

		if (!kept && CharString_length(disasm))
			Log_debugLn(alloc, "%.*s", (int) CharString_length(disasm), disasm.ptr);

		Test_assert(t, "features/unsafe_experiment.hlsl (spirv) keeps its instruction", kept);

		CharString_free(&disasm, alloc);

		if (created)
			Compiler_free(&comp, alloc);

		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//The same shaders without their markers: the validator refuses the NonSemantic result's use, and oiSH the
	// extensions it doesn't recognize, which only UnsafeExperimentExecution and UnsafeExtensionExecution let through.
	//The undeclared coop vector shader uses linear algebra without declaring CoopVec or CoopMat, which DXIL reports.

	static const struct { const C8 *file; U8 mode; const C8 *label; } refused[] = {
		{ "features/unsafe_experiment_refused.hlsl", EGfxBinaryType_SPIRV, "unsafe_experiment_refused.hlsl (spirv)" },
		{ "features/unsafe_extension_refused.hlsl",  EGfxBinaryType_SPIRV, "unsafe_extension_refused.hlsl (spirv)" },
		{ "features/unsafe_extension_refused.hlsl",  EGfxBinaryType_DXIL,  "unsafe_extension_refused.hlsl (dxil)" },
		{ "features/coop_vec_undeclared.hlsl",       EGfxBinaryType_DXIL,  "coop_vec_undeclared.hlsl (dxil)" }
	};

	for (U64 i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i) {

		ListBuffer out = (ListBuffer) { 0 };

		const Bool compiled = compileFileShader(alloc, refused[i].file, refused[i].mode, false, false, &out, &err);

		Test_assert(t, refused[i].label, !compiled || out.length != 1 || !Buffer_length(out.ptr[0]));

		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}
}
