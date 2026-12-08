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

//ShaderClock: oxc::ReadClockSubgroup and oxc::ReadClockDevice, each declared by its own extension and returning the
// 64 bit count as low then high U32.
//SPIR-V is an inline OpReadClockKHR. DXIL holds the AMD and the NVIDIA path, and OxC3 links each vendor as the uniform
// $$_oxcVendor (an ESHVendor), which folds the other vendor's intrinsics away. Without it only the reflection pass runs.
//Only the difference of two reads of one scope means anything, and only modulo 2^32: a device may carry only the low
// 32 bits. A read may be moved to its first use: bracket timed code with a memory barrier on each side.
//AMD intrinsics adapted from https://github.com/GPUOpen-LibrariesAndSDKs/AGS_SDK, MIT, Copyright (c) 2025 Advanced Micro
// Devices, Inc. NVIDIA special registers adapted from https://github.com/NVIDIA/nvapi, MIT, Copyright (c) 2019 - 2024
// NVIDIA CORPORATION & AFFILIATES. Both under the MIT permission notice of those repositories.

#pragma once
#include "@types.hlsli"

#if defined($$_oxcVendor) && !defined(__spirv__)

	//The reserved UAV of AGS_DX12_SHADER_INTRINSICS_SPACE_ID; no real resource.

	RWByteAddressBuffer AmdExtD3DShaderIntrinsicsUAV : register(u0, space2147420894);

	//The fake UAV of NvShaderExtnStruct, at the slot and space the device registers for NVAPI; no real resource.

	struct NvShaderExtnStruct {
		U32 opcode, rid, sid;
		U32x4 dst1u, src3u, src4u, src5u, src0u, src1u, src2u, dst0u;
		U32 markUavRef, numOutputsForIncCounter;
		F32 padding1[27];
	};

	RWStructuredBuffer<NvShaderExtnStruct> g_NvidiaExt : register(u0, space2147420895);

	namespace oxc {

		//Keep in step with ESHVendor_AMD

		static const U32 VendorAmd = 1;

		U32 AmdIntrinsic(U32 opcode, U32 phase) {
			U32 result;
			AmdExtD3DShaderIntrinsicsUAV.InterlockedCompareExchange((5u << 28) | (phase << 24) | opcode, 0, 0, result);
			return result;
		}

		//0x1F is the shader engine's timestamp clock and 0x20 the real time clock all invocations share.

		U32x2 AmdClock(U32 opcode) {
			return U32x2(AmdIntrinsic(opcode, 0), AmdIntrinsic(opcode, 1));
		}

		//NV_EXTN_OP_GET_SPECIAL with NV_SPECIALOP_GLOBAL_TIMER_LO (9) or NV_SPECIALOP_GLOBAL_TIMER_HI (10).

		U32 NvGetSpecial(U32 subOpcode) {
			U32 index = g_NvidiaExt.IncrementCounter();
			g_NvidiaExt[index].opcode = 19;
			g_NvidiaExt[index].src0u.x = subOpcode;
			return g_NvidiaExt.IncrementCounter();
		}

		//High, low, high: a carry of the low word between the reads changes the high word, which reads low again.

		U32x2 NvClock() {

			const U32 high = NvGetSpecial(10);
			U32 low = NvGetSpecial(9);
			const U32 high1 = NvGetSpecial(10);

			if(high != high1)
				low = NvGetSpecial(9);

			return U32x2(low, high1);
		}

		#ifdef __OXC_EXT_SHADERCLOCKSUBGROUP
			U32x2 ReadClockSubgroup() { return AmdClock(0x1F); }
		#endif

		#ifdef __OXC_EXT_SHADERCLOCKDEVICE
			U32x2 ReadClockDevice() {

				if($$_oxcVendor == VendorAmd)
					return AmdClock(0x20);

				return NvClock();
			}
		#endif
	}

#else

	namespace oxc {

		[[vk::ext_capability(/* ShaderClockKHR */ 5055)]]
		[[vk::ext_extension("SPV_KHR_shader_clock")]]
		[[vk::ext_instruction(/* OpReadClockKHR */ 5056)]]
		U32x2 ReadClockKHR(U32 scope);

		#ifdef __OXC_EXT_SHADERCLOCKSUBGROUP
			U32x2 ReadClockSubgroup() { return ReadClockKHR(MemoryScope_Subgroup); }
		#endif

		#ifdef __OXC_EXT_SHADERCLOCKDEVICE
			U32x2 ReadClockDevice() { return ReadClockKHR(MemoryScope_Device); }
		#endif
	}

#endif
