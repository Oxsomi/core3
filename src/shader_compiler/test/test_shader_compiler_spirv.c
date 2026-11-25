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

//shader_compiler/test/test_shader_compiler_spirv.c

#include "test_shader_compiler_shared.h"
#include "shader_compiler/compiler.h"

void Test_shaderCompilerSpirvVersion(Test *t) {

	Test_setModule(t, "Compiler SPIR-V version");

	//What a shader's features need

	Test_assert(t, "plain is 1.3", Compiler_requiredSpirvVersion(ESHExtension_None, false, false) == ESpirvVersion_1_3);
	Test_assert(t, "I64 is 1.3", Compiler_requiredSpirvVersion(ESHExtension_I64, false, false) == ESpirvVersion_1_3);
	Test_assert(t, "rt stage is 1.4", Compiler_requiredSpirvVersion(ESHExtension_None, true, false) == ESpirvVersion_1_4);
	Test_assert(t, "mesh or task is 1.4", Compiler_requiredSpirvVersion(ESHExtension_None, false, true) == ESpirvVersion_1_4);

	Test_assert(
		t, "ray query is 1.4", Compiler_requiredSpirvVersion(ESHExtension_RayQuery, false, false) == ESpirvVersion_1_4
	);

	static const ESHExtension needs16[] = {
		ESHExtension_CoopVec, ESHExtension_CoopMat, ESHExtension_CoopFP8, ESHExtension_CoopVecTraining,
		ESHExtension_DescriptorHeap
	};

	Bool all16 = true;

	for(U64 i = 0; i < sizeof(needs16) / sizeof(needs16[0]); ++i)
		all16 = all16 && Compiler_requiredSpirvVersion(needs16[i], false, false) == ESpirvVersion_1_6;

	Test_assert(t, "cooperative vectors and matrices and descriptor heaps are 1.6", all16);

	Test_assert(
		t, "descriptor heap in a raytracing stage is 1.6",
		Compiler_requiredSpirvVersion(ESHExtension_DescriptorHeap, true, false) == ESpirvVersion_1_6
	);

	//Raised to the version of the module the shader is part of

	Test_assert(t, "1.3 module keeps 1.3", Compiler_moduleSpirvVersion(ESpirvVersion_1_3, 0x00010300) == ESpirvVersion_1_3);
	Test_assert(t, "1.4 module raises 1.3", Compiler_moduleSpirvVersion(ESpirvVersion_1_3, 0x00010400) == ESpirvVersion_1_4);
	Test_assert(t, "1.4 module keeps 1.6", Compiler_moduleSpirvVersion(ESpirvVersion_1_6, 0x00010400) == ESpirvVersion_1_6);
	Test_assert(t, "1.3 module keeps 1.4", Compiler_moduleSpirvVersion(ESpirvVersion_1_4, 0x00010300) == ESpirvVersion_1_4);
	Test_assert(t, "1.5 module is 1.6", Compiler_moduleSpirvVersion(ESpirvVersion_1_3, 0x00010500) == ESpirvVersion_1_6);
	Test_assert(t, "1.6 module raises 1.4", Compiler_moduleSpirvVersion(ESpirvVersion_1_4, 0x00010600) == ESpirvVersion_1_6);
}
