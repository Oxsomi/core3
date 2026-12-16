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

//shader_compiler/test/test_shader_compiler_targets.cpp

//Compiler_getTargetsFromFile keeps its four lists parallel whatever the selected modes are, including none.

#include "types/container/list.hpp"
#include "types/container/string.hpp"
#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "shader_compiler/compiler.h"
	#include "formats/gfx_util/gfx_util.h"
	#include "test_shader_compiler_shared.h"
}}

//Bind the wrappers to the C lists the API fills; the RAII frees are the ownership rules the C tests use.
OXC_BIND_LIST_UNDERLYING(ListCharString, ListCharString_freeUnderlying(&l, &a))
OXC_BIND_LIST(ListU8)

using namespace oxc;

extern "C" void Test_shaderCompilerTargets(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "Compiler targets");

	const Allocator *alloc = t->alloc;

	//A bit above every EGfxBinaryType: no backend owns it, so no mode is selected by it.
	const U64 unknownMode = (U64) 1 << 63;

	const StringView corpusDir = StringView(TEST_SHADER_ROOT "hlsl");
	const StringView oneFile = StringView(TEST_SHADER_ROOT "hlsl/dummy.hlsl");

	//--- Zero modes: the folder registers nothing, the same as the single-file path below. ---

	{
		List<ListCharString> allFiles(*alloc);
		List<ListCharString> allShaderText(*alloc);
		List<ListCharString> allOutputs(*alloc);
		List<ListU8> allCompileModes(*alloc);

		Bool isFolder = false;

		const Bool ok = Compiler_getTargetsFromFile(
			corpusDir.handle(), ECompileType_Compile, 0, false, false, false, alloc,
			&isFolder, NULL,
			&allFiles.handle(), &allShaderText.handle(), &allOutputs.handle(), &allCompileModes.handle()
		);

		Test_assert(t, "zero modes keeps the lists empty",
			ok && isFolder &&
			!allFiles.size() && !allShaderText.size() && !allOutputs.size() && !allCompileModes.size()
		);
	}

	//--- Only an unknown high bit: same as zero modes. ---

	{
		List<ListCharString> allFiles(*alloc);
		List<ListCharString> allShaderText(*alloc);
		List<ListCharString> allOutputs(*alloc);
		List<ListU8> allCompileModes(*alloc);

		Bool isFolder = false;

		const Bool ok = Compiler_getTargetsFromFile(
			corpusDir.handle(), ECompileType_Compile, unknownMode, false, false, false, alloc,
			&isFolder, NULL,
			&allFiles.handle(), &allShaderText.handle(), &allOutputs.handle(), &allCompileModes.handle()
		);

		Test_assert(t, "unknown mode keeps the lists empty",
			ok && isFolder &&
			!allFiles.size() && !allShaderText.size() && !allOutputs.size() && !allCompileModes.size()
		);
	}

	//--- Control: a single file with zero modes was already empty on the single-file path. ---

	{
		List<ListCharString> allFiles(*alloc);
		List<ListCharString> allShaderText(*alloc);
		List<ListCharString> allOutputs(*alloc);
		List<ListU8> allCompileModes(*alloc);

		const Bool ok = Compiler_getTargetsFromFile(
			oneFile.handle(), ECompileType_Compile, 0, false, false, false, alloc,
			NULL, NULL,
			&allFiles.handle(), &allShaderText.handle(), &allOutputs.handle(), &allCompileModes.handle()
		);

		Test_assert(t, "single file with zero modes stays empty",
			ok &&
			!allFiles.size() && !allShaderText.size() && !allOutputs.size() && !allCompileModes.size()
		);
	}

	//--- A real mode next to the unknown bit: one row per shader for the real mode only. ---

	{
		List<ListCharString> spvFiles(*alloc);
		List<ListCharString> spvText(*alloc);
		List<ListCharString> spvOutputs(*alloc);
		List<ListU8> spvModes(*alloc);

		Bool isFolder = false;

		const Bool okSpv = Compiler_getTargetsFromFile(
			corpusDir.handle(), ECompileType_Compile, (U64) 1 << EGfxBinaryType_SPIRV, false, false, false, alloc,
			&isFolder, NULL,
			&spvFiles.handle(), &spvText.handle(), &spvOutputs.handle(), &spvModes.handle()
		);

		Bool parallel =
			okSpv && isFolder &&
			spvFiles.size() >= 1 &&
			spvFiles.size() == spvText.size() &&
			spvFiles.size() == spvOutputs.size() &&
			spvFiles.size() == spvModes.size();

		for(U64 i = 0; parallel && i < spvModes.size(); ++i)
			parallel = spvModes[i] == (U8) EGfxBinaryType_SPIRV;

		Test_assert(t, "single real mode keeps the lists parallel", parallel);

		List<ListCharString> mixFiles(*alloc);
		List<ListCharString> mixText(*alloc);
		List<ListCharString> mixOutputs(*alloc);
		List<ListU8> mixModes(*alloc);

		const Bool okMix = Compiler_getTargetsFromFile(
			corpusDir.handle(), ECompileType_Compile,
			((U64) 1 << EGfxBinaryType_SPIRV) | unknownMode, false, false, false, alloc,
			&isFolder, NULL,
			&mixFiles.handle(), &mixText.handle(), &mixOutputs.handle(), &mixModes.handle()
		);

		Bool sameRows = okMix && mixFiles.size() == spvFiles.size();

		for(U64 i = 0; sameRows && i < mixModes.size(); ++i)
			sameRows = mixModes[i] == (U8) EGfxBinaryType_SPIRV;

		Test_assert(t, "unknown bit adds no row next to a real mode", sameRows);
	}
}
