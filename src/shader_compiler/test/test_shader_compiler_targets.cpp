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

#include "types/math/vec4f.hpp"
#include "types/container/list.hpp"
#include "types/container/string.hpp"
#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "shader_compiler/compiler.h"
	#include "formats/gfx_util/gfx_util.h"

	extern "C" {
		#include "test_shader_compiler_shared.h"
	}
}}

OXC_BIND_LIST_UNDERLYING(ListCharString, ListCharString_freeUnderlying(&l, &a))
OXC_BIND_LIST_UNDERLYING(ListBuffer, ListBuffer_freeUnderlying(&l, &a))
OXC_BIND_LIST(ListU8)

using namespace oxc::c;

extern "C" void Test_shaderCompilerTargets(Test *t) {

	using namespace oxc;

	Test_setModule(t, "Compiler targets");

	const U64 unknownMode = (U64) 1 << 63, spirv = (U64) 1 << EGfxBinaryType_SPIRV;

	const struct {
		const C8 *name;
		U64 modes;
		Bool hasTargets;
	} rows[] = {
		{ "no mode has no targets", 0, false },
		{ "unknown mode has no targets", unknownMode, false },
		{ "unknown mode next to SPIRV", unknownMode | spirv, true }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		oxc::List<ListCharString> files(*t->alloc), shaders(*t->alloc), outputs(*t->alloc);
		oxc::List<ListU8> modes(*t->alloc);
		Bool isFolder = false;

		const Bool found = Compiler_getTargetsFromFile(
			oxc::StringView(TEST_SHADER_ROOT "hlsl").handle(), ECompileType_Compile, rows[i].modes, false, false, false,
			t->alloc, &isFolder, NULL, &files.handle(), &shaders.handle(), &outputs.handle(), &modes.handle()
		);

		const Bool sameSize = shaders.size() == files.size() && outputs.size() == files.size() && modes.size() == files.size();
		Test_assert(t, rows[i].name, found && isFolder && sameSize && (files.size() != 0) == rows[i].hasTargets);
	}

	const C8 *source =
		"[shader(\"vertex\")]\n"
		"float4 main([[vk::location(0)]] float2 p : TEXCOORD0, [[vk::location(2)]] float4 c : TEXCOORD2) : SV_Position {\n"
		"\treturn float4(p, 0, 1) + c;\n"
		"}\n";

	const auto compile = [&](const C8 *src, const C8 *name, U8 mode, oxc::SHFile &file) {
		List<ListBuffer> out(*t->alloc);
		return compileInlineShaders(t->alloc, &src, 1, mode, 1, name, false, &out.handle(), &t->err) &&
			out.size() == 1 && readOiSH(t->alloc, out[0], &file.handle(), &t->err);
	};

	oxc::SHFile spv(*t->alloc), dxil(*t->alloc), combined(*t->alloc);

	const Bool spirvCompiled = compile(source, "vertexSlots", EGfxBinaryType_SPIRV, spv);
	Test_assert(t, "A vertex shader with a gap in its inputs compiles to SPIRV", spirvCompiled);

	const Bool dxilCompiled = compile(source, "vertexSlots", EGfxBinaryType_DXIL, dxil);
	Test_assert(t, "A vertex shader with a gap in its inputs compiles to DXIL", dxilCompiled);

	const Bool combinedOk = spirvCompiled && dxilCompiled &&
		SHFile_combine(&spv.handle(), &dxil.handle(), t->alloc, &combined.handle(), &t->err);

	Test_assert(t, "SPIRV and DXIL combine with a gap in vertex inputs", combinedOk);

	const ListSHEntry &entries = combined.handle().entries;
	const Bool oneEntry = combinedOk && entries.length == 1;
	Test_assert(t, "The combined file has one entry", oneEntry);

	const Bool input0 = oneEntry && entries.ptr[0].inputs[0] == ESBType_F32x2;
	Test_assert(t, "Input 0 keeps its float2", input0);

	const Bool input1Empty = oneEntry && !entries.ptr[0].inputs[1];
	Test_assert(t, "Input 1 stays empty", input1Empty);

	const Bool input2 = oneEntry && entries.ptr[0].inputs[2] == ESBType_F32x4;
	Test_assert(t, "Input 2 keeps its float4", input2);

	const Bool semantic2 = oneEntry && entries.ptr[0].inputSemanticNames[2] == 2;
	Test_assert(t, "Input 2 keeps TEXCOORD2", semantic2);

	const C8 *pixelSource =
		"[shader(\"pixel\")]\n"
		"float4 main() : SV_Target1 { return float4(1, 0, 0, 1); }\n";

	oxc::SHFile spvPixel(*t->alloc), dxilPixel(*t->alloc), combinedPixel(*t->alloc);

	const Bool spirvPixelCompiled = compile(pixelSource, "pixelSlots", EGfxBinaryType_SPIRV, spvPixel);
	Test_assert(t, "A pixel shader with only SV_Target1 compiles to SPIRV", spirvPixelCompiled);

	const Bool dxilPixelCompiled = compile(pixelSource, "pixelSlots", EGfxBinaryType_DXIL, dxilPixel);
	Test_assert(t, "A pixel shader with only SV_Target1 compiles to DXIL", dxilPixelCompiled);

	const Bool combinedPixelOk = spirvPixelCompiled && dxilPixelCompiled &&
		SHFile_combine(&spvPixel.handle(), &dxilPixel.handle(), t->alloc, &combinedPixel.handle(), &t->err);

	Test_assert(t, "SPIRV and DXIL combine when a pixel shader has only SV_Target1", combinedPixelOk);

	const ListSHEntry &pixelEntries = combinedPixel.handle().entries;
	const Bool pixelOneEntry = combinedPixelOk && pixelEntries.length == 1;
	Test_assert(t, "The combined pixel file has one entry", pixelOneEntry);

	const Bool pixelOutput0Empty = pixelOneEntry && !pixelEntries.ptr[0].outputs[0];
	Test_assert(t, "Output 0 stays empty", pixelOutput0Empty);

	const Bool pixelOutput1 = pixelOneEntry && pixelEntries.ptr[0].outputs[1] == ESBType_F32x4;
	Test_assert(t, "Output 1 keeps its float4", pixelOutput1);

	const Bool pixelSemantic1 = pixelOneEntry && pixelEntries.ptr[0].outputSemanticNames[1] == 1;
	Test_assert(t, "Output 1 keeps SV_Target1", pixelSemantic1);

	const C8 *texcoord15Source =
		"[shader(\"vertex\")]\n"
		"float4 main([[vk::location(15)]] float4 p : TEXCOORD15) : SV_Position { return p; }\n";

	oxc::SHFile spv15(*t->alloc), dxil15(*t->alloc), combined15(*t->alloc);

	const Bool spv15Ok = compile(texcoord15Source, "texcoord15", EGfxBinaryType_SPIRV, spv15);
	const Bool dxil15Ok = compile(texcoord15Source, "texcoord15", EGfxBinaryType_DXIL, dxil15);

	const Bool comb15Ok = spv15Ok && dxil15Ok &&
		SHFile_combine(&spv15.handle(), &dxil15.handle(), t->alloc, &combined15.handle(), &t->err);

	Test_assert(
		t, "TEXCOORD15 vertex input compiles to SPIRV+DXIL and preserves index 15",
		comb15Ok && combined15.handle().entries.length == 1 &&
		combined15.handle().entries.ptr[0].inputSemanticNames[15] == 15
	);

	//Compiler_process must reject NULL toCompile before dereferencing it.

	Compiler comp = {};

	if(Test_assert(t, "Compiler_create for process NULL guard", Compiler_create(t->alloc, &comp, &t->err))) {

		oxc::Buffer dummy(*t->alloc);
		ListSHRegisterRuntime regs = {};
		ESHExtension dem1 = ESHExtension_None;
		ESHExtension2 dem2 = ESHExtension2_None;
		Error nullErr = Error_none();

		Test_assert(
			t, "Compiler_process rejects NULL toCompile",
			!Compiler_process(
				&comp, EGfxBinaryType_SPIRV, &dummy.handle(), &regs, false, false,
				NULL, NULL, NULL, false, &dem1, &dem2, NULL, t->alloc, &nullErr
			) && nullErr.genericError == EGenericError_NullPointer
		);

		Compiler_free(&comp, t->alloc);
	}
}
