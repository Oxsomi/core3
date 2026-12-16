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

//shader_compiler/test/test_shader_compiler_job_error.cpp

#include "formats/oiSH.hpp"
#include "types/base/error.hpp"

namespace oxc { namespace c {
	extern "C" {
		#include "test_shader_compiler_shared.h"
	}

	#include "types/container/list_basic_types.h"
}}

using namespace oxc::c;

static const C8 *const shaderCompute =
	"RWStructuredBuffer<float> b;\n"
	"[[oxc::stage(\"compute\")]]\n[numthreads(4,4,1)]\n"
	"void main(uint2 i : SV_DispatchThreadID) { b[i.x + i.y] = (float)(i.x * i.y); }\n";

static const C8 *const shaderBroken = "this is not valid HLSL !!! void main(( {\n";

extern "C" void Test_shaderCompilerJobError(Test *t) {

	const struct {
		const C8 *name;
		U32 broken;
		Bool capture;
	} rows[] = {
		{ "failedJobFirst", 0, true },
		{ "failedJobLast",  1, true },
		{ "nullErrorSink",  0, false }
	};

	for(const auto &row : rows) {

		const C8 *src[2] = { shaderCompute, shaderCompute };
		src[row.broken] = shaderBroken;

		ListBuffer out = {};
		auto err = oxc::Error::none();
		const Bool ok = compileInlineShaders(
			t->alloc, src, 2, EGfxBinaryType_SPIRV, 1, "job_error", false, &out, row.capture ? &err : nullptr
		);

		Test_setModule(t, row.name);
		Test_assert(t, "job failed", !ok);

		if(row.capture) {
			Test_assert(t, "error kind", err.genericError == EGenericError_InvalidState);
			Test_assert(t, "parameter", !err.paramId);
			Test_assert(t, "subcode", !err.errorSubId);
		}

		if(Test_assert(t, "both output slots", out.length == 2 && out.ptr)) {

			const Buffer good = out.ptr[1 - row.broken];
			oxc::SHFile sh(*t->alloc);
			auto readErr = oxc::Error::none();

			Test_assert(t, "failed output empty", !Buffer_length(out.ptr[row.broken]));

			if(Test_assert(t, "sibling output", Buffer_length(good)))
				if(Test_assert(t, "sibling readable", readOiSH(t->alloc, good, &sh.handle(), &readErr)))
					Test_assert(t, "sibling entry", sh.handle().entries.length);
		}

		ListBuffer_freeUnderlying(&out, t->alloc);
	}
}
