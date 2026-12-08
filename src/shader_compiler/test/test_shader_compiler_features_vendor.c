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

//shader_compiler/test/test_shader_compiler_features_vendor.c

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

void Test_shaderCompilerFeaturesVendor(Test *t) {

	Test_setModule(t, "Compiler features: vendor");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	//A binary restricted to some vendors sees __OXC_VENDOR_<X> for exactly those, and a binary for any vendor sees none.
	//The shaders refuse to compile on the wrong macros, so a compile that succeeds is the check; the last one demands a
	// macro of a binary for any vendor, which has to be refused.

	{
		static const C8 *vendorShaders[4] = {

			"#ifndef __OXC_PREPROCESS\n"
			"\t#if !defined(__OXC_VENDOR_NV) || defined(__OXC_VENDOR_AMD) || defined(__OXC_VENDOR_QCOM)\n"
			"\t\t#error expected exactly NV\n\t#endif\n#endif\n"
			"RWStructuredBuffer<uint> buf;\n[[oxc::vendor(\"NV\")]]\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = id.x;\n}\n",

			"#ifndef __OXC_PREPROCESS\n"
			"\t#if !defined(__OXC_VENDOR_NV) || !defined(__OXC_VENDOR_AMD) || defined(__OXC_VENDOR_QCOM)\n"
			"\t\t#error expected exactly NV and AMD\n\t#endif\n#endif\n"
			"RWStructuredBuffer<uint> buf;\n[[oxc::vendor(\"NV\", \"AMD\")]]\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = id.x;\n}\n",

			"#ifndef __OXC_PREPROCESS\n"
			"\t#if defined(__OXC_VENDOR_NV) || defined(__OXC_VENDOR_AMD) || defined(__OXC_VENDOR_QCOM)\n"
			"\t\t#error expected no vendor macro\n\t#endif\n#endif\n"
			"RWStructuredBuffer<uint> buf;\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = id.x;\n}\n",

			"#ifndef __OXC_PREPROCESS\n"
			"\t#ifndef __OXC_VENDOR_NV\n\t\t#error a binary for any vendor has no vendor macro\n\t#endif\n#endif\n"
			"RWStructuredBuffer<uint> buf;\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = id.x;\n}\n"
		};

		static const C8 *names[4] = {
			"restricted to NV sees only NV", "restricted to NV and AMD sees both", "any vendor sees no macro",
			"any vendor lacks NV (refused)"
		};

		for (U8 type = 0; type < EGfxBinaryType_Count; ++type)
			for (U64 i = 0; i < 4; ++i) {

				ListBuffer out = (ListBuffer) { 0 };
				Error vendorErr = Error_none();

				const Bool compiled = compileInlineShaders(
					alloc, &vendorShaders[i], 1, type, 1, "vendor_macro", false, &out, &vendorErr
				);

				CharString label = CharString_createNull();

				if (!CharString_format(alloc, &label, &err, "%s (%s)", names[i], EGfxBinaryType_names[type]))
					label = CharString_createRefCStrConst(names[i]);

				Test_assert(t, label.ptr, i == 3 ? !compiled : compiled);

				CharString_free(&label, alloc);
				ListBuffer_freeUnderlying(&out, alloc);
			}
	}

	//The vendor of a vendor DXIL extension (ShaderClock) is linked as a uniform, which has to fold the other vendor's
	// intrinsics away: a binary still using another vendor's intrinsic UAV is refused.
	//The twin reaches the AMD UAV under the vendor uniform only, so every binary keeps what its own vendor reads.

	{
		static const C8 *uavShaders[2] = {

			"RWStructuredBuffer<uint> buf;\n"
			"#include \"@extension.ShaderClock.hlsli\"\n"
			"[[oxc::extension(\"ShaderClockDevice\")]]\n[[oxc::model(\"6.5\")]]\n"
			"[shader(\"compute\")]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n"
			"\tuint r;\n\tAmdExtD3DShaderIntrinsicsUAV.InterlockedCompareExchange(0, 0, 0, r);\n\tbuf[id.x] = r;\n}\n",

			"RWStructuredBuffer<uint> buf;\n"
			"#include \"@extension.ShaderClock.hlsli\"\n"
			"[[oxc::extension(\"ShaderClockDevice\")]]\n[[oxc::model(\"6.5\")]]\n"
			"[shader(\"compute\")]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n"
			"\tuint r = 0;\n"
			"#ifdef $$_oxcVendor\n\tif($$_oxcVendor == 1)\n"
			"\t\tAmdExtD3DShaderIntrinsicsUAV.InterlockedCompareExchange(0, 0, 0, r);\n#endif\n"
			"\tbuf[id.x] = r;\n}\n"
		};

		for (U64 i = 0; i < 2; ++i) {

			ListBuffer out = (ListBuffer) { 0 };
			Error uavErr = Error_none();

			const Bool compiled = compileInlineShaders(
				alloc, &uavShaders[i], 1, EGfxBinaryType_DXIL, 1, "vendor_uav", false, &out, &uavErr
			);

			Test_assert(
				t, i ? "vendor binaries keep their own UAV only (dxil)" : "binary with another vendor's UAV is refused (dxil)",
				i ? compiled : !compiled
			);

			ListBuffer_freeUnderlying(&out, alloc);
		}
	}
}
