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

//shader_compiler/test/test_shader_compiler_features_bindless.c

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

void Test_shaderCompilerFeaturesBindless(Test *t) {

	Test_setModule(t, "Compiler features: bindless");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	//--- Full bindless (DescriptorHeap): active vs dormant + register reflection, on both backends ---
	//The features table already asserts the used shader reflects the bit; this block additionally asserts
	// 1) using the heaps does NOT mark the extension dormant (native detection sees the usage),
	// 2) heap accesses create no named register entries (full bindless bypasses the binding table),
	// 3) declaring the extension without using it DOES mark it dormant (native detection on both backends).

	for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		CharString label = CharString_createNull();

		//Used: active extension; the only register is the normally bound output UAV (heap accesses create none)

		Bool usedOk =
			compileFileShader(alloc, "features/descriptor_heap.hlsl", backends[b].mode, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length >= 1 &&
			(shFile.binaries.ptr[0].identifier.extensions & ESHExtension_DescriptorHeap) &&
			!(shFile.binaries.ptr[0].dormantExtensions & ESHExtension_DescriptorHeap) &&
			shFile.binaries.ptr[0].registers.length == 1;

		if (!usedOk)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		if (!CharString_format(alloc, &label, &err, "descriptor heap used stays active (%s)", backends[b].name))
			label = CharString_createRefCStrConst("descriptor heap used stays active");

		Test_assert(t, label.ptr, usedOk);

		CharString_free(&label, alloc);
		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();

		//Declared but unused: demoted to dormant by native detection on DXIL (no requires flags emitted).
		//On SPIRV the heap mode declares the DescriptorHeapEXT capability even without a heap access,
		// so the binary genuinely requires the feature and the extension stays active there.

		Bool expectDormant = backends[b].mode == EGfxBinaryType_DXIL;

		Bool unusedOk =
			compileFileShader(alloc, "features/descriptor_heap_unused.hlsl", backends[b].mode, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length >= 1 &&
			(shFile.binaries.ptr[0].identifier.extensions & ESHExtension_DescriptorHeap) &&
			!(shFile.binaries.ptr[0].dormantExtensions & ESHExtension_DescriptorHeap) == !expectDormant;

		if (!unusedOk)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		if (!CharString_format(alloc, &label, &err, "descriptor heap unused goes dormant (%s)", backends[b].name))
			label = CharString_createRefCStrConst("descriptor heap unused goes dormant");

		Test_assert(t, label.ptr, unusedOk);

		CharString_free(&label, alloc);
		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//--- keep-all (--keep-registers): unused resources stay bound and reflected, on both backends ---
	//The keep-registers shader declares three used and six unused resources across every register class.
	//Without keep-all the six unused ones must be stripped from reflection; with keep-all all nine must be
	// present by name (DXIL -fhlsl-unused-resource-bindings=keep-all, SPIRV keep-all + -fspv-preserve-bindings).

	for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b)
		for (U64 keep = 0; keep < 2; ++keep) {

			static const C8 *usedNames[]   = { "usedTex", "usedSamp", "usedOut" };
			static const C8 *unusedNames[] = { "unusedTex", "unusedTexArr", "unusedSB", "unusedSamp", "unusedUAV" };

			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			CharString label = CharString_createNull();

			Bool ok =
				compileFileShader(alloc, "features/keep_registers.hlsl", backends[b].mode, true, (Bool) keep, &out, &err) &&
				out.length == 1 && Buffer_length(out.ptr[0]) &&
				readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length >= 1 &&
				oiSHRoundtrips(alloc, out.ptr[0], &err);

			if (ok) {

				const ListSHRegisterRuntime *regs = &shFile.binaries.ptr[0].registers;

				Bool hasName[sizeof(usedNames) / sizeof(usedNames[0]) + sizeof(unusedNames) / sizeof(unusedNames[0])] = { 0 };

				for (U64 i = 0; i < regs->length; ++i)
					for (U64 j = 0; j < sizeof(hasName) / sizeof(hasName[0]); ++j) {

						const C8 *name = j < 3 ? usedNames[j] : unusedNames[j - 3];

						if (CharString_equalsCStringSensitive(&regs->ptr[i].name, name))
							hasName[j] = true;
					}

				for (U64 j = 0; j < 3; ++j)                    //Used resources always reflect
					ok &= hasName[j];

				for (U64 j = 3; j < sizeof(hasName) / sizeof(hasName[0]); ++j)
					ok &= keep ? hasName[j] : !hasName[j];     //Unused only reflect under keep-all
			}

			if (!ok)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(
				alloc, &label, &err, "keep registers %s (%s)", keep ? "keeps unused" : "strips unused", backends[b].name
			))
				label = CharString_createRefCStrConst("keep registers");

			Test_assert(t, label.ptr, ok);

			CharString_free(&label, alloc);
			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}

	//--- A register only a uniform-dead branch reads is unused for that backend, though it may stay listed ---

	for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		CharString label = CharString_createNull();

		Bool ok =
			compileFileShader(alloc, "features/dead_uniform_register.hlsl", backends[b].mode, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length == 2;

		//Each binary is one READ_EXTRA value: deadRead is used exactly where it is true.

		for (U64 j = 0; ok && j < shFile.binaries.length; ++j) {

			const SHBinaryIdentifier *id = &shFile.binaries.ptr[j].identifier;

			if (id->uniforms.length != 1) {
				ok = false;
				break;
			}

			Bool readExtra = id->uniformData.ptr[id->uniforms.ptr[0].dataOffset] != 0;

			const ListSHRegisterRuntime *regs = &shFile.binaries.ptr[j].registers;
			Bool usedOutUsed = false, deadReadUsed = false;

			for (U64 i = 0; i < regs->length; ++i) {

				Bool used = (regs->ptr[i].reg.isUsedFlag >> backends[b].mode) & 1;

				if (CharString_equalsCStringSensitive(&regs->ptr[i].name, "usedOut"))
					usedOutUsed = used;

				if (CharString_equalsCStringSensitive(&regs->ptr[i].name, "deadRead"))
					deadReadUsed = used;
			}

			ok &= usedOutUsed && deadReadUsed == readExtra;
		}

		if (!ok)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		if (!CharString_format(alloc, &label, &err, "uniform-dead register reads as unused (%s)", backends[b].name))
			label = CharString_createRefCStrConst("uniform-dead register reads as unused");

		Test_assert(t, label.ptr, ok);

		CharString_free(&label, alloc);
		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//--- Under --keep-registers, a register only a uniform-dead branch reads stays listed in every binary ---

	for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		CharString label = CharString_createNull();

		Bool ok =
			compileFileShader(alloc, "features/dead_uniform_register.hlsl", backends[b].mode, true, true, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length == 2;

		for (U64 j = 0; ok && j < shFile.binaries.length; ++j) {

			const SHBinaryInfo *bin = &shFile.binaries.ptr[j];
			const SHBinaryIdentifier *id = &bin->identifier;

			if (id->uniforms.length != 1) {
				ok = false;
				break;
			}

			Bool readExtra = id->uniformData.ptr[id->uniforms.ptr[0].dataOffset] != 0;
			Bool listed = false, used = false;

			for (U64 i = 0; i < bin->registers.length; ++i)
				if (CharString_equalsCStringSensitive(&bin->registers.ptr[i].name, "deadRead")) {
					listed = true;
					used = (bin->registers.ptr[i].reg.isUsedFlag >> backends[b].mode) & 1;
				}

			ok &= listed && used == readExtra;
		}

		if (!ok)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		if (!CharString_format(alloc, &label, &err, "uniform-dead register kept by keep registers (%s)", backends[b].name))
			label = CharString_createRefCStrConst("uniform-dead register kept by keep registers");

		Test_assert(t, label.ptr, ok);

		CharString_free(&label, alloc);
		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}
}
