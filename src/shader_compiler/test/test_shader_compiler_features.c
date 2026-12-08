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

//shader_compiler/test/test_shader_compiler_features.c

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

//Each case compiles a shader that actually *uses* an extension's feature (from test/features/)
// and asserts the produced binary reflects that extension bit.
//Unlike the annotation module (which only checks an extension can be *declared*),
// this exercises the real DXC/SPIRV|DXIL code path behind each extension.
//These live in test/features (not the hlsl/ corpus) because they're semantic reflection tests, not byte-snapshots.
//Each carries its own backend target: SPIRV-native features, plus DXIL-native ones.
//
//A few backend-specific quirks worth knowing:
// - PAQ declares the payload-access qualifiers on *both* entrypoints (raygen + closesthit share the payload);
//   Compiler_convertMemberDXIL reflects the opaque RWStructuredBuffer<float4> $Element (D3D_SVT_VOID on DXIL)
//   as a raw 32-bit block.
// - WriteMSTexture: DxilMapToESHExtension folds ADVANCED_TEXTURE_OPS (which DXC co-reports with
//   WRITEABLE_MSAA_TEXTURES for an RWTexture2DMS write) into ESHExtension_WriteMSTexture.
// - AtomicF32/F64: the inline [[vk::ext_extension]] on the atomic function declares the extension, so OxC3
//   doesn't also pass -fspv-extension=SPV_EXT_shader_atomic_float_add (DXC rejects it as unknown); DXC emits
//   OpAtomicFAddEXT.

typedef struct FeatureCase {
	const C8 *file;
	ESHExtension ext;       //Expected reflected extension bit
	U8 backends;            //Mask of (1 << EGfxBinaryType) this feature can be expressed on
} FeatureCase;

#define B_SPV  (1 << EGfxBinaryType_SPIRV)
#define B_DXIL (1 << EGfxBinaryType_DXIL)
#define B_BOTH (B_SPV | B_DXIL)

//Whether the entry point named entry carries an OpExecutionModeId of mode in SPIRV disassembly.
//The disassembly names entries by id (OpEntryPoint GLCompute %1 "mainTrace"), so the id is read from that line first.

static Bool Test_spirvEntryHasMode(const CharString *disasm, const C8 *entry, const C8 *mode, const Allocator *alloc) {

	CharString quoted = CharString_createNull(), needle = CharString_createNull();
	Bool found = false;

	if (!CharString_format(alloc, &quoted, NULL, "\"%s\"", entry))
		goto clean;

	const U64 at = CharString_findFirstStringSensitive(disasm, &quoted, 0, 0);

	if (at == U64_MAX)
		goto clean;

	const U64 lineEnd = CharString_findLastSensitive(disasm, '\n', 0, at);
	const U64 lineStart = lineEnd == U64_MAX ? 0 : lineEnd + 1;
	const U64 id = CharString_findFirstSensitive(disasm, '%', lineStart, at - lineStart);

	if (id == U64_MAX)
		goto clean;

	const U64 idEnd = CharString_findFirstSensitive(disasm, ' ', id, at - id);

	if (idEnd == U64_MAX)
		goto clean;

	if (!CharString_format(
		alloc, &needle, NULL, "OpExecutionModeId %.*s %s", (int) (idEnd - id), disasm->ptr + id, mode
	))
		goto clean;

	found = CharString_containsStringSensitive(disasm, &needle, 0, 0);

clean:
	CharString_free(&quoted, alloc);
	CharString_free(&needle, alloc);
	return found;
}

//Whether disasm holds number between prefix and suffix, and, with an empty suffix, no digit after it, so 7 doesn't
//match 70000.

static Bool Test_disasmHasNumber(
	const CharString *disasm, const C8 *prefix, I64 number, const C8 *suffix, const Allocator *alloc
) {

	CharString needle = CharString_createNull();
	Bool found = false;

	if (!CharString_format(alloc, &needle, NULL, "%s%" PRIi64 "%s", prefix, number, suffix))
		return false;

	for (U64 at = 0; !found; ++at) {

		at = CharString_findFirstStringSensitive(disasm, &needle, at, 0);

		if (at == U64_MAX)
			break;

		const U64 end = at + CharString_length(needle);
		found = *suffix || end >= CharString_length(*disasm) || !C8_isDec(disasm->ptr[end]);
	}

	CharString_free(&needle, alloc);
	return found;
}

//Whether disasm holds token with neither a digit nor a decimal point after it, so 1.5 doesn't match 1.55.

static Bool Test_disasmHasToken(const CharString *disasm, const C8 *token) {

	const CharString needle = CharString_createRefCStrConst(token);

	for (U64 at = 0; ; ++at) {

		at = CharString_findFirstStringSensitive(disasm, &needle, at, 0);

		if (at == U64_MAX)
			return false;

		const U64 end = at + CharString_length(needle);

		if (end >= CharString_length(*disasm) || (!C8_isDec(disasm->ptr[end]) && disasm->ptr[end] != '.'))
			return true;
	}
}

void Test_shaderCompilerFeatures(Test *t) {

	Test_setModule(t, "Compiler features");

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();

	static const FeatureCase features[] = {

		//Expressible on BOTH backends (DXC emits the capability for SPIRV and DXIL alike)
		{ "features/i64.hlsl",                 ESHExtension_I64,                B_BOTH },
		{ "features/f64.hlsl",                 ESHExtension_F64,                B_BOTH },
		{ "features/bit16.hlsl",               ESHExtension_16BitTypes,         B_BOTH },
		{ "features/atomic_i64.hlsl",          ESHExtension_AtomicI64,          B_BOTH },
		{ "features/multiview.hlsl",           ESHExtension_Multiview,          B_BOTH },
		{ "features/subgroup_operations.hlsl", ESHExtension_SubgroupOperations, B_BOTH },
		{ "features/ray_query.hlsl",           ESHExtension_RayQuery,           B_BOTH },

		//Plain HLSL wave intrinsics, so both backends compile them.
		//DXIL reflection can't detect either (one generic wave ops flag), so on DXIL they are annotation-driven.
		{ "features/subgroup_arithmetic.hlsl", ESHExtension_SubgroupArithmetic, B_BOTH },
		{ "features/subgroup_shuffle.hlsl",    ESHExtension_SubgroupShuffle,    B_BOTH },

		//Quad ops, in the two stages that require different things of them: a pixel shader needs the quad
		//capability alone, a compute shader needs ComputeDeriv on top to declare what the 2x2 is.
		{ "features/subgroup_quad.hlsl",         ESHExtension_SubgroupQuad,     B_BOTH },
		{ "features/subgroup_quad_compute.hlsl", ESHExtension_SubgroupQuad,     B_BOTH },

		//SPIRV-only: inline-SPIRV atomics (DXIL has no float atomic intrinsics)
		{ "features/atomic_f32.hlsl",          ESHExtension_AtomicF32,          B_SPV },
		{ "features/atomic_f64.hlsl",          ESHExtension_AtomicF64,          B_SPV },

		//ComputeDeriv (derivatives in a compute shader) compiles on both backends, even though it's only
		//natively detected on SPIRV (see SHEntryRuntime_getSupportedBinaryTypes).
		{ "features/compute_deriv.hlsl",       ESHExtension_ComputeDeriv,       B_BOTH },

		//SM6.6 dynamic resources (full bindless): native on DXIL, lowered to SPV_EXT_descriptor_heap on SPIRV.
		{ "features/descriptor_heap.hlsl",     ESHExtension_DescriptorHeap,     B_BOTH },

		//DXIL-only: DXC's SPIR-V backend genuinely fails to compile these (verified: SPIRV compile error)
		{ "features/mesh_task_tex_deriv.hlsl", ESHExtension_MeshTaskTexDeriv,   B_DXIL },
		{ "features/paq.hlsl",                 ESHExtension_PAQ,                B_DXIL },
		{ "features/write_ms_texture.hlsl",    ESHExtension_WriteMSTexture,     B_DXIL },

		//SM6.9 OMM: native intrinsic on DXIL; on SPIRV the ray query stays native HLSL and only the opacity-micromap
		//capability is added via inline SPIR-V, so it works on both behind #ifdef __spirv__.
		{ "features/ray_micromap_opacity.hlsl", ESHExtension_RayMicromapOpacity, B_BOTH },

		//The same flag from a raytracing library's TraceRay.
		{ "features/ray_micromap_opacity_pipeline.hlsl", ESHExtension_RayMicromapOpacity, B_BOTH },

		//Libraries where only some entries run a ray query.
		{ "features/ray_micromap_opacity_modes_rt.hlsl", ESHExtension_RayMicromapOpacity, B_BOTH },
		{ "features/ray_micromap_opacity_modes_compute.hlsl", ESHExtension_RayMicromapOpacity, B_BOTH },

		//SM6.9 SER: native dx::HitObject on DXIL; on SPIRV the hit object + reorder are inline SPIR-V
		//(SPV_EXT_shader_invocation_reorder, opaque OpTypeHitObjectEXT via vk::SpirvOpaqueType), so it works on both.
		{ "features/ray_reorder.hlsl",          ESHExtension_RayReorder,         B_BOTH },

		//SM6.1 fragment barycentrics:
		// native SV_Barycentrics semantic on both backends (SPIRV:
		// BaryCoordKHR through SPV_KHR_fragment_shader_barycentric).
		{ "features/barycentrics.hlsl",         ESHExtension_Barycentrics,       B_BOTH },

		//SM6.10 ray tri vertex position fetch: native intrinsic on DXIL; on SPIRV the ray query stays native HLSL
		// and only the position-fetch op is inline SPIR-V (a valid RayQuery<> can be handed to it by reference),
		// so it works on both.
		//The fully-inline opaque-type route (SER / linalg) instead fails OxC3's spirv-opt.
		{ "features/ray_tri_position.hlsl",     ESHExtension_RayTriPosition,     B_BOTH },

		//Ray-pipeline (closesthit) form of position fetch via the HitTriangleVertexPositionsKHR builtin / DXIL global.
		{ "features/ray_tri_position_pipeline.hlsl", ESHExtension_RayTriPosition, B_BOTH },

		//SM6.10 cooperative vectors (per-thread matvec): native __builtin_MatVecMul(Add) on DXIL; on SPIRV inline
		// SPV_NV_cooperative_vector (opaque OpTypeCooperativeVectorNV loaded / matmul'd / stored via ops 5302/5289/5292/5303).
		//NV-only on Vulkan (no cross-vendor KHR form).
		//Compiled at vulkan1.3 for the StorageBuffer class + Vulkan mem model.
		{ "features/coop_vec.hlsl",             ESHExtension_CoopVec,            B_BOTH },
		{ "features/coop_vec_bias.hlsl",        ESHExtension_CoopVec,            B_BOTH },

		//Quantized FP8-weight matvec (e4m3/e5m2 weights * F16 activations): the modern LLM weight-quantization path.
		//FP8 is gated behind the additive CoopFP8 extension (not universally supported); the test asserts that bit.
		{ "features/coop_vec_fp8.hlsl",         ESHExtension_CoopFP8,            B_BOTH },
		{ "features/coop_vec_fp8_e5m2.hlsl",    ESHExtension_CoopFP8,            B_BOTH },

		//Quantized INT8 matvec (int8 weights * int8 activations -> int32): the classic quantized-inference path.
		{ "features/coop_vec_int8.hlsl",        ESHExtension_CoopVec,            B_BOTH },

		//Training: outer-product (weight grad) + reduce-sum (bias grad) accumulate.
		//Gated behind CoopVecTraining (Tier 1.1).
		{ "features/coop_vec_train.hlsl",       ESHExtension_CoopVecTraining,    B_BOTH },

		//SM6.10 cooperative matrix (subgroup GEMM): native dx::linalg Wave Multiply on DXIL; on SPIRV the cross-vendor
		// SPV_KHR_cooperative_matrix via DXC's vk::khr::CooperativeMatrix (load / mul-add / store).
		//Works on both.
		{ "features/coop_mat.hlsl",             ESHExtension_CoopMat,            B_BOTH },

		//FP8 (e4m3) cooperative-matrix GEMM (F16 accumulate): DXIL Matrix<F8_E4M3FN,Wave>; SPIRV SPV_EXT_float8 +
		// Float8CooperativeMatrixEXT (an inline FP8 OpTypeFloat).
		//Gated behind CoopFP8.
		{ "features/coop_mat_fp8.hlsl",         ESHExtension_CoopFP8,            B_BOTH },

		//An unsafe experiment (a used NonSemantic instruction, SPIRV only) and extensions OxC3 doesn't recognize (a
		// rasterizer ordered view, both backends). Their twins without the marker are refused below.
		{ "features/unsafe_experiment.hlsl",    ESHExtension_UnsafeExperimentExecution, B_SPV },
		{ "features/unsafe_extension.hlsl",     ESHExtension_UnsafeExtensionExecution,  B_BOTH }
	};

	static const struct { U8 mode; const C8 *name; } backends[] = {
		{ EGfxBinaryType_SPIRV, "spirv" },
		{ EGfxBinaryType_DXIL,  "dxil"  }
	};

	//Each feature is compiled on every backend it supports.
	//The produced binary must reflect the expected extension AND round-trip through oiSH read/write (byte-identical) -
	// so a DXC/reflection change that breaks a backend or perturbs the serialized oiSH is caught here
	// rather than by manual inspection.

	for (U64 i = 0; i < sizeof(features) / sizeof(features[0]); ++i)
		for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

			if (!(features[i].backends & (1 << backends[b].mode)))
				continue;

			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			CharString label = CharString_createNull();

			Bool compiled = compileFileShader(alloc, features[i].file, backends[b].mode, true, false, &out, &err);
			Bool hasBinary = compiled && out.length == 1 && Buffer_length(out.ptr[0]);

			Bool reflected =
				hasBinary && readOiSH(alloc, out.ptr[0], &shFile, &err) &&
				shFile.binaries.length >= 1 &&
				(shFile.binaries.ptr[0].identifier.extensions & features[i].ext) &&
				oiSHRoundtrips(alloc, out.ptr[0], &err) &&
				spirvVersionsFit(alloc, &shFile, features[i].file);

			if (!reflected)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(alloc, &label, &err, "%s (%s)", features[i].file, backends[b].name))
				label = CharString_createRefCStrConst(features[i].file);

			Test_assert(t, label.ptr, reflected);

			CharString_free(&label, alloc);
			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}

	#undef B_SPV
	#undef B_DXIL
	#undef B_BOTH

	//An experiment tier, ESHExtension2's, on both backends: the line declaring it yields a binary carrying it in the
	// second mask alone, the other line one without, and their code differs because only the first compile saw
	// __OXC_EXT_EXPERIMENTTIER1.

	for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		CharString label = CharString_createNull();

		const C8 *file = "features/experiment_tier.hlsl";
		const Bool compiled = compileFileShader(alloc, file, backends[b].mode, true, false, &out, &err);
		const Bool read = compiled && out.length == 1 && readOiSH(alloc, out.ptr[0], &shFile, &err);

		const SHBinaryInfo *tier = NULL, *plain = NULL;

		for(U64 i = 0; read && i < shFile.binaries.length; ++i) {

			const SHBinaryInfo *bin = &shFile.binaries.ptr[i];

			if(!bin->identifier.extensions && bin->identifier.extensions2 == ESHExtension2_ExperimentTier1)
				tier = bin;

			else if(!bin->identifier.extensions && !bin->identifier.extensions2)
				plain = bin;
		}

		const Bool separate =
			tier && plain && shFile.binaries.length == 2 &&
			Buffer_neq(tier->binaries[backends[b].mode], plain->binaries[backends[b].mode]) &&
			oiSHRoundtrips(alloc, out.ptr[0], &err);

		if (!separate)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		if (!CharString_format(alloc, &label, &err, "%s (%s)", file, backends[b].name))
			label = CharString_createRefCStrConst(file);

		Test_assert(t, label.ptr, separate);

		CharString_free(&label, alloc);
		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//The packed integer dot product, ESHExtension2's third, which every binary carries in the second mask alone.
	//Used, it is active on both backends; declared and unused, it is dormant on SPIR-V, whose capabilities reflect it,
	// and active on DXIL, whose dot4add sets no requires flag.
	//A SPIR-V binary's dormant mask holds every extension it reflects and doesn't use, declared or not, so only the bit
	// under test is judged.

	static const struct { const C8 *file; Bool used; } integerDots[] = {
		{ "features/integer_dot.hlsl",        true },
		{ "features/integer_dot_unused.hlsl", false }
	};

	for (U64 i = 0; i < sizeof(integerDots) / sizeof(integerDots[0]); ++i)
		for (U64 b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {

			ListBuffer out = (ListBuffer) { 0 };
			SHFile shFile = (SHFile) { 0 };
			CharString label = CharString_createNull();

			const C8 *file = integerDots[i].file;
			const Bool compiled = compileFileShader(alloc, file, backends[b].mode, true, false, &out, &err);
			const Bool read = compiled && out.length == 1 && readOiSH(alloc, out.ptr[0], &shFile, &err);
			const Bool dormant = !integerDots[i].used && backends[b].mode == EGfxBinaryType_SPIRV;

			const Bool carried =
				read && shFile.binaries.length == 1 &&
				!shFile.binaries.ptr[0].identifier.extensions &&
				shFile.binaries.ptr[0].identifier.extensions2 == ESHExtension2_IntegerDot4x8 &&
				(shFile.binaries.ptr[0].dormantExtensions2 & ESHExtension2_IntegerDot4x8) ==
					(dormant ? ESHExtension2_IntegerDot4x8 : ESHExtension2_None) &&
				oiSHRoundtrips(alloc, out.ptr[0], &err);

			if (!carried)
				Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

			if (!CharString_format(alloc, &label, &err, "%s (%s)", file, backends[b].name))
				label = CharString_createRefCStrConst(file);

			Test_assert(t, label.ptr, carried);

			CharString_free(&label, alloc);
			SHFile_free(&shFile, alloc);
			ListBuffer_freeUnderlying(&out, alloc);
			err = Error_none();
		}

	//Combined with its DXIL twin the unused one is active, as DXIL can't tell it is unused.
	//The SPIR-V half split off again stays active: a split keeps what the combine found.

	{
		ListBuffer dxil = (ListBuffer) { 0 }, spirv = (ListBuffer) { 0 };
		SHFile dxilFile = (SHFile) { 0 }, spirvFile = (SHFile) { 0 }, combined = (SHFile) { 0 }, half = (SHFile) { 0 };
		const C8 *file = "features/integer_dot_unused.hlsl";

		const Bool ok =
			compileFileShader(alloc, file, EGfxBinaryType_DXIL, true, false, &dxil, &err) &&
			compileFileShader(alloc, file, EGfxBinaryType_SPIRV, true, false, &spirv, &err) &&
			dxil.length == 1 && spirv.length == 1 &&
			readOiSH(alloc, dxil.ptr[0], &dxilFile, &err) && readOiSH(alloc, spirv.ptr[0], &spirvFile, &err) &&
			SHFile_combine(&dxilFile, &spirvFile, alloc, &combined, &err) && combined.binaries.length == 1 &&
			SHFile_split(&combined, EGfxBinaryType_SPIRV, alloc, &half, &err) && half.binaries.length == 1;

		if (!ok)
			Error_print(alloc, &err, ELogLevel_Debug, ELogOptions_Default);

		Test_assert(
			t, "integer_dot_unused.hlsl combined is active",
			ok && !(combined.binaries.ptr[0].dormantExtensions2 & ESHExtension2_IntegerDot4x8)
		);

		Test_assert(
			t, "integer_dot_unused.hlsl split spirv is active",
			ok && !(half.binaries.ptr[0].dormantExtensions2 & ESHExtension2_IntegerDot4x8)
		);

		SHFile_free(&half, alloc);
		SHFile_free(&combined, alloc);
		SHFile_free(&spirvFile, alloc);
		SHFile_free(&dxilFile, alloc);
		ListBuffer_freeUnderlying(&spirv, alloc);
		ListBuffer_freeUnderlying(&dxil, alloc);
		err = Error_none();
	}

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

	//The SPIR-V it declares needs the extension named: DXC emits OpSDot with the DotProduct and
	// DotProductInput4x8BitPacked capabilities, which map to ESHExtension2_IntegerDot4x8, and a capability whose
	// extension the shader's annotations didn't enable is refused.
	//The annotated twin compiles, so the refusal is the missing declaration's.

	{
		static const C8 *integerDot[2] = {

			"RWStructuredBuffer<uint> buf;\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n"
			"\tbuf[id.x * 3 + 2] = asuint(dot4add_i8packed(buf[id.x * 3], buf[id.x * 3 + 1], int(buf[id.x * 3 + 2])));\n}\n",

			"RWStructuredBuffer<uint> buf;\n"
			"[[oxc::extension(\"IntegerDot4x8\")]]\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n"
			"\tbuf[id.x * 3 + 2] = asuint(dot4add_i8packed(buf[id.x * 3], buf[id.x * 3 + 1], int(buf[id.x * 3 + 2])));\n}\n"
		};

		ListBuffer out = (ListBuffer) { 0 };
		Error declaredErr = Error_none();

		const Bool declared = compileInlineShaders(
			alloc, &integerDot[1], 1, EGfxBinaryType_SPIRV, 1, "integer_dot_declared", false, &out, &declaredErr
		);

		Test_assert(t, "integer dot with its extension compiles (spirv)", declared);
		ListBuffer_freeUnderlying(&out, alloc);
		out = (ListBuffer) { 0 };

		Error bareErr = Error_none();

		const Bool bare = compileInlineShaders(
			alloc, &integerDot[0], 1, EGfxBinaryType_SPIRV, 1, "integer_dot_bare", false, &out, &bareErr
		);

		Test_assert(t, "integer dot without its extension is refused (spirv)", !bare);
		ListBuffer_freeUnderlying(&out, alloc);
	}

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

	//GroupNonUniformClustered, GroupNonUniformShuffleRelative and GroupNonUniformRotateKHR have no oiSH extension: a shader
	// whose SPIR-V declares one is refused for the capability, whatever extension the shader declares.
	//The twin without the capability compiles, so the refusal is the capability's.

	{
		static const C8 *clustered[2] = {

			"RWStructuredBuffer<uint> buf;\n"
			"[[vk::ext_capability(67)]]\n[[vk::ext_instruction(349)]]\n"
			"uint op(uint scope, [[vk::ext_literal]] uint groupOperation, uint value, uint clusterSize);\n"
			"[[oxc::extension(\"ShaderClockDevice\")]]\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = op(3, 3, buf[id.x], 4);\n}\n",

			"RWStructuredBuffer<uint> buf;\n"
			"[[oxc::extension(\"ShaderClockDevice\")]]\n"
			"[[oxc::model(\"6.5\")]]\n[[oxc::stage(\"compute\")]]\n[numthreads(64, 1, 1)]\n"
			"void main(uint3 id : SV_DispatchThreadID) {\n\tbuf[id.x] = buf[id.x] + 1;\n}\n"
		};

		ListBuffer out = (ListBuffer) { 0 };
		Error plainErr = Error_none();

		const Bool plain = compileInlineShaders(
			alloc, &clustered[1], 1, EGfxBinaryType_SPIRV, 1, "clustered_plain", false, &out, &plainErr
		);

		Test_assert(t, "the clustered refusal's twin without the capability compiles (spirv)", plain);
		ListBuffer_freeUnderlying(&out, alloc);
		out = (ListBuffer) { 0 };

		Error refusal = Error_none();

		const Bool refused = !compileInlineShaders(
			alloc, &clustered[0], 1, EGfxBinaryType_SPIRV, 1, "clustered_refused", false, &out, &refusal
		);

		Test_assert(t, "a shader using the clustered subgroup capability is refused (spirv)", refused);
		ListBuffer_freeUnderlying(&out, alloc);
	}

	//The experiment's instruction survives to the binary: a pass that stripped its set would leave a module that
	// compiles and validates nothing, so only the disassembly can tell.

	{
		ListBuffer out = (ListBuffer) { 0 };
		SHFile shFile = (SHFile) { 0 };
		Compiler comp = (Compiler) { 0 };
		CharString disasm = CharString_createNull();
		Bool created = false;

		Bool ok =
			compileFileShader(alloc, "features/unsafe_experiment.hlsl", EGfxBinaryType_SPIRV, true, false, &out, &err) &&
			out.length == 1 && Buffer_length(out.ptr[0]) &&
			readOiSH(alloc, out.ptr[0], &shFile, &err) && shFile.binaries.length == 1 &&
			Compiler_create(alloc, &comp, &err);

		created = ok;

		ok = ok && Compiler_disassemble(
			&comp, EGfxBinaryType_SPIRV, shFile.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV], alloc, &disasm, &err
		);

		const CharString import = CharString_createRefCStrConst("OpExtInstImport \"NonSemantic.OxC3.Experiment\"");
		const CharString use = CharString_createRefCStrConst("OpExtInst %uint");

		const Bool kept =
			ok &&
			CharString_containsStringSensitive(&disasm, &import, 0, CharString_length(disasm)) &&
			CharString_containsStringSensitive(&disasm, &use, 0, CharString_length(disasm));

		if (!kept && CharString_length(disasm))
			Log_debugLn(alloc, "%.*s", (int) CharString_length(disasm), disasm.ptr);

		Test_assert(t, "features/unsafe_experiment.hlsl (spirv) keeps its instruction", kept);

		CharString_free(&disasm, alloc);

		if (created)
			Compiler_free(&comp, alloc);

		SHFile_free(&shFile, alloc);
		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//The same shaders without their markers: the validator refuses the NonSemantic result's use, and oiSH the
	// extensions it doesn't recognize, which only UnsafeExperimentExecution and UnsafeExtensionExecution let through.
	//coop_vec_undeclared.hlsl uses linear algebra without declaring CoopVec or CoopMat, which DXIL reports.

	static const struct { const C8 *file; U8 mode; const C8 *label; } refused[] = {
		{ "features/unsafe_experiment_refused.hlsl", EGfxBinaryType_SPIRV, "unsafe_experiment_refused.hlsl (spirv)" },
		{ "features/unsafe_extension_refused.hlsl",  EGfxBinaryType_SPIRV, "unsafe_extension_refused.hlsl (spirv)" },
		{ "features/unsafe_extension_refused.hlsl",  EGfxBinaryType_DXIL,  "unsafe_extension_refused.hlsl (dxil)" },
		{ "features/coop_vec_undeclared.hlsl",       EGfxBinaryType_DXIL,  "coop_vec_undeclared.hlsl (dxil)" }
	};

	for (U64 i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i) {

		ListBuffer out = (ListBuffer) { 0 };

		const Bool compiled = compileFileShader(alloc, refused[i].file, refused[i].mode, false, false, &out, &err);

		Test_assert(t, refused[i].label, !compiled || out.length != 1 || !Buffer_length(out.ptr[0]));

		ListBuffer_freeUnderlying(&out, alloc);
		err = Error_none();
	}

	//--- Full bindless (DescriptorHeap): active vs dormant + register reflection, on both backends ---
	//The table above already asserts the used shader reflects the bit; this block additionally asserts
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
	//keep_registers.hlsl declares three used and six unused resources across every register class.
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

	//--- Every scalar uniform type keeps its value: as stored in the oiSH, and as the constant its binary holds ---
	//Each uniform is stored back as a word (features/uniform_values.hlsl), so the constant is that word: DXIL prints it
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

	Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
}
