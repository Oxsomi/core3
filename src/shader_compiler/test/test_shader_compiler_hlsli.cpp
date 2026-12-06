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

//shader_compiler/test/test_shader_compiler_hlsli.cpp
//
//The embedded HLSL libraries are source the compiler hands to DXC and nothing in the build compiles them on
//their own, so a library only reaches a compiler when a test asks for it.
//Each case below includes one and calls into it, which is what fails loudly when a header rots: an unresolved
//include or a call to a function that no longer exists cannot compile, so the assert below is also proof that
//the include itself was found and used.

//The C headers below reach for system and C++ headers (platform.h through vec4.h wants the SIMD intrinsics,
//through ref_ptr.h wants <atomic>, lock.h wants stdalign.h, log.h wants inttypes.h) and a header included for
//the first time inside a namespace leaves its symbols there, which the C++ wrappers of the C library then fail
//on; vec4f.hpp pre-includes the math ones at the global scope they require and these join it there

#include "types/math/vec4f.hpp"
#include <atomic>
#include <stdalign.h>
#include <stddef.h>
#include <inttypes.h>

namespace oxc { namespace c {
	#include "test_shader_compiler_shared.h"   //test.h plus the compileInlineShaders helper
	#include "formats/gfx_util/gfx_util.h"
	#include "platforms/platform.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/log.h"
	#include "types/base/error.h"
}}

using namespace oxc::c;

extern "C" void Test_shaderCompilerHlsli(oxc::c::Test *t) {

	Test_setModule(t, "HLSL libraries");

	const Allocator *alloc = Platform_instance->alloc;

	//Both directions of the video color library, with the matrix and range coming from a thread index so
	//neither call folds into a constant and neither enum value goes uncompiled

	{
		static const C8 *colorLib =
			"#include \"@color.hlsli\"\n"
			"StructuredBuffer<F32x4> inBuf;\n"
			"RWStructuredBuffer<F32x4> outBuf;\n"
			"[[oxc::stage(\"compute\")]]\n"
			"[numthreads(4, 1, 1)]\n"
			"void main(uint id : SV_DispatchThreadID) {\n"
			"\tconst EColorMatrix m = (EColorMatrix)(id.x & 1);\n"
			"\tconst EColorRange r = (EColorRange)((id.x >> 1) & 1);\n"
			"\tconst F32x4 v = inBuf[id.x];\n"
			"\toutBuf[id.x] = F32x4(ycbcrToRgb(v.xyz, m, r), rgbToYcbcr(v.xyz, m, r).y);\n"
			"}\n";

		ListBuffer out = { };
		Error err = Error_none();

		const Bool compiled = compileInlineShaders(
			alloc, &colorLib, 1, EGfxBinaryType_SPIRV, 1, "color_lib", true, &out, &err
		);

		if(!compiled)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		Test_assert(t, "@color.hlsli compiles both directions (spirv)", compiled);
		Test_assert(t, "@color.hlsli produced a binary", compiled && out.length == 1);

		ListBuffer_freeUnderlying(&out, alloc);
	}

	Test_setModule(t, NULL);
}
