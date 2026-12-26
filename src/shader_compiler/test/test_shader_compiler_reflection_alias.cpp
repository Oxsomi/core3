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

//shader_compiler/test/test_shader_compiler_reflection_alias.cpp

#include "types/math/vec4f.hpp"
#include "types/container/list.hpp"
#include "types/container/string.hpp"
#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "shader_compiler/compiler.h"
	#include "formats/gfx_util/gfx_util.h"
	#include "formats/oiSH/sh_registers.h"
	#include "formats/oiSH/sh_binaries.h"
	#include "formats/oiSH/sh_file.h"
	#include "types/container/buffer.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/log.h"
	#include "types/base/error.h"

	extern "C" {
		#include "test_shader_compiler_shared.h"
	}
}}

using namespace oxc::c;

extern "C" void Test_shaderCompilerReflectionAlias(Test *t) {

	Test_setModule(t, "Compiler reflection");

	const Allocator *alloc = t->alloc;
	Error err = Error_none();

	//A second view of a binding that is already listed adds no register (SPIR-V only: DXIL has one register per
	// resource); the binding reflects once and the push constant stays reflected.

	{
		ListBuffer out = {};
		SHFile sh = {};

		const Bool ok =
			compileFileShader(alloc, "reflection/alias_view.hlsl", EGfxBinaryType_SPIRV, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &sh, &err) && sh.binaries.length == 1;

		U64 atBinding = 0;

		for(U64 i = 0; ok && i < sh.binaries.ptr[0].registers.length; ++i) {

			const GfxBinding b = sh.binaries.ptr[0].registers.ptr[i].reg.bindings.arr[EGfxBinaryType_SPIRV];

			if(b.space == 1 && b.binding == 4)
				++atBinding;
		}

		if(!ok)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		Test_assert(t, "alias_view.hlsl compiles (spirv)", ok);
		Test_assert(t, "second view of a binding adds no register (spirv)", ok && atBinding == 1);
		Test_assert(t, "alias_view.hlsl round-trips (spirv)", ok && oiSHRoundtrips(alloc, out.ptr[0], &err));

		SHFile_free(&sh, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//Only a word view of a byte address buffer is merged (SPIR-V): the same binding with anything else still reaches
	// the duplicate binding error; the first case is the accepted view, the others each one thing off.

	{
		static const C8 *aliasCases[] = {

			//A word view of the byte address buffer array: one register

			"[[vk::binding(4, 1)]] RWByteAddressBuffer raw[16];\n"
			"[[vk::binding(4, 1)]] RWStructuredBuffer<uint> words[16];\n"
			"[[oxc::stage(\"compute\")]]\n[numthreads(1, 1, 1)]\n"
			"void main() { raw[0].Store(0, 1); words[0][1] = 2; }\n",

			//Two typed buffers on one binding: different resources, no byte address buffer among them

			"[[vk::binding(4, 1)]] RWStructuredBuffer<uint> a[16];\n"
			"[[vk::binding(4, 1)]] RWStructuredBuffer<float> b[16];\n"
			"[[oxc::stage(\"compute\")]]\n[numthreads(1, 1, 1)]\n"
			"void main() { a[0][0] = 1; b[0][1] = 2; }\n",

			//The same binding with another descriptor type

			"[[vk::binding(4, 1)]] RWByteAddressBuffer raw[16];\n"
			"[[vk::binding(4, 1)]] Texture2D<float4> tex[16];\n"
			"[[vk::binding(5, 1)]] SamplerState samp;\n"
			"[[oxc::stage(\"compute\")]]\n[numthreads(1, 1, 1)]\n"
			"void main() { raw[0].Store(0, asuint(tex[0].SampleLevel(samp, float2(0, 0), 0).x)); }\n",

			//The same binding with another array count

			"[[vk::binding(4, 1)]] RWByteAddressBuffer raw[16];\n"
			"[[vk::binding(4, 1)]] RWStructuredBuffer<uint> words[8];\n"
			"[[oxc::stage(\"compute\")]]\n[numthreads(1, 1, 1)]\n"
			"void main() { raw[0].Store(0, 1); words[0][1] = 2; }\n"
		};

		static const C8 *aliasNames[] = {
			"a word view of a byte address buffer compiles (spirv)",
			"two typed buffers on one binding are refused (spirv)",
			"another descriptor type on one binding is refused (spirv)",
			"another array count on one binding is refused (spirv)"
		};

		for(U64 i = 0; i < sizeof(aliasCases) / sizeof(aliasCases[0]); ++i) {

			ListBuffer out = {};
			Error caseErr = Error_none();

			const Bool compiled = compileInlineShaders(
				alloc, &aliasCases[i], 1, EGfxBinaryType_SPIRV, 1, "alias_case", i == 0, &out, &caseErr
			);

			Test_assert(t, aliasNames[i], i == 0 ? compiled : !compiled);
			ListBuffer_freeUnderlying(&out, alloc);
		}
	}

	//A read-only byte address buffer with a writable typed view on its binding keeps the writable register: dropping
	// the view would leave writes bypassing the write checks and transitions.

	{
		static const C8 *src =
			"[[vk::binding(4, 1)]] ByteAddressBuffer raw[16];\n"
			"[[vk::binding(4, 1)]] RWStructuredBuffer<uint> words[16];\n"
			"[[oxc::stage(\"compute\")]]\n[numthreads(1, 1, 1)]\n"
			"void main() { words[0][1] = raw[0].Load(0); }\n";

		ListBuffer out = {};
		SHFile sh = {};

		const Bool ok =
			compileInlineShaders(alloc, &src, 1, EGfxBinaryType_SPIRV, 1, "alias_writability", true, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &sh, &err) && sh.binaries.length == 1;

		U64 atBinding = 0;
		const SHRegisterRuntime *at = NULL;

		for(U64 i = 0; ok && i < sh.binaries.ptr[0].registers.length; ++i) {

			const GfxBinding b = sh.binaries.ptr[0].registers.ptr[i].reg.bindings.arr[EGfxBinaryType_SPIRV];

			if(b.space == 1 && b.binding == 4) {
				++atBinding;
				at = &sh.binaries.ptr[0].registers.ptr[i];
			}
		}

		if(!ok)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		Test_assert(t, "read-only raw with an RW view compiles (spirv)", ok);
		Test_assert(t, "read-only raw with an RW view reflects one register (spirv)", ok && atBinding == 1);
		Test_assert(t, "read-only raw with an RW view keeps the writable register (spirv)",
			ok && at && (at->reg.registerType & EGfxRegisterType_IsWrite) != 0
		);

		SHFile_free(&sh, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}
}
