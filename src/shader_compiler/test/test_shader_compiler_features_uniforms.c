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

//shader_compiler/test/test_shader_compiler_features_uniforms.c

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

void Test_shaderCompilerFeaturesUniforms(Test *t) {

	Test_setModule(t, "Compiler features: uniforms");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	//One extension line declaring what any row uses: each row's binary keeps active only the extensions its specialized
	// code uses, so a row runs on a device without the others.
	//The row's USE picks that extension, 0 none; DXIL can't tell SubgroupArithmetic is unused, so it stays active there.

	{
		const ESHExtension used[] = {
			ESHExtension_None,
			ESHExtension_16BitTypes,
			ESHExtension_F64,
			ESHExtension_I64,
			ESHExtension_SubgroupArithmetic,
			ESHExtension_SubgroupOperations
		};

		const C8 *file = "features/uniform_row_demotion.hlsl";

		for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			CharString label = CharString_createNull();

			const Bool isDxil = backends[b].mode == EGfxBinaryType_DXIL;
			const ESHExtension undetected = isDxil ? ESHExtension_SubgroupArithmetic : ESHExtension_None;

			Bool ok =
				compileFileShader(alloc, file, backends[b].mode, true, false, &out, &err) &&
				out.length == 1 && readOiSH(alloc, out.ptr[0], &shFile, &err) &&
				shFile.binaries.length == sizeof(used) / sizeof(used[0]);

			for (U64 i = 0; ok && i < shFile.binaries.length; ++i) {

				const SHBinaryInfo *bin = &shFile.binaries.ptr[i];
				const SHBinaryIdentifier *id = &bin->identifier;

				if (id->uniforms.length != 1) {
					ok = false;
					break;
				}

				const U32 use = Buffer_readU32(ListU8_bufferConst(id->uniformData), id->uniforms.ptr[0].dataOffset, NULL, NULL);

				if (use >= sizeof(used) / sizeof(used[0])) {
					ok = false;
					break;
				}

				ESHExtension expected = (ESHExtension) (used[use] | undetected);

				//DXIL has one flag for every wave operation, which is SubgroupOperations

				if(isDxil && used[use] == ESHExtension_SubgroupArithmetic)
					expected = (ESHExtension) (expected | ESHExtension_SubgroupOperations);

				ok &= (ESHExtension) (id->extensions & ~bin->dormantExtensions) == expected;
			}

			if (!ok)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(alloc, &label, &err, "uniform rows demote what they don't use (%s)", backends[b].name))
				label = CharString_createRefCStrConst("uniform rows demote what they don't use");

			Test_assert(t, label.ptr, ok);

			CharString_free(&label, alloc);
			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}
	}

	//--- Every scalar uniform type keeps its value: as stored in the oiSH, and as the constant its binary holds ---
	//Each uniform is stored back as a word (the uniform values shader), so the constant is that word: DXIL prints it
	//as a signed i32 store operand, the undef after it the store's unused lanes, and SPIRV as a uint or int constant,
	//whichever the optimizer folded it to, or for a float as the float a bitcast it didn't fold reads.

	{
		static const struct { const C8 *name; const C8 *value; U32 word; const C8 *spirvFloat; } values[] = {
			{ "big", "300",         300,        NULL },
			{ "neg", "-70000",      0xFFFEEE90, NULL },
			{ "f",   "0.123456789", 0x3DFCD6EA, "OpConstant %float 0.123456791" },
			{ "s16", "-2",          0xFFFFFFFE, NULL },
			{ "s8",  "-1",          0xFFFFFFFF, NULL },
			{ "h",   "1.5",         0x3FC00000, "OpConstant %float 1.5" },
			{ "u16", "65535",       65535,      NULL },
			{ "u8",  "255",         255,        NULL },
			{ "b",   "true",        7,          NULL }
		};

		for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			Compiler comp = (Compiler) { 0 };
			CharString disasm = CharString_createNull();
			CharString label = CharString_createNull();
			Bool created = false;

			//One binary for each extension line: SPIRV builds its spec constants with and without 16 bit types.

			Bool ok =
				compileFileShader(alloc, "features/uniform_values.hlsl", backends[b].mode, true, false, &out, &err) &&
				out.length == 1 && Buffer_length(out.ptr[0]) &&
				readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length == 2 &&
				(created = Compiler_create(alloc, &comp, &err)) != false;

			for (U64 j = 0; ok && j < shFile.binaries.length; ++j) {

				const SHBinaryInfo *bin = &shFile.binaries.ptr[j];
				const SHBinaryIdentifier *id = &bin->identifier;

				ok = id->uniforms.length == sizeof(values) / sizeof(values[0]) &&
					Compiler_disassemble(&comp, backends[b].mode, bin->binaries[backends[b].mode], alloc, &disasm, &err);

				for (U64 v = 0; ok && v < sizeof(values) / sizeof(values[0]); ++v) {

					U64 u = 0;

					for (; u < id->uniforms.length; ++u)
						if (CharString_equalsCStringSensitive(&id->uniforms.ptr[u].name, values[v].name))
							break;

					if (u == id->uniforms.length) {
						ok = false;
						break;
					}

					const TypeId typeId = ETypeId_arr[id->uniforms.ptr[u].typeIdShort];
					const U64 len = ETypeId_getBytes(typeId);
					const U16 at = id->uniforms.ptr[u].dataOffset;
					SHValue stored = (SHValue) { 0 }, expected = (SHValue) { 0 };

					ok = (U64) at + len <= id->uniformData.length &&
						SHValue_parse(CharString_createRefCStrConst(values[v].value), typeId, &expected, &err);

					if (ok)
						Buffer_memcpy(
							Buffer_createRef(&stored, sizeof(stored)), Buffer_createRefConst(id->uniformData.ptr + at, len)
						);

					ok = ok && SHValue_equals(&stored, &expected, typeId);

					if (backends[b].mode == EGfxBinaryType_DXIL)
						ok = ok && Test_disasmHasNumber(&disasm, "i32 ", (I32) values[v].word, ", i32 undef", alloc);

					else ok = ok && (
						Test_disasmHasNumber(&disasm, "OpConstant %uint ", values[v].word, "", alloc) ||
						Test_disasmHasNumber(&disasm, "OpConstant %int ", (I32) values[v].word, "", alloc) ||
						(values[v].spirvFloat && Test_disasmHasToken(&disasm, values[v].spirvFloat))
					);

					if (!ok)
						Log_debugLn(alloc, "uniform %s = %s isn't kept in binary %" PRIu64, values[v].name, values[v].value, j);
				}

				CharString_free(&disasm, alloc);
			}

			if (!ok)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(alloc, &label, &err, "uniform values kept (%s)", backends[b].name))
				label = CharString_createRefCStrConst("uniform values kept");

			Test_assert(t, label.ptr, ok);

			CharString_free(&label, alloc);
			CharString_free(&disasm, alloc);

			if (created)
				Compiler_free(&comp, alloc);

			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}
	}

	//--- Disassembly: a compiled SPIRV binary round-trips to non-empty, plausible SPIRV text ---

	{
		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		Compiler comp = (Compiler) { 0 };
		CharString disasm = CharString_createNull();
		Bool created = false;

		Bool ok =
			compileFileShader(alloc, "features/i64.hlsl", EGfxBinaryType_SPIRV, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length >= 1;

		if (ok && Compiler_create(alloc, &comp, &err)) {

			created = true;
			Buffer spirv = shFile.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV];

			Bool disOk =
				Buffer_length(spirv) &&
				Compiler_disassemble(&comp, EGfxBinaryType_SPIRV, spirv, alloc, &disasm, &err) &&
				CharString_length(disasm) > 0;

			//SPIRV disassembly (SPIRV-Tools) always contains an entrypoint op
			CharString needle = CharString_createRefCStrConst("OpEntryPoint");
			Bool looksLikeSpirv = disOk && CharString_containsStringSensitive(&disasm, &needle, 0, 0);

			Test_assert(t, "SPIRV disassembly is valid", looksLikeSpirv);
		}

		else Test_assert(t, "SPIRV disassembly is valid", false);

		CharString_free(&disasm, alloc);
		if (created)
			Compiler_free(&comp, alloc);
		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//--- The micromap execution mode lands on the entry that asks for it, not on the library's last entry ---
	//DXC used to attach an execution mode set from a helper to the last entry of a library; mainClear is that entry.

	{
		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		Compiler comp = (Compiler) { 0 };
		CharString disasm = CharString_createNull();
		Bool created = false;

		Bool ok =
			compileFileShader(
				alloc, "features/ray_micromap_opacity_modes_compute.hlsl", EGfxBinaryType_SPIRV, true, false, &out, &err
			) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length >= 1 &&
			Compiler_create(alloc, &comp, &err);

		created = ok;

		for (U64 j = 0; ok && j < shFile.binaries.length; ++j) {

			ok =
				Compiler_disassemble(
					&comp, EGfxBinaryType_SPIRV, shFile.binaries.ptr[j].binaries[EGfxBinaryType_SPIRV], alloc, &disasm, &err
				) &&
				Test_spirvEntryHasMode(&disasm, "mainTrace", "OpacityMicromapIdKHR", alloc) &&
				!Test_spirvEntryHasMode(&disasm, "mainClear", "OpacityMicromapIdKHR", alloc);

			CharString_free(&disasm, alloc);
		}

		Test_assert(t, "micromap execution mode on its own entry (spirv)", ok);

		if (created)
			Compiler_free(&comp, alloc);

		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//[WaveSize] in both forms, read off the source by the parse: the SPIR-V entry carries it as the DXIL one does, though
	// SPIR-V can't hold it (a Vulkan pipeline asks for it), so a package of SPIR-V alone keeps it, and the two combine.

	static const struct { const C8 *file; U16 waveSize; } waves[] = {
		{ "features/wave_size.hlsl",            0x0006 },   //32 lanes required
		{ "features/wave_size_range.hlsl",      0x6750 },   //16 to 64 lanes, preferring 32
		{ "features/wave_size_expression.hlsl", 0x6750 }    //the same, from an enum, a constant and a macro
	};

	for (U64 i = 0; i < sizeof(waves) / sizeof(waves[0]); ++i) {

		ListBuffer dxil = (ListBuffer) { 0 }, spirv = (ListBuffer) { 0 };
		SHFile dxilFile = (SHFile) { 0 }, spirvFile = (SHFile) { 0 }, combined = (SHFile) { 0 };
		Buffer written = Buffer_createNull();
		CharString label = CharString_createNull();

		const Bool ok =
			compileFileShader(alloc, waves[i].file, EGfxBinaryType_DXIL, true, false, &dxil, &err) &&
			compileFileShader(alloc, waves[i].file, EGfxBinaryType_SPIRV, true, false, &spirv, &err) &&
			dxil.length == 1 && spirv.length == 1 &&
			readOiSH(alloc, dxil.ptr[0], &dxilFile, &err) && readOiSH(alloc, spirv.ptr[0], &spirvFile, &err) &&
			dxilFile.entries.length == 1 && spirvFile.entries.length == 1 &&
			SHFile_combine(&dxilFile, &spirvFile, alloc, &combined, &err) && combined.entries.length == 1 &&
			writeOiSH(alloc, &combined, &written, &err) && oiSHRoundtrips(alloc, written, &err);

		if (!ok)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		const Bool reflected =
			ok &&
			dxilFile.entries.ptr[0].waveSize == waves[i].waveSize &&
			spirvFile.entries.ptr[0].waveSize == waves[i].waveSize &&
			combined.entries.ptr[0].waveSize == waves[i].waveSize;

		if (!CharString_format(alloc, &label, &err, "%s (dxil, spirv, combined)", waves[i].file))
			label = CharString_createRefCStrConst(waves[i].file);

		Test_assert(t, label.ptr, reflected);

		CharString_free(&label, alloc);
		Buffer_free(&written, alloc);
		SHFile_free(&combined, alloc);
		SHFile_free(&spirvFile, alloc);
		SHFile_free(&dxilFile, alloc);
		ListBuffer_freeUnderlying(&spirv, alloc);
		ListBuffer_freeUnderlying(&dxil, alloc);
		err = Error_none();
	}
}
