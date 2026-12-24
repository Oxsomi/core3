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

//shader_compiler/test/test_shader_compiler_features_coop_mat.cpp

#include "types/math/vec4f.hpp"
#include "types/container/list.hpp"
#include "types/container/string.hpp"
#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "shader_compiler/compiler.h"
	#include "formats/gfx_util/gfx_util.h"
	#include "formats/oiSH/sh_binaries.h"
	#include "formats/oiSH/sh_file.h"
	#include "types/container/string.h"
	#include "types/container/buffer.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/log.h"
	#include "types/base/string_read_helper.h"
	#include "types/base/error.h"

	extern "C" {
		#include "test_shader_compiler_shared.h"
	}
}}

using namespace oxc::c;

OXC_BIND_LIST_UNDERLYING(ListBuffer, ListBuffer_freeUnderlying(&l, &a))

//The cooperative matrix words of a SPIR-V binary, read off the instruction stream: a MulAdd's signed component mask and
// a load's memory layout, which compile the same whichever they are.

struct CoopMatWords {
	U32 mulAdds;
	U32 signedMulAdds;      //Of them, the ones with the mask 0xF
	U32 rowLoads;
	U32 columnLoads;
};

static U32 Test_spirvWord(Buffer spirv, U64 index) {

	U32 word = 0;

	if(index * 4 + 4 <= Buffer_length(spirv))
		Buffer_memcpy(Buffer_createRef(&word, sizeof(word)), Buffer_createRefConst(spirv.ptr + index * 4, 4));

	return word;
}

//The value of the OpConstant (43) with this result id, U32_MAX if there is none

static U32 Test_spirvConstant(Buffer spirv, U32 id) {

	const U64 words = Buffer_length(spirv) / 4;

	for(U64 at = 5; at < words; ) {

		const U32 head = Test_spirvWord(spirv, at);
		const U32 count = head >> 16, op = head & 0xFFFF;

		if(!count)
			break;

		if(op == 43 && count >= 4 && Test_spirvWord(spirv, at + 2) == id)
			return Test_spirvWord(spirv, at + 3);

		at += count;
	}

	return U32_MAX;
}

static CoopMatWords Test_spirvCoopMatWords(Buffer spirv) {

	CoopMatWords result = {};
	const U64 words = Buffer_length(spirv) / 4;

	for(U64 at = 5; at < words; ) {

		const U32 head = Test_spirvWord(spirv, at);
		const U32 count = head >> 16, op = head & 0xFFFF;

		if(!count)
			break;

		if(op == 4459 && count >= 7) {
			++result.mulAdds;
			result.signedMulAdds += Test_spirvWord(spirv, at + count - 1) == 0xF;
		}

		if(op == 4457 && count >= 5) {

			const U32 layout = Test_spirvConstant(spirv, Test_spirvWord(spirv, at + 4));

			result.rowLoads += layout == 0;
			result.columnLoads += layout == 1;
		}

		at += count;
	}

	return result;
}

extern "C" void Test_shaderCompilerFeaturesCoopMat(Test *t) {

	Test_setModule(t, "Compiler features");

	const Allocator *alloc = t->alloc;
	Error err = Error_none();

	//The F32 accumulator shape on both backends: each compiles, round trips and carries ESHExtension_CoopMat,
	// never dormant.

	static const struct { U8 mode; const C8 *name; } backends[] = {
		{ EGfxBinaryType_SPIRV, "spirv" },
		{ EGfxBinaryType_DXIL,  "dxil"  }
	};

	const C8 *coopMatF32 = "features/coop_mat_f32.hlsl";

	for(U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

		oxc::List<ListBuffer> out(*alloc);
		oxc::SHFile file(*alloc);
		oxc::String label(*alloc);

		const Bool compiled = compileFileShader(alloc, coopMatF32, backends[b].mode, true, false, &out.handle(), &err);
		const Bool hasBinary = compiled && out.size() == 1 && Buffer_length(out[0]);
		const c::SHFile &shFile = file.handle();

		const Bool reflected =
			hasBinary && readOiSH(alloc, out[0], &file.handle(), &err) &&
			shFile.binaries.length >= 1 &&
			(shFile.binaries.ptr[0].identifier.extensions & ESHExtension_CoopMat) &&
			!(shFile.binaries.ptr[0].dormantExtensions & ESHExtension_CoopMat) &&
			oiSHRoundtrips(alloc, out[0], &err);

		if(!reflected)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		const Bool named = label.format(&err, "%s (%s)", coopMatF32, backends[b].name);

		Test_assert(t, named ? label.data() : coopMatF32, reflected);
		err = Error_none();
	}

	//The int8 and 8 row cooperative matrix shapes, SPIR-V alone: each carries CoopMat used and I8, the binary's
	// cooperative matrix words are the shape's, and it round trips.

	{
		//Per entry: whether it declares I8, then how many MulAdds carry the signed mask 0xF, and the loads of each layout
		// (f32: A row, B column; i8: A and the accumulator row, B column; m8: three row, two column)

		static const struct { const C8 *file; Bool i8; U32 signedMulAdds, rowLoads, columnLoads; } coopMatFiles[] = {
			{ "features/coop_mat_f32.hlsl", false, 0, 1, 1 },
			{ "features/coop_mat_i8.hlsl",  true,  1, 2, 1 },
			{ "features/coop_mat_m8.hlsl",  true,  1, 3, 2 }
		};

		for(U64 i = 0; i < sizeof(coopMatFiles) / sizeof(coopMatFiles[0]); ++i) {

			oxc::List<ListBuffer> out(*alloc);
			oxc::SHFile file(*alloc);
			oxc::String label(*alloc);

			const C8 *path = coopMatFiles[i].file;
			const Bool read =
				compileFileShader(alloc, path, EGfxBinaryType_SPIRV, true, false, &out.handle(), &err) &&
				out.size() == 1 && readOiSH(alloc, out[0], &file.handle(), &err);

			const c::SHFile &shFile = file.handle();

			const Bool carried =
				read && shFile.binaries.length == 1 &&
				(shFile.binaries.ptr[0].identifier.extensions & ESHExtension_CoopMat) &&
				!(shFile.binaries.ptr[0].dormantExtensions & ESHExtension_CoopMat) &&
				(!coopMatFiles[i].i8 || (shFile.binaries.ptr[0].identifier.extensions2 & ESHExtension2_I8)) &&
				(!coopMatFiles[i].i8 || !(shFile.binaries.ptr[0].dormantExtensions2 & ESHExtension2_I8)) &&
				oiSHRoundtrips(alloc, out[0], &err);

			if(!carried)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			const Bool carriedNamed = label.format(&err, "%s carries CoopMat (and I8) (spirv)", path);
			Test_assert(t, carriedNamed ? label.data() : path, carried);

			const CoopMatWords words =
				carried ? Test_spirvCoopMatWords(shFile.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV]) : CoopMatWords{};

			if(carried)
				Log_debugLn(
					alloc, "%s: %" PRIu32 " MulAdd (%" PRIu32 " signed), %" PRIu32 " row and %" PRIu32 " column loads",
					coopMatFiles[i].file, words.mulAdds, words.signedMulAdds, words.rowLoads, words.columnLoads
				);

			const Bool layoutNamed = label.format(&err, "%s MulAdd masks and load layouts (spirv)", path);

			Test_assert(t, layoutNamed ? label.data() : path,
				carried && words.mulAdds && words.signedMulAdds == coopMatFiles[i].signedMulAdds &&
				words.rowLoads == coopMatFiles[i].rowLoads && words.columnLoads == coopMatFiles[i].columnLoads
			);

			err = Error_none();
		}
	}
}
