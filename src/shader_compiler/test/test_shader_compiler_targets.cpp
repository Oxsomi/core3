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

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "shader_compiler/compiler.h"
	#include "formats/gfx_util/gfx_util.h"
	#include "test_shader_compiler_shared.h"
}}

OXC_BIND_LIST_UNDERLYING(ListCharString, ListCharString_freeUnderlying(&l, &a))
OXC_BIND_LIST(ListU8)

using namespace oxc::c;

extern "C" void Test_shaderCompilerTargets(Test *t) {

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
}
