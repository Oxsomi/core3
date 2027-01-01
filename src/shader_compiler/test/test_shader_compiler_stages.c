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

//shader_compiler/test/test_shader_compiler_stages.c

#include "test_shader_compiler_shared.h"
#include "shader_compiler/compiler.h"
#include "formats/oiSH/sh_entries.h"
#include "formats/oiSH/sh_file.h"
#include "platforms/platform.h"
#include "types/container/string.h"
#include "types/container/buffer.h"
#include "types/container/list_basic_types.h"
#include "types/container/log.h"
#include "types/base/string_read_helper.h"
#include "types/base/error.h"

//One shader per pipeline stage (from test/stages/), each a minimal-but-valid entrypoint for that stage.
//The case compiles it and asserts the reflected SHEntry carries the expected stage (SHEntry_stageName).
//Graphics + compute + mesh/task + raytracing (raygen/closesthit/anyhit/miss/intersection/callable) stages are covered.
//
//Most stages run on BOTH backends.
//The only remaining parked stage is inheritance
// (an upstream DXC SPIR-V assert on multi-base-class structs, unrelated to a specific stage).

#define ST_SPIRV (1 << EGfxBinaryType_SPIRV)
#define ST_DXIL  (1 << EGfxBinaryType_DXIL)
#define ST_BOTH  (ST_SPIRV | ST_DXIL)

typedef struct StageCase {
	const C8 *file;
	const C8 *stageName;    //Expected SHEntry_stageName (identical on both backends)
	U8 backends;            //Bitmask of (1 << EGfxBinaryType_*) this stage is expected to compile on
} StageCase;

void Test_shaderCompilerStages(Test *t) {

	Test_setModule(t, "Compiler stages");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	static const StageCase stages[] = {
		{ "stages/vertex.hlsl",        "vertex",        ST_BOTH },
		{ "stages/pixel.hlsl",         "pixel",         ST_BOTH },
		{ "stages/geometry.hlsl",      "geometry",      ST_BOTH },
		{ "stages/hull.hlsl",          "hull",          ST_BOTH },
		{ "stages/domain.hlsl",        "domain",        ST_BOTH },
		{ "stages/mesh.hlsl",          "mesh",          ST_BOTH },
		{ "stages/task.hlsl",          "task",          ST_BOTH },
		{ "stages/raygeneration.hlsl", "raygeneration", ST_BOTH },
		{ "stages/closesthit.hlsl",    "closesthit",    ST_BOTH },
		{ "stages/anyhit.hlsl",        "anyhit",        ST_BOTH },
		{ "stages/miss.hlsl",          "miss",          ST_BOTH },
		{ "stages/intersection.hlsl",  "intersection",  ST_BOTH },
		{ "stages/callable.hlsl",      "callable",      ST_BOTH }
	};

	//Each stage is exercised on BOTH backends: the reflected stage must be identical on SPIRV and DXIL.
	static const struct { U8 mode; const C8 *name; } targets[] = {
		{ EGfxBinaryType_SPIRV, "spirv" },
		{ EGfxBinaryType_DXIL,  "dxil"  }
	};

	for (U64 i = 0; i < sizeof(stages) / sizeof(stages[0]); ++i)
		for (U64 tg = 0; tg < sizeof(targets) / sizeof(targets[0]); ++tg) {

			if(!(stages[i].backends & (1 << targets[tg].mode)))        //Stage not expected to compile on this backend
				continue;

			const C8 *file = stages[i].file;
			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			CharString label = CharString_createNull();

			Bool compiled = compileFileShader(alloc, file, targets[tg].mode, true, false, &out, &err);

			Bool hasEntry =
				compiled && out.length == 1 && Buffer_length(out.ptr[0]) &&
				readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.entries.length >= 1;

			Bool stageOk = false;

			if (hasEntry) {

				const CharString expected = CharString_createRefCStrConst(stages[i].stageName);

				for (U64 j = 0; j < shFile.entries.length; ++j) {

					const C8 *nm = SHEntry_stageName(&shFile.entries.ptr[j]);

					if (nm) {
						const CharString got = CharString_createRefCStrConst(nm);

						if (CharString_equalsStringSensitive(&got, &expected)) { stageOk = true; break; }
					}
				}
			}

			//The produced oiSH must also round-trip (read -> write -> byte-identical) on this backend.
			stageOk = stageOk && oiSHRoundtrips(alloc, out.ptr[0], &err);

			if (!stageOk)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			//Label includes the backend so a failure reads "stages/vertex.hlsl (dxil)"
			if (!CharString_format(alloc, &label, &err, "%s (%s)", file, targets[tg].name))
				label = CharString_createRefCStrConst(file);

			Test_assert(t, label.ptr, stageOk);

			CharString_free(&label, alloc);
			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}

	//--- Stages written with [shader()] and a uniform: every stage is linked and reflected as itself, on both ---
	//--- backends, and each of its entries gets one binary a row, holding that row's value. ---

	static const struct { const C8 *file; const C8 *stageA; const C8 *stageB; } uniformStages[] = {
		{ "stages/raygeneration_uniform.hlsl", "raygeneration", "miss" },
		{ "stages/mesh_uniform.hlsl",          "mesh",          NULL },
		{ "stages/task_uniform.hlsl",          "task",          NULL },
		{ "stages/mesh_compute_uniform.hlsl",  "mesh",          "compute" }
	};

	for (U64 i = 0; i < sizeof(uniformStages) / sizeof(uniformStages[0]); ++i)
		for (U64 tg = 0; tg < sizeof(targets) / sizeof(targets[0]); ++tg) {

			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			CharString label = CharString_createNull();

			Bool ok =
				compileFileShader(alloc, uniformStages[i].file, targets[tg].mode, true, false, &out, &err) &&
				out.length == 1 && Buffer_length(out.ptr[0]) &&
				readOiSH(alloc, out.ptr[0], &shFile, &err) &&
				shFile.entries.length == (uniformStages[i].stageB ? 2 : 1);

			for (U64 j = 0; ok && j < shFile.entries.length; ++j) {

				const SHEntry *entry = &shFile.entries.ptr[j];
				const C8 *stage = SHEntry_stageName(entry);
				const CharString got = CharString_createRefCStrConst(stage ? stage : "");

				ok =
					CharString_equalsCStringSensitive(&got, uniformStages[i].stageA) ||
					(uniformStages[i].stageB && CharString_equalsCStringSensitive(&got, uniformStages[i].stageB));

				//Rows 1 and 2, one binary each.

				U8 rowsSeen = 0;

				for (U64 k = 0; ok && k < entry->binaryIds.length; ++k) {

					const SHBinaryIdentifier *id = &shFile.binaries.ptr[entry->binaryIds.ptr[k]].identifier;

					if (id->uniforms.length != 1) {
						ok = false;
						break;
					}

					const U8 row = id->uniformData.ptr[id->uniforms.ptr[0].dataOffset];

					ok = row == 1 || row == 2;
					rowsSeen |= ok ? (U8) (1 << row) : 0;
				}

				ok = ok && entry->binaryIds.length == 2 && rowsSeen == 6;
			}

			ok = ok && oiSHRoundtrips(alloc, out.ptr[0], &err);

			if (!ok)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(alloc, &label, &err, "%s (%s)", uniformStages[i].file, targets[tg].name))
				label = CharString_createRefCStrConst(uniformStages[i].file);

			Test_assert(t, label.ptr, ok);

			CharString_free(&label, alloc);
			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}

	//SPIR-V reflection: SubpassInput, double/packed matrices, and row_major/column_major parity with DXIL.
	{
		const C8 *subSrc = "#ifdef __spirv__\n[[vk::input_attachment_index(2)]] SubpassInput s;\n"
			"#define R s.SubpassLoad()\n#else\n#define R 0\n#endif\n"
			"[[oxc::stage(\"pixel\")]] float4 ps() : SV_Target { return R; }";
		const C8 *matSrc = "cbuffer CB { row_major float4x3 rm; float4x3 cm; float4 pad; double4x4 dm; };"
			"struct M { float3x3 m3; float2x2 m2; }; struct O { float4 v; };"
			"StructuredBuffer<M> sb; RWStructuredBuffer<O> o;\n"
			"[[oxc::extension(\"F64\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(1,1,1)] void cs() {"
			" o[0].v = pad + float4((float)dm[0][0], rm[3][2] + cm[3][2], sb[0].m3[2][2], sb[0].m2[1][1]); }";
		ListBuffer out = (ListBuffer) { 0 }; SHFile sh = (SHFile) { 0 }, shs[2] = { 0 };
		Bool both = true, ok = compileInlineShaders(alloc, &subSrc, 1, EGfxBinaryType_SPIRV, 1, "sub", true, &out, &err) &&
			out.length == 1 && readOiSH(alloc, out.ptr[0], &sh, &err) && sh.binaries.length == 1 &&
			sh.binaries.ptr[0].registers.length == 1 && oiSHRoundtrips(alloc, out.ptr[0], &err) &&
			sh.binaries.ptr[0].registers.ptr[0].reg.inputAttachmentId == 2 &&
			(sh.binaries.ptr[0].registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_SubpassInput;

		Test_assert(t, "spirv SubpassInput reflected", ok);
		SHFile_free(&sh, alloc); ListBuffer_freeUnderlying(&out, alloc); err = Error_none();

		for(U64 tg = 0; tg < 2; ++tg) {
			both = both && compileInlineShaders(alloc, &matSrc, 1, targets[tg].mode, 1, "mat", true, &out, &err) &&
				out.length == 1 && readOiSH(alloc, out.ptr[0], &shs[tg], &err) && oiSHRoundtrips(alloc, out.ptr[0], &err);
			ListBuffer_freeUnderlying(&out, alloc);
		}
		Bool matMatch = both && shs[0].binaries.length == 1 && shs[1].binaries.length == 1 &&
			shs[0].binaries.ptr[0].registers.length == 3 && shs[1].binaries.ptr[0].registers.length == 3;

		for(U64 r = 0; matMatch && r < 3; ++r) {
			const SHRegisterRuntime *a = &shs[0].binaries.ptr[0].registers.ptr[r], *b = NULL;

			for(U64 k = 0; k < 3; ++k)
				if(CharString_equalsStringSensitive(&a->name, &shs[1].binaries.ptr[0].registers.ptr[k].name))
					b = &shs[1].binaries.ptr[0].registers.ptr[k];
			matMatch = b && a->shaderBuffer.bufferSize == b->shaderBuffer.bufferSize &&
				a->shaderBuffer.vars.length == b->shaderBuffer.vars.length;
			for(U64 v = 0; matMatch && v < a->shaderBuffer.vars.length; ++v)
				matMatch = a->shaderBuffer.vars.ptr[v].type == b->shaderBuffer.vars.ptr[v].type &&
					a->shaderBuffer.vars.ptr[v].offset == b->shaderBuffer.vars.ptr[v].offset;
		}
		Test_assert(t, "spirv matrix layout & stride match dxil", matMatch);
		SHFile_free(&shs[0], alloc); SHFile_free(&shs[1], alloc); err = Error_none();
	}

	Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
}
