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

//shader_compiler/test/test_shader_compiler_features_clock.c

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

void Test_shaderCompilerFeaturesClock(Test *t) {

	Test_setModule(t, "Compiler features: clock");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	//The annotated twin compiles, so the refusal is the missing declaration's.
	//The twins include the ShaderClock header and call its raw op: the oxc::ReadClock helpers exist only
	// where a scope is declared, and the bare twin must fail on the capability, not on a missing helper.

	{
		static const struct {
			const C8 *file, *name;
			const C8 *declaration, *call;
		} spirvOnly[] = {
			{
				"features/shader_clock.hlsl", "ShaderClockSubgroup\", \"ShaderClockDevice",
				"#include \"@extension.ShaderClock.hlsli\"\n",
				"oxc::ReadClockKHR(oxc::MemoryScope_Subgroup).x"
			}
		};

		for (U64 i = 0; i < sizeof(spirvOnly) / sizeof(spirvOnly[0]); ++i) {

			ListBuffer out = (ListBuffer) { 0 };
			CharString label = CharString_createNull(), note = CharString_createNull(), src = CharString_createNull();

			//Compiles and round trips

			const Bool compiled = compileFileShader(alloc, spirvOnly[i].file, EGfxBinaryType_SPIRV, true, false, &out, &err);
			const Bool carried = compiled && out.length == 1 && oiSHRoundtrips(alloc, out.ptr[0], &err);

			if (!carried)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(alloc, &label, &err, "%s round trips (spirv)", spirvOnly[i].file))
				label = CharString_createRefCStrConst(spirvOnly[i].file);

			Test_assert(t, label.ptr, carried);

			CharString_free(&label, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();

			//Used inline with and without the declaration

			const Bool noted = CharString_format(alloc, &note, &err, "[[oxc::extension(\"%s\")]]\n", spirvOnly[i].name);

			const C8 *shell =
				"RWStructuredBuffer<uint> buf;\n%s%s[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n"
				"[numthreads(64, 1, 1)]\nvoid main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = %s;\n}\n";

			Bool declared = false, bare = false;

			for (U8 withNote = 0; withNote < 2; ++withNote) {

				const Bool formatted = noted && CharString_format(
					alloc, &src, &err, shell, spirvOnly[i].declaration, withNote ? note.ptr : "", spirvOnly[i].call
				);

				const Bool worked =
					formatted && compileInlineShaders(
						alloc, (const C8 *const*) &src.ptr, 1, EGfxBinaryType_SPIRV, 1, "inline", false, &out, &err
					);

				if (withNote)
					declared = worked;

				else bare = worked;

				CharString_free(&src, alloc);
				ListBuffer_freeUnderlying(&out, alloc);
				err = Error_none();
			}

			if (!CharString_format(alloc, &label, &err, "%s used with its extension compiles (spirv)", spirvOnly[i].file))
				label = CharString_createRefCStrConst(spirvOnly[i].file);

			Test_assert(t, label.ptr, declared);
			CharString_free(&label, alloc);

			if (!CharString_format(alloc, &label, &err, "%s used without its extension is refused (spirv)", spirvOnly[i].file))
				label = CharString_createRefCStrConst(spirvOnly[i].file);

			Test_assert(t, label.ptr, !bare);

			CharString_free(&label, alloc);
			CharString_free(&note, alloc);
			err = Error_none();
		}
	}

	//An entry with a vendor DXIL extension (ShaderClock) gets SPIR-V for any vendor and DXIL per vendor with a path.
	//The device scope has AMD and NVIDIA, the subgroup scope AMD alone.
	//Each binary carries its own extension bits.

	{
		static const struct {
			const C8 *file;
			ESHExtension2 ext;
			U8 hasNv;
		} clockFiles[2] = {
			{ "features/shader_clock_device.hlsl", ESHExtension2_ShaderClockDevice, 1 },
			{
				"features/shader_clock.hlsl",
				(ESHExtension2)(ESHExtension2_ShaderClockSubgroup | ESHExtension2_ShaderClockDevice), 0
			}
		};

		const U16 allVendors = ESHVendor_allMask(ESHVendor_Count);

		for (U64 i = 0; i < 2; ++i) {

			ListBuffer spv = (ListBuffer) { 0 }, dxil = (ListBuffer) { 0 };
			SHFile spvFile = (SHFile) { 0 }, dxilFile = (SHFile) { 0 }, combined = (SHFile) { 0 };
			Error clockErr = Error_none();

			Bool ok =
				compileFileShader(alloc, clockFiles[i].file, EGfxBinaryType_SPIRV, false, false, &spv, &clockErr) &&
				compileFileShader(alloc, clockFiles[i].file, EGfxBinaryType_DXIL, false, false, &dxil, &clockErr) &&
				spv.length == 1 && dxil.length == 1 &&
				readOiSH(alloc, spv.ptr[0], &spvFile, &clockErr) && readOiSH(alloc, dxil.ptr[0], &dxilFile, &clockErr) &&
				SHFile_combine(&spvFile, &dxilFile, alloc, &combined, &clockErr);

			U8 spirvs = 0, amds = 0, nvs = 0, others = 0;

			if (ok)
				for (U64 j = 0; j < combined.binaries.length; ++j) {

					const SHBinaryInfo *bin = &combined.binaries.ptr[j];
					const Bool hasSpirv = Buffer_length(bin->binaries[EGfxBinaryType_SPIRV]) != 0;
					const Bool hasDxil = Buffer_length(bin->binaries[EGfxBinaryType_DXIL]) != 0;

					if (bin->identifier.extensions2 != clockFiles[i].ext)
						++others;

					else if (hasSpirv && !hasDxil && bin->vendorMask == allVendors)
						++spirvs;

					else if (hasDxil && !hasSpirv && bin->vendorMask == (1 << ESHVendor_AMD))
						++amds;

					else if (hasDxil && !hasSpirv && bin->vendorMask == (1 << ESHVendor_NV))
						++nvs;

					else ++others;
				}

			ok = ok && spirvs == 1 && amds == 1 && nvs == clockFiles[i].hasNv && !others &&
				combined.entries.length == 1 && combined.entries.ptr[0].binaryIds.length == 2U + clockFiles[i].hasNv;

			if (!ok)
				Error_print(alloc, &clockErr, ELogLevel_Debug, ELogOptions_Default);

			Test_assert(
				t, clockFiles[i].hasNv ? "ShaderClockDevice: SPIR-V, AMD, NV DXIL" : "ShaderClock both: SPIR-V, AMD DXIL",
				ok
			);

			SHFile_free(&combined, alloc);
			SHFile_free(&spvFile, alloc);
			SHFile_free(&dxilFile, alloc);
			ListBuffer_freeUnderlying(&spv, alloc);
			ListBuffer_freeUnderlying(&dxil, alloc);
		}
	}
}
