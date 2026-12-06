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

//CoopMat (SM6.10 cooperative matrix: a subgroup-cooperative matrix * matrix / GEMM, the batched attention/FFN op).
//This is the cross-vendor GPU linear-algebra primitive on Vulkan (unlike cooperative vectors, which are NV-only).
//DXIL lowers dx::linalg Matrix<..,Wave>::Load + Multiply (native GEMM intrinsic).
//SPIR-V uses SPV_KHR_cooperative_matrix, emitted as inline SPIR-V (DXC's own vk/khr/cooperative_matrix.h isn't in the
//linked DXC's builtin headers, so the ops are declared here directly - the same way CoopVec declares its NV ops). The
//opaque OpTypeCooperativeMatrixKHR carries the CooperativeMatrixKHR + VulkanMemoryModel capabilities; DXC then upgrades
//OpMemoryModel to Vulkan. It requires SPIR-V 1.6, which OxC3 already targets for cooperative extensions.
//
//This slice is a 16x16x16 F16 GEMM (D = A*B), row-major. The matrix source differs per backend (a ByteAddressBuffer for
//DXIL's dx::linalg, a RWStructuredBuffer<float16_t> for the SPIR-V load whose element pointer the op reads), and the
//load/store stride differs (bytes on DXIL, elements-of-pointee on SPIR-V), both hidden behind the macros.

#pragma once

//dx/linalg.h (the DXIL path) is included once by @extensions.hlsli, since it has no include guard and both CoopVec
//and CoopMat need it. SPIR-V uses the inline ops below instead.

#ifdef __spirv__
	#define OXC_COOPMAT_INPUT_BUFFER(name)  RWStructuredBuffer<float16_t> name
	#define OXC_COOPMAT_OUTPUT_BUFFER(name) RWStructuredBuffer<float16_t> name
	//FP8 matrices are read through a uint pointee (4 FP8 per uint); the KHR op allows pointee != component type.
	#define OXC_COOPMAT_INPUT_BUFFER_FP8(name) RWStructuredBuffer<uint> name
#else
	#define OXC_COOPMAT_INPUT_BUFFER(name)  ByteAddressBuffer name
	#define OXC_COOPMAT_OUTPUT_BUFFER(name) RWByteAddressBuffer name
	#define OXC_COOPMAT_INPUT_BUFFER_FP8(name) ByteAddressBuffer name
#endif

namespace oxc {

#ifdef __spirv__

	//OpTypeCooperativeMatrixKHR operands: Component Type, Scope (Subgroup = 3), Rows, Columns, Use (A=0 / B=1 / Acc=2).
	//Scope/Rows/Columns/Use are constant ids, so they use vk::integral_constant (an OpConstant), never vk::Literal.
	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, float16_t, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 0> > CoopMatA16F16;
	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, float16_t, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 1> > CoopMatB16F16;
	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, float16_t, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 2> > CoopMatAcc16F16;

	//OpCooperativeMatrixLoadKHR: Pointer, MemoryLayout, Stride, MemoryOperand (a literal). One per Use (return type).
	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatA16F16 __coopMatLoadA16F16([[vk::ext_reference]] float16_t ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatB16F16 __coopMatLoadB16F16([[vk::ext_reference]] float16_t ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	//OpCooperativeMatrixMulAddKHR: A, B, C, CooperativeMatrixOperands (a literal). D = A*B + C.
	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixMulAddKHR */ 4459)]]
	CoopMatAcc16F16 __coopMatMulAdd16F16(CoopMatA16F16 a, CoopMatB16F16 b, CoopMatAcc16F16 c, [[vk::ext_literal]] int operands);

	//OpCompositeConstruct on a cooperative matrix with one constituent fills every element with that value.
	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeConstruct */ 80)]]
	CoopMatAcc16F16 __coopMatSplatAcc16F16(float16_t value);

	//OpCooperativeMatrixStoreKHR: Pointer, Object, MemoryLayout, Stride, MemoryOperand (a literal). No result.
	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixStoreKHR */ 4458)]]
	void __coopMatStoreAcc16F16([[vk::ext_reference]] float16_t ptr, CoopMatAcc16F16 obj, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	//FP8 (e4m3) GEMM: A/B are FP8 cooperative matrices, accumulator stays F16. The FP8 component type is an inline
	//8-bit OpTypeFloat with the Float8E4M3EXT encoding (SPV_EXT_float8); its cooperative use needs Float8CooperativeMatrixEXT.
	typedef vk::SpirvType</* OpTypeFloat */ 22, /* size */ 1, /* alignment */ 1, vk::Literal<vk::integral_constant<uint, 8> >, vk::Literal<vk::integral_constant<uint, /* Float8E4M3EXT */ 4214> > > OxCFloat8E4M3;

	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, OxCFloat8E4M3, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 0> > CoopMatA16FP8;
	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, OxCFloat8E4M3, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 1> > CoopMatB16FP8;

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Float8EXT */ 4212)]]
	[[vk::ext_capability(/* Float8CooperativeMatrixEXT */ 4213)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_extension("SPV_EXT_float8")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatA16FP8 __coopMatLoadA16FP8([[vk::ext_reference]] uint ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Float8EXT */ 4212)]]
	[[vk::ext_capability(/* Float8CooperativeMatrixEXT */ 4213)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_extension("SPV_EXT_float8")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatB16FP8 __coopMatLoadB16FP8([[vk::ext_reference]] uint ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Float8EXT */ 4212)]]
	[[vk::ext_capability(/* Float8CooperativeMatrixEXT */ 4213)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_extension("SPV_EXT_float8")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixMulAddKHR */ 4459)]]
	CoopMatAcc16F16 __coopMatMulAddFP8(CoopMatA16FP8 a, CoopMatB16FP8 b, CoopMatAcc16F16 c, [[vk::ext_literal]] int operands);

#else

	//DXIL GEMM: 16x16x16 F16, row-major, D = A*B, stored to bufOut. Wave-scope matrices (compute only).
	//A template so it's only instantiated when a shader actually uses it (keeps it out of unrelated reflection).
	template<uint OxCUnused = 0>
	void CoopMatGemm16F16(ByteAddressBuffer bufA, ByteAddressBuffer bufB, RWByteAddressBuffer bufOut) {
		using namespace dx::linalg;
		using MatA   = Matrix<ComponentType::F16, 16, 16, MatrixUse::A,           MatrixScope::Wave>;
		using MatB   = Matrix<ComponentType::F16, 16, 16, MatrixUse::B,           MatrixScope::Wave>;
		using MatAcc = Matrix<ComponentType::F16, 16, 16, MatrixUse::Accumulator, MatrixScope::Wave>;
		//Row stride = columns * element size = 16 * 2 = 32 bytes (must be a multiple of 16).
		MatA a = MatA::Load(bufA, 0, 32, MatrixLayout::RowMajor);
		MatB b = MatB::Load(bufB, 0, 32, MatrixLayout::RowMajor);
		MatAcc d = Multiply(a, b);
		d.Store(bufOut, 0, 32, MatrixLayout::RowMajor);
	}

	//FP8 (e4m3) GEMM: D = A*B with FP8 inputs and an F16 accumulator. Row stride: FP8 = 16 bytes, F16 out = 32 bytes.
	template<uint OxCUnused = 0>
	void CoopMatGemmFP8_16(ByteAddressBuffer bufA, ByteAddressBuffer bufB, RWByteAddressBuffer bufOut) {
		using namespace dx::linalg;
		using MatA   = Matrix<ComponentType::F8_E4M3FN, 16, 16, MatrixUse::A,           MatrixScope::Wave>;
		using MatB   = Matrix<ComponentType::F8_E4M3FN, 16, 16, MatrixUse::B,           MatrixScope::Wave>;
		using MatAcc = Matrix<ComponentType::F16,       16, 16, MatrixUse::Accumulator, MatrixScope::Wave>;
		MatA a = MatA::Load(bufA, 0, 16, MatrixLayout::RowMajor);
		MatB b = MatB::Load(bufB, 0, 16, MatrixLayout::RowMajor);
		MatAcc d = Multiply<ComponentType::F16>(a, b);
		d.Store(bufOut, 0, 32, MatrixLayout::RowMajor);
	}

#endif

}

//Public API: D = A*B (16x16x16 F16, row-major), stored to bufOut. A cross-vendor cooperative-matrix GEMM.
//RowMajorKHR = 0 (memory layout). SPIR-V stride is in elements of the pointee type (float16_t): 16 for a 16-wide row.
#ifdef __spirv__
	#define OXC_COOPMAT_GEMM_16_F16(bufA, bufB, bufOut) { oxc::CoopMatA16F16 __oxcA = oxc::__coopMatLoadA16F16((bufA)[0], 0, 16, 0); oxc::CoopMatB16F16 __oxcB = oxc::__coopMatLoadB16F16((bufB)[0], 0, 16, 0); oxc::CoopMatAcc16F16 __oxcC = oxc::__coopMatSplatAcc16F16((float16_t)0); oxc::CoopMatAcc16F16 __oxcD = oxc::__coopMatMulAdd16F16(__oxcA, __oxcB, __oxcC, 0); oxc::__coopMatStoreAcc16F16((bufOut)[0], __oxcD, 0, 16, 0); }
#else
	#define OXC_COOPMAT_GEMM_16_F16(bufA, bufB, bufOut) oxc::CoopMatGemm16F16((bufA), (bufB), (bufOut))
#endif

//Public API (quantized): D = A*B with FP8 (e4m3) inputs, F16 accumulator, row-major. Cross-vendor FP8 GEMM.
//SPIR-V FP8 matrices are read through a uint pointee (4 FP8/uint), so the row stride is 4 uint for a 16-wide row.
#ifdef __spirv__
	#define OXC_COOPMAT_GEMM_FP8_16(bufA, bufB, bufOut) { oxc::CoopMatA16FP8 __oxcA = oxc::__coopMatLoadA16FP8((bufA)[0], 0, 4, 0); oxc::CoopMatB16FP8 __oxcB = oxc::__coopMatLoadB16FP8((bufB)[0], 0, 4, 0); oxc::CoopMatAcc16F16 __oxcC = oxc::__coopMatSplatAcc16F16((float16_t)0); oxc::CoopMatAcc16F16 __oxcD = oxc::__coopMatMulAddFP8(__oxcA, __oxcB, __oxcC, 0); oxc::__coopMatStoreAcc16F16((bufOut)[0], __oxcD, 0, 16, 0); }
#else
	#define OXC_COOPMAT_GEMM_FP8_16(bufA, bufB, bufOut) oxc::CoopMatGemmFP8_16((bufA), (bufB), (bufOut))
#endif

//F32 accumulation: A and B F16, the accumulator and its result F32, the 16 x 16 x 16 subgroup shape a device reports through
// EGraphicsFeatures2_CoopMatF32Acc (graphics/generic/device_info.h), and loads and stores that take an element offset and
// a row stride from groupshared memory, so a kernel that stages dequantized tiles there feeds them to the hardware
// multiply and reads the sums back.
//SPIR-V: the KHR ops on a Workgroup pointer, which is what [[vk::ext_reference]] binds a groupshared element to.
//DXIL: dx::linalg's Matrix<F32, Accumulator, Wave> and the Load and Store overloads that take a groupshared array, an
// element index, a stride and a layout (the linked DXC's dx/linalg.h, "Load(groupshared T Arr[Size], uint StartIdx,
// uint Stride, MatrixLayoutEnum Layout)").
//The stride is in elements on both backends (float16_t for A and B, float for the accumulator).
//The element offset and the stride are multiples of 16 bytes (8 halves, 4 floats): the Vulkan rule aligns the pointer
// and the stride to the lesser of 16 bytes and a row's bytes, and no layer checks it.
//Cooperative loads and stores need a 16 byte aligned offset and stride; a misaligned one gives wrong data without an
// error on at least one NVIDIA driver (reported in the aiu project, not reproduced here).
//A is row major (element (m, k) at index + m * stride + k), B column major (element (k, n) at index + n * stride + k),
// so a weight tile stored as rows of k serves as B without a transpose; the accumulator stores row major.

namespace oxc {

#ifdef __spirv__

	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, float, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 2> > CoopMatAcc16F32;

	//OpCooperativeMatrixMulAddKHR with an F32 accumulator: D = A * B + C, every product and sum in the device's order.
	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixMulAddKHR */ 4459)]]
	CoopMatAcc16F32 __coopMatMulAdd16F32(CoopMatA16F16 a, CoopMatB16F16 b, CoopMatAcc16F32 c, [[vk::ext_literal]] int operands);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeConstruct */ 80)]]
	CoopMatAcc16F32 __coopMatSplatAcc16F32(float value);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixStoreKHR */ 4458)]]
	void __coopMatStoreAcc16F32([[vk::ext_reference]] float ptr, CoopMatAcc16F32 obj, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	//The 8 row shape (EGraphicsFeatures2_CoopMatF32AccM8): A is 8 x 16, B stays 16 x 16, the accumulator 8 x 16 F32. SPIR-V only
	// (DXIL has no device that reports it); the loads, the splat and the store are the ops above on the other types.
	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, float16_t, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 8>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 0> > CoopMatA8F16;
	typedef vk::SpirvOpaqueType</* OpTypeCooperativeMatrixKHR */ 4456, float, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 8>, vk::integral_constant<uint, 16>, vk::integral_constant<uint, 2> > CoopMatAcc8F32;

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatA8F16 __coopMatLoadA8F16([[vk::ext_reference]] float16_t ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixMulAddKHR */ 4459)]]
	CoopMatAcc8F32 __coopMatMulAdd8F32(CoopMatA8F16 a, CoopMatB16F16 b, CoopMatAcc8F32 c, [[vk::ext_literal]] int operands);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeConstruct */ 80)]]
	CoopMatAcc8F32 __coopMatSplatAcc8F32(float value);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixStoreKHR */ 4458)]]
	void __coopMatStoreAcc8F32([[vk::ext_reference]] float ptr, CoopMatAcc8F32 obj, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand);

#else

	//The DXIL twins of the SPIR-V types, so a kernel names one type per use on both backends.
	typedef dx::linalg::Matrix<dx::linalg::ComponentType::F16, 16, 16, dx::linalg::MatrixUse::A, dx::linalg::MatrixScope::Wave> CoopMatA16F16;
	typedef dx::linalg::Matrix<dx::linalg::ComponentType::F16, 16, 16, dx::linalg::MatrixUse::B, dx::linalg::MatrixScope::Wave> CoopMatB16F16;
	typedef dx::linalg::Matrix<dx::linalg::ComponentType::F32, 16, 16, dx::linalg::MatrixUse::Accumulator, dx::linalg::MatrixScope::Wave> CoopMatAcc16F32;

	//D = A * B + C as a value, the form the SPIR-V op has; a template so it is only instantiated where a shader uses it.
	template<uint OxCUnused = 0>
	CoopMatAcc16F32 __coopMatMulAdd16F32(CoopMatA16F16 a, CoopMatB16F16 b, CoopMatAcc16F32 c) {
		c.MultiplyAccumulate(a, b);
		return c;
	}

#endif

}

//Public API of the F32 accumulator shape, over groupshared arrays: arr a groupshared float16_t array for A and B and a
// groupshared float array for the accumulator, index the element the fragment starts at, stride the row stride in
// elements.
//The loads and the store are executed by the whole subgroup in uniform control flow, as every cooperative op is.
#ifdef __spirv__
	#define OXC_COOPMAT_LOAD_A_16_F16(arr, index, stride) oxc::__coopMatLoadA16F16((arr)[index], 0, (stride), 0)
	#define OXC_COOPMAT_LOAD_B_16_F16_COL(arr, index, stride) oxc::__coopMatLoadB16F16((arr)[index], 1, (stride), 0)
	#define OXC_COOPMAT_SPLAT_ACC_16_F32(value) oxc::__coopMatSplatAcc16F32(value)
	#define OXC_COOPMAT_MUL_ADD_16_F32(a, b, c) oxc::__coopMatMulAdd16F32((a), (b), (c), 0)
	#define OXC_COOPMAT_STORE_ACC_16_F32(arr, index, stride, acc) oxc::__coopMatStoreAcc16F32((arr)[index], (acc), 0, (stride), 0)
	//The 8 row shape: A of 8 rows (a fragment of 16 rows is two of them), B the 16 x 16 one above
	#define OXC_COOPMAT_LOAD_A_8_F16(arr, index, stride) oxc::__coopMatLoadA8F16((arr)[index], 0, (stride), 0)
	#define OXC_COOPMAT_SPLAT_ACC_8_F32(value) oxc::__coopMatSplatAcc8F32(value)
	#define OXC_COOPMAT_MUL_ADD_8_F32(a, b, c) oxc::__coopMatMulAdd8F32((a), (b), (c), 0)
	#define OXC_COOPMAT_STORE_ACC_8_F32(arr, index, stride, acc) oxc::__coopMatStoreAcc8F32((arr)[index], (acc), 0, (stride), 0)
#else
	#define OXC_COOPMAT_LOAD_A_16_F16(arr, index, stride) oxc::CoopMatA16F16::Load((arr), (index), (stride), dx::linalg::MatrixLayout::RowMajor)
	#define OXC_COOPMAT_LOAD_B_16_F16_COL(arr, index, stride) oxc::CoopMatB16F16::Load((arr), (index), (stride), dx::linalg::MatrixLayout::ColMajor)
	#define OXC_COOPMAT_SPLAT_ACC_16_F32(value) oxc::CoopMatAcc16F32::Splat(value)
	#define OXC_COOPMAT_MUL_ADD_16_F32(a, b, c) oxc::__coopMatMulAdd16F32((a), (b), (c))
	#define OXC_COOPMAT_STORE_ACC_16_F32(arr, index, stride, acc) (acc).Store((arr), (index), (stride), dx::linalg::MatrixLayout::RowMajor)
#endif

//Int8: A of 16 x 32 and B of 32 x 16 signed 8 bit integers, the accumulator and result 16 x 16 signed 32 bit integers, the
// subgroup shape a device reports through EGraphicsFeatures2_CoopMatI8 (graphics/generic/device_info.h).
//Every product and sum is an integer, exact and wrapping, so the result is the same in any order the hardware takes.
//SPIR-V only, and only with the I8 extension (the SPIR-V Int8 capability of the 8 bit component type, ESHExtension2_I8).
//An entry declares 16BitTypes as well, as every user of this header does: its F16 declarations need it on SPIR-V.
//A and B load from a groupshared uint array (four int8 per uint, little endian, as FP8 loads): the element offset and
// the stride count uints, and both are multiples of 16 bytes (4 uints), as the F32 accumulator shape's rule says.
//A is row major (element (m, k) at byte 4 index + 4 m stride + k), B column major (element (k, n) at byte 4 index +
// 4 n stride + k), so a tile of 8 bit weights stored as rows of k serves as B without a transpose.
//The accumulator loads from and stores to a groupshared int array, row major, its offset and stride in ints.
//OXC_COOPMAT_EXTRACT_ACC_16_I32 reads component index of the invocation's own share of an accumulator (OpCompositeExtract,
// index a literal below the type's length, 256 / the subgroup size on a device that spreads the elements evenly).
//Which element of the matrix a component is depends on the implementation, the same for every matrix of the type, so a
// shader learns it by loading a matrix of known values and reading its components back.

#if defined(__spirv__) && defined(__OXC_EXT_I8)

namespace oxc {

	//OpTypeInt 8, signed
	typedef vk::SpirvType<
		/* OpTypeInt */ 21, /* size */ 1, /* alignment */ 1, vk::Literal<vk::integral_constant<uint, 8> >,
		vk::Literal<vk::integral_constant<uint, 1> >
	> OxCInt8;

	typedef vk::SpirvOpaqueType<
		/* OpTypeCooperativeMatrixKHR */ 4456, OxCInt8, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>,
		vk::integral_constant<uint, 32>, vk::integral_constant<uint, 0>
	> CoopMatA16x32I8;

	typedef vk::SpirvOpaqueType<
		/* OpTypeCooperativeMatrixKHR */ 4456, OxCInt8, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 32>,
		vk::integral_constant<uint, 16>, vk::integral_constant<uint, 1>
	> CoopMatB32x16I8;

	typedef vk::SpirvOpaqueType<
		/* OpTypeCooperativeMatrixKHR */ 4456, int, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 16>,
		vk::integral_constant<uint, 16>, vk::integral_constant<uint, 2>
	> CoopMatAcc16I32;

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Int8 */ 39)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatA16x32I8 __coopMatLoadA16x32I8(
		[[vk::ext_reference]] uint ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Int8 */ 39)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatB32x16I8 __coopMatLoadB32x16I8(
		[[vk::ext_reference]] uint ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatAcc16I32 __coopMatLoadAcc16I32(
		[[vk::ext_reference]] int ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand
	);

	//D = A * B + C with every component signed (operands 0xF: A, B, C and the result), never saturating
	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Int8 */ 39)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixMulAddKHR */ 4459)]]
	CoopMatAcc16I32 __coopMatMulAdd16x32I8(
		CoopMatA16x32I8 a, CoopMatB32x16I8 b, CoopMatAcc16I32 c, [[vk::ext_literal]] int operands
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeConstruct */ 80)]]
	CoopMatAcc16I32 __coopMatSplatAcc16I32(int value);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixStoreKHR */ 4458)]]
	void __coopMatStoreAcc16I32(
		[[vk::ext_reference]] int ptr, CoopMatAcc16I32 obj, uint memoryLayout, uint stride,
		[[vk::ext_literal]] uint memoryOperand
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeExtract */ 81)]]
	int __coopMatExtractAcc16I32(CoopMatAcc16I32 obj, [[vk::ext_literal]] uint index);

	//The 8 row shape (EGraphicsFeatures2_CoopMatI8M8): A is 8 x 32, B the 32 x 16 above, the accumulator 8 x 16
	typedef vk::SpirvOpaqueType<
		/* OpTypeCooperativeMatrixKHR */ 4456, OxCInt8, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 8>,
		vk::integral_constant<uint, 32>, vk::integral_constant<uint, 0>
	> CoopMatA8x32I8;

	typedef vk::SpirvOpaqueType<
		/* OpTypeCooperativeMatrixKHR */ 4456, int, vk::integral_constant<uint, 3>, vk::integral_constant<uint, 8>,
		vk::integral_constant<uint, 16>, vk::integral_constant<uint, 2>
	> CoopMatAcc8I32;

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Int8 */ 39)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatA8x32I8 __coopMatLoadA8x32I8(
		[[vk::ext_reference]] uint ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixLoadKHR */ 4457)]]
	CoopMatAcc8I32 __coopMatLoadAcc8I32(
		[[vk::ext_reference]] int ptr, uint memoryLayout, uint stride, [[vk::ext_literal]] uint memoryOperand
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* Int8 */ 39)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixMulAddKHR */ 4459)]]
	CoopMatAcc8I32 __coopMatMulAdd8x32I8(
		CoopMatA8x32I8 a, CoopMatB32x16I8 b, CoopMatAcc8I32 c, [[vk::ext_literal]] int operands
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeConstruct */ 80)]]
	CoopMatAcc8I32 __coopMatSplatAcc8I32(int value);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCooperativeMatrixStoreKHR */ 4458)]]
	void __coopMatStoreAcc8I32(
		[[vk::ext_reference]] int ptr, CoopMatAcc8I32 obj, uint memoryLayout, uint stride,
		[[vk::ext_literal]] uint memoryOperand
	);

	[[vk::ext_capability(/* CooperativeMatrixKHR */ 6022)]]
	[[vk::ext_capability(/* VulkanMemoryModel */ 5345)]]
	[[vk::ext_extension("SPV_KHR_cooperative_matrix")]]
	[[vk::ext_instruction(/* OpCompositeExtract */ 81)]]
	int __coopMatExtractAcc8I32(CoopMatAcc8I32 obj, [[vk::ext_literal]] uint index);
}

#define OXC_COOPMAT_LOAD_A_8X32_I8(arr, index, stride) oxc::__coopMatLoadA8x32I8((arr)[index], 0, (stride), 0)
#define OXC_COOPMAT_LOAD_ACC_8_I32(arr, index, stride) oxc::__coopMatLoadAcc8I32((arr)[index], 0, (stride), 0)
#define OXC_COOPMAT_SPLAT_ACC_8_I32(value) oxc::__coopMatSplatAcc8I32(value)
#define OXC_COOPMAT_MUL_ADD_8X32_I8(a, b, c) oxc::__coopMatMulAdd8x32I8((a), (b), (c), 0xF)
#define OXC_COOPMAT_STORE_ACC_8_I32(arr, index, stride, acc) oxc::__coopMatStoreAcc8I32((arr)[index], (acc), 0, (stride), 0)
#define OXC_COOPMAT_EXTRACT_ACC_8_I32(acc, index) oxc::__coopMatExtractAcc8I32((acc), (index))

#define OXC_COOPMAT_LOAD_A_16X32_I8(arr, index, stride) oxc::__coopMatLoadA16x32I8((arr)[index], 0, (stride), 0)
#define OXC_COOPMAT_LOAD_B_32X16_I8_COL(arr, index, stride) oxc::__coopMatLoadB32x16I8((arr)[index], 1, (stride), 0)
#define OXC_COOPMAT_LOAD_ACC_16_I32(arr, index, stride) oxc::__coopMatLoadAcc16I32((arr)[index], 0, (stride), 0)
#define OXC_COOPMAT_SPLAT_ACC_16_I32(value) oxc::__coopMatSplatAcc16I32(value)
#define OXC_COOPMAT_MUL_ADD_16X32_I8(a, b, c) oxc::__coopMatMulAdd16x32I8((a), (b), (c), 0xF)
#define OXC_COOPMAT_STORE_ACC_16_I32(arr, index, stride, acc) oxc::__coopMatStoreAcc16I32((arr)[index], (acc), 0, (stride), 0)
#define OXC_COOPMAT_EXTRACT_ACC_16_I32(acc, index) oxc::__coopMatExtractAcc16I32((acc), (index))

#elif defined(__OXC_EXT_I8)

//The annotation parse defines every extension without -spirv, so a body that uses the int8 names has to parse there.
//No DXIL binary is ever made of it: the I8 extension restricts an entry to SPIR-V (the compile refuses the DXIL one).
//HLSL cannot refuse a macro only where it is used, and an error here would fail that parse, so off SPIR-V the types are
// plain scalars and every op is inert on purpose: loads, splats and extracts give 0, a multiply returns its accumulator
// unchanged and a store does nothing. They are never executed; they give no meaningful math.

namespace oxc {
	typedef uint CoopMatA16x32I8;
	typedef uint CoopMatB32x16I8;
	typedef int CoopMatAcc16I32;
	typedef uint CoopMatA8x32I8;
	typedef int CoopMatAcc8I32;
}

//Off SPIR-V with __OXC_EXT_I8 the int8 macros are inert: loads give 0, stores do nothing.
#define OXC_COOPMAT_LOAD_A_8X32_I8(arr, index, stride) (0u)
#define OXC_COOPMAT_LOAD_ACC_8_I32(arr, index, stride) (0)
#define OXC_COOPMAT_SPLAT_ACC_8_I32(value) (0)
#define OXC_COOPMAT_MUL_ADD_8X32_I8(a, b, c) (c)
#define OXC_COOPMAT_STORE_ACC_8_I32(arr, index, stride, acc) ((void) (acc))
#define OXC_COOPMAT_EXTRACT_ACC_8_I32(acc, index) (0)

#define OXC_COOPMAT_LOAD_A_16X32_I8(arr, index, stride) (0u)
#define OXC_COOPMAT_LOAD_B_32X16_I8_COL(arr, index, stride) (0u)
#define OXC_COOPMAT_LOAD_ACC_16_I32(arr, index, stride) (0)
#define OXC_COOPMAT_SPLAT_ACC_16_I32(value) (0)
#define OXC_COOPMAT_MUL_ADD_16X32_I8(a, b, c) (c)
#define OXC_COOPMAT_STORE_ACC_16_I32(arr, index, stride, acc) ((void) (acc))
#define OXC_COOPMAT_EXTRACT_ACC_16_I32(acc, index) (0)

#endif
