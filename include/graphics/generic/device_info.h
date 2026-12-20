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

//graphics/generic/device_info.h

#pragma once
#include "graphics/generic/graphics_types.h"
#include "types/container/string.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef enum ETextureFormat ETextureFormat;
typedef enum EDepthStencilFormat EDepthStencilFormat;
typedef struct CharString CharString;

typedef enum EGraphicsDeviceType {
	EGraphicsDeviceType_Dedicated,
	EGraphicsDeviceType_Integrated,
	EGraphicsDeviceType_Simulated,
	EGraphicsDeviceType_CPU,
	EGraphicsDeviceType_Other
} EGraphicsDeviceType;

typedef enum EGraphicsVendorId {
	EGraphicsVendorId_NV,
	EGraphicsVendorId_AMD,
	EGraphicsVendorId_ARM,
	EGraphicsVendorId_QCOM,
	EGraphicsVendorId_INTC,
	EGraphicsVendorId_IMGT,
	EGraphicsVendorId_MSFT,
	EGraphicsVendorId_APPL,
	EGraphicsVendorId_SMSG,
	EGraphicsVendorId_HWEI,
	EGraphicsVendorId_GOGL,
	EGraphicsVendorId_MESA,
	EGraphicsVendorId_Unknown
} EGraphicsVendorId;

typedef enum EGraphicsVendorPCIE {
	EGraphicsVendorPCIE_NV      = 0x10DE,
	EGraphicsVendorPCIE_AMD     = 0x1002,
	EGraphicsVendorPCIE_ARM     = 0x13B5,
	EGraphicsVendorPCIE_QCOM    = 0x5143,
	EGraphicsVendorPCIE_QCOM2   = 0x4D4F4351,
	EGraphicsVendorPCIE_INTC    = 0x8086,
	EGraphicsVendorPCIE_IMGT    = 0x1010,
	EGraphicsVendorPCIE_MSFT    = 0x1414,
	EGraphicsVendorPCIE_APPL    = 0x106B,
	EGraphicsVendorPCIE_SMSG    = 0x144D,
	EGraphicsVendorPCIE_HWEI    = 0x19E5,
	EGraphicsVendorPCIE_GOGL    = 0x1AE0,
	EGraphicsVendorPCIE_MESA    = 0x10005
} EGraphicsVendorPCIE;

//The vendor ids, in EGraphicsVendorId order, so a reported id can be turned into one by index.
//U32 rather than U16 because not every id is a PCI id: Khronos hands out its own above 0x10000 for vendors
// with no PCI presence, and Mesa's 0x10005 truncates to 5 in 16 bits, which clang catches as an error.
//QCOM2 is deliberately absent, being a second id for a vendor already listed rather than another vendor.

static const U32 EGraphicsVendor_PCIE[] = {
	EGraphicsVendorPCIE_NV,
	EGraphicsVendorPCIE_AMD,
	EGraphicsVendorPCIE_ARM,
	EGraphicsVendorPCIE_QCOM,
	EGraphicsVendorPCIE_INTC,
	EGraphicsVendorPCIE_IMGT,
	EGraphicsVendorPCIE_MSFT,
	EGraphicsVendorPCIE_APPL,
	EGraphicsVendorPCIE_SMSG,
	EGraphicsVendorPCIE_HWEI,
	EGraphicsVendorPCIE_GOGL,
	EGraphicsVendorPCIE_MESA
};

//If api type is Direct3D12

typedef enum EDxGraphicsFeatures {

	EDxGraphicsFeatures_None                    = 0,

	EDxGraphicsFeatures_Reserved0               = 1 << 0,
	EDxGraphicsFeatures_ReBAR                   = 1 << 1,
	EDxGraphicsFeatures_HardwareCopyQueue       = 1 << 2,
	EDxGraphicsFeatures_WaveSize                = 1 << 3,
	EDxGraphicsFeatures_WaveSizeMinMax          = 1 << 4,
	EDxGraphicsFeatures_PAQ                     = 1 << 5,
	EDxGraphicsFeatures_ReportReBARWrites       = 1 << 6,        //A tool is attached and requires marking updates to ReBAR

	EDxGraphicsFeatures_TightAlignment          = 1 << 7,
	EDxGraphicsFeatures_AllowCombineHeaps       = 1 << 8,        //Some devices don't (Arc alchemist, <= Nv Pascal)

	EDxGraphicsFeatures_RGBX32fMSAA             = 1 << 9,        //3 and 4 element float MSAA

	EDxGraphicsFeatures_IndependentDevices      = 1 << 10,

	EDxGraphicsFeatures_BatchedAsyncCommandList = 1 << 11,        //ExecuteCommandLists batching across async queues

	EDxGraphicsFeatures_CacheCoherentUMA        = 1 << 12,        //UMA that snoops CPU caches, upload wants WRITE_BACK

	EDxGraphicsFeatures_AllowTearing            = 1 << 13,        //DXGI_FEATURE_PRESENT_ALLOW_TEARING: Immediate present mode

	EDxGraphicsFeatures_ReallyReportReBARWrites = EDxGraphicsFeatures_ReportReBARWrites | EDxGraphicsFeatures_ReBAR,

	EDxGraphicsFeatures_SM6_6                   = 1 << 16,        //Last bits are for shader model
	EDxGraphicsFeatures_SM6_7                   = 1 << 17,
	EDxGraphicsFeatures_SM6_8                   = 1 << 18,
	EDxGraphicsFeatures_SM6_9                   = 1 << 19,
	EDxGraphicsFeatures_SM6_10                  = 1 << 20,

	EDxGraphicsFeatures_Count                   = 21

} EDxGraphicsFeatures;

//If api type is Vulkan

typedef enum EVkGraphicsFeatures {

	EVkGraphicsFeatures_PerfQuery                = 1 << 0,
	EVkGraphicsFeatures_Maintenance4             = 1 << 1,
	EVkGraphicsFeatures_BufferDeviceAddress      = 1 << 2,
	EVkGraphicsFeatures_DriverProperties         = 1 << 3,
	EVkGraphicsFeatures_MemoryBudget             = 1 << 4,

	//VK_KHR_push_descriptor with at least OXC3_MAX_PUSH_DESCRIPTORS descriptors, so the globals buffer can be pushed
	// straight into the command buffer instead of being bound from a set allocated to hold it.
	//Named for the performance, not the capability: pushing descriptors always works, this only says the device
	// does it natively rather than through the emulation below.
	//Vulkan only, because it's the only api where this isn't a given; D3D12 has root descriptors and Metal has
	// argument buffers, so there's nothing for a caller to branch on outside of Vulkan.
	//When it's absent OxC3 uses one descriptor set per frame in flight instead,
	// which trades a push per frame for an allocation and a write during device creation.
	//Android emulators are the common case, since gfxstream drops the extension from the guest even when the
	// host driver exposes it.

	EVkGraphicsFeatures_PerformantPushDescriptor = 1 << 5,

	EVkGraphicsFeatures_Reserved6                = 1 << 6,

	//The driver can't be asked for a compacted size, so a BLAS built with ERTASBuildFlags_AllowCompaction is marked
	// compacted by its build, with no query and no copy, as a driver reporting no saving is.
	//lavapipe before Mesa 24.3.4: it crashes resetting an acceleration structure query from a command buffer (Mesa
	// issue 12289), and reports the full size as the compacted one, so nothing is lost.

	EVkGraphicsFeatures_NoCompactionQuery        = 1 << 7,

	//VK_EXT_device_address_binding_report: the address range each buffer and image is bound at, so a fault address
	// can name an image too. It reports through a debug utils messenger, which the instance then has.

	EVkGraphicsFeatures_AddressBindingReport     = 1 << 8,

	//VK_EXT_external_memory_host: memory the process allocated can be imported as device memory.

	EVkGraphicsFeatures_ExternalHostMemory       = 1 << 9,

	//VK_EXT_memory_priority: blocks carry a priority, so the OS pages staging out before acceleration structures.

	EVkGraphicsFeatures_MemoryPriority           = 1 << 10,

	//VK_EXT_pageable_device_local_memory: device local memory pages out to host memory under pressure instead of
	// failing, as every D3D12 heap does, in the order the blocks' priorities give.

	EVkGraphicsFeatures_PageableMemory           = 1 << 11,

	//VK_EXT_subgroup_size_control with compute among its stages: a compute pipeline asks for the subgroup size its
	// entry's [WaveSize] names, so the range in GraphicsDeviceCapabilities is the device's whole range.

	EVkGraphicsFeatures_SubgroupSizeControl      = 1 << 12,

	EVkGraphicsFeatures_Count                    = 13

} EVkGraphicsFeatures;

//Generic graphics features

typedef enum EGraphicsFeatures {

	EGraphicsFeatures_None                      = 0,

	//When this is turned on, the device doesn't benefit from tiled rendering.
	//This is false for mobile devices only or some chips such as QCOM on windows.
	//On desktop and various dedicated GPUs this is always true.
	//If this is false, you have to use render passes.

	EGraphicsFeatures_DirectRendering           = 1 << 0,

	EGraphicsFeatures_VariableRateShading       = 1 << 1,

	EGraphicsFeatures_MultiDrawIndirectCount    = 1 << 2,

	EGraphicsFeatures_MeshShader                = 1 << 3,          //Mesh and task shaders
	EGraphicsFeatures_GeometryShader            = 1 << 4,

	EGraphicsFeatures_SubgroupArithmetic        = 1 << 5,          //Non prefix arithmetic operations
	EGraphicsFeatures_SubgroupShuffle           = 1 << 6,

	EGraphicsFeatures_Multiview                 = 1 << 7,

	//Raytracing extensions

	EGraphicsFeatures_Raytracing                = 1 << 8,          //Requires RayPipeline or RayQuery
	EGraphicsFeatures_RayPipeline               = 1 << 9,
	EGraphicsFeatures_RayQuery                  = 1 << 10,
	EGraphicsFeatures_RayMicromapOpacity        = 1 << 11,
	EGraphicsFeatures_RayTriPosition            = 1 << 12,         //SM6.10 tri vertex position fetch (RayQuery + ray-pipeline)
	EGraphicsFeatures_RayReorder                = 1 << 13,
	EGraphicsFeatures_RayValidation             = 1 << 14,         //Debugging for raytracing validation

	EGraphicsFeatures_RaytracingFeats           =
		EGraphicsFeatures_Raytracing | EGraphicsFeatures_RayPipeline | EGraphicsFeatures_RayQuery |
		EGraphicsFeatures_RayMicromapOpacity | EGraphicsFeatures_RayTriPosition | EGraphicsFeatures_RayReorder |
		EGraphicsFeatures_RayValidation,

	//LUID for sharing devices

	EGraphicsFeatures_LUID                      = 1 << 15,

	//Other features

	EGraphicsFeatures_Wireframe                 = 1 << 16,
	EGraphicsFeatures_LogicOp                   = 1 << 17,
	EGraphicsFeatures_DualSrcBlend              = 1 << 18,

	EGraphicsFeatures_Barycentrics              = 1 << 19,        //SV_Barycentrics (SM6.1, VK_KHR_fragment_shader_barycentric)
	EGraphicsFeatures_SwapchainCompute          = 1 << 20,        //isComputeExt in createSwapchain is supported

	EGraphicsFeatures_ComputeDeriv              = 1 << 21,        //Compute derivatives (ddx/ddy)
	EGraphicsFeatures_MeshTaskTexDeriv          = 1 << 22,        //Compute derivatives in mesh/task shaders

	EGraphicsFeatures_WriteMSTexture            = 1 << 23,        //image2DMS or RWTexture2DMS
	EGraphicsFeatures_Bindless                  = 1 << 24,

	EGraphicsFeatures_SubgroupOperations        = 1 << 25,

	//SM6.10 linalg, split to mirror the oiSH extensions (CoopVec/CoopMat/CoopFP8).
	//FP16 + INT8 are the base tier of CoopVec/CoopMat; CoopFP8 is the additive FP8 tier.
	//CoopVecTraining exposes the Tier-1.1 outer-product/reduce-sum ops.

	EGraphicsFeatures_CoopVec                   = 1 << 26,        //Cooperative vectors (per-thread matvec)
	EGraphicsFeatures_CoopMat                   = 1 << 27,        //Cooperative matrix (subgroup GEMM)
	EGraphicsFeatures_CoopFP8                   = 1 << 28,        //FP8 (e4m3/e5m2) cooperative type support
	EGraphicsFeatures_CoopVecTraining           = 1 << 29,        //CoopVec training (outer-product / reduce-sum accumulate)

	//Quad subgroup ops (QuadReadAcrossX/Y/Diagonal, QuadReadLaneAt).
	//Reported separately from SubgroupShuffle by Vulkan, and separate hardware from ComputeDeriv:
	// quad ops in a COMPUTE shader need both this and ComputeDeriv, in a pixel shader only this.

	EGraphicsFeatures_SubgroupQuad              = 1 << 30,

	//Spelled as a subtraction rather than as -2147483648, which is a unary minus on a constant too large for
	// int and so an unsigned one; msvc rejects that under C4146 while clang stays quiet.

	EGraphicsFeatures_Reserved                  = -2147483647 - 1,  //Reserved for safety enum reasons

	EGraphicsFeatures_Count                     = 32

} EGraphicsFeatures;

typedef enum EGraphicsFeatures2 {

	EGraphicsFeatures2_None                     = 0,

	//SER (shader execution reordering) is exposed as two separate capabilities.
	//EGraphicsFeatures_RayReorder means the API (dx::HitObject / ReorderThread) is available.
	//It's always valid to call, but may be a no-op on some hardware.
	//This bit means the device actually PERFORMS the reordering, so it's worth restructuring shaders around it.
	//D3D12: OPTIONS22.ShaderExecutionReorderingActuallyReorders; Vulkan: rayTracingInvocationReorderReorderingHint.

	EGraphicsFeatures2_RayReorderActual         = 1 << 0,

	//Full bindless: shaders index the descriptor heap directly, without a fixed descriptor layout.
	//D3D12: SM6.6 dynamic resources (ResourceDescriptorHeap/SamplerDescriptorHeap) + resource binding tier 3.
	//Vulkan: VK_EXT_descriptor_heap (also requires EGraphicsFeatures_Bindless for parity with D3D12).

	EGraphicsFeatures2_DescriptorHeap           = 1 << 1,

	//Mega geometry (RTXMG); Vulkan splits it into two extensions, so OxC3 exposes two bits.
	//RayClusterAS: cluster acceleration structures (CLAS/cluster BLAS).
	//D3D12: NVAPI cluster operations caps; Vulkan: VK_NV_cluster_acceleration_structure.
	//RayPartitionedTLAS: partitioned top level acceleration structures (PTLAS).
	//D3D12: NVAPI partitioned TLAS caps; Vulkan: VK_NV_partitioned_acceleration_structure.

	EGraphicsFeatures2_RayClusterAS             = 1 << 2,
	EGraphicsFeatures2_RayPartitionedTLAS       = 1 << 3,

	//GPU-driven acceleration structure builds.
	//Vulkan: vkCmdBuildAccelerationStructuresIndirectKHR (classic AS builds).
	//D3D12: set when mega geometry is, since those builds are indirect by design
	// (BUILD_BLAS_FROM_CLAS cluster op / NvAPI_D3D12_BuildRaytracingPartitionedTlasIndirect).

	EGraphicsFeatures2_RayIndirectASBuild       = 1 << 4,

	//Whether opacity micromaps (EGraphicsFeatures_RayMicromapOpacity) are likely backed by dedicated hardware
	// rather than emulated, in the same shape as RayReorderActual above.
	//Neither API exposes this: D3D12 ships OMM wholesale with RAYTRACING_TIER_1_2, Vulkan's
	// VkPhysicalDeviceOpacityMicromapFeaturesKHR is a single bool, and the subdivision level properties are no
	// help either (an Ampere 3080 reports the spec maximum of 12/12, same as hardware that has the units).
	//So this bit is a HEURISTIC rather than a query, which is why it is derived once per device instead of
	// being reported by a backend.
	//On NVIDIA the SER reordering hardware and the OMM engines arrived in the same generation, so the SER
	// reordering hint doubles as "this generation or newer".
	//Deliberately not a device ID table: an unknown future GPU that reports reordering is treated as capable
	// instead of falling off the end of a lookup, and this works on every OS unlike NVAPI.
	//Other vendors are taken at their word, so NVIDIA is the only carve out and only because Ampere is known
	// to report OMM without the units.
	//Use it to decide whether a REAL micromap is worth building; special index only OMM costs nothing either
	// way, so on a device without this bit prefer special indices over a micromap object.

	EGraphicsFeatures2_RayMicromapOpacityActual = 1 << 5,

	EGraphicsFeatures2_Reserved6                = 1 << 6,

	//GPU timestamp queries: the device can write pipeline timestamps and reports a period to turn ticks into
	// nanoseconds. Vulkan gates this on timestampComputeAndGraphics with a non zero timestampValidBits on the
	// submit queue; D3D12 has it on the graphics and compute queues at root signature level.

	EGraphicsFeatures2_Timestamps               = 1 << 7,

	//Scopes can carry a PREDICATE: a U64 in a device buffer, read when the scope executes; zero skips the
	// scope's draws and dispatches while its barriers still run. D3D12 has this in core (SetPredication);
	// Vulkan gates it on VK_EXT_conditional_rendering, which reads the low 32 bits, so writers fill the
	// full 64 bits. Without the capability a predicated scope simply runs, which is the correct
	// degradation for the skip-empty-work uses the feature exists for.

	EGraphicsFeatures2_Predication              = 1 << 8,

	//Pipeline executable introspection: the driver can hand back per-pipeline ISA disassembly + VGPR/SGPR statistics.
	//Vulkan: VK_KHR_pipeline_executable_properties (pipelineExecutableInfo).
	//Used for live shader disassembly, not rendering; device+driver dependent so it isn't golden-pinnable.

	EGraphicsFeatures2_PipelineExecutableInfo   = 1 << 9,

	//Ray traversal runs on the shader cores rather than on dedicated units. Never refuses work: it picks
	// between arms that are both correct, such as rasterized primaries against traced ones.
	//A HEURISTIC like RayMicromapOpacityActual, since neither API reports how traversal is implemented.
	//Set for NVIDIA ONLY: it is the one vendor shipping raytracing on parts without the units, and it gates
	// ray query on having them while the ray pipeline goes back to Pascal, so on NV a ray pipeline without a
	// ray query names that set. D3D12 draws the same line at raytracing tier 1.0.
	//An NV driver too old to expose ray query reads as a false positive, which costs that install the faster
	// arm and nothing else.

	EGraphicsFeatures2_RaySoftware              = 1 << 10,

	//A lost device reports what it faulted on, addresses included (docs/graphics_api.md, "Device loss").
	//DRED on D3D12, VK_EXT_device_fault on Vulkan.

	EGraphicsFeatures2_DeviceFault              = 1 << 11,

	//The graphics queue can write a 32 bit value to a buffer address, ordered before or after the work around it.
	//WriteBufferImmediate on D3D12 (direct queue support), VK_AMD_buffer_marker on Vulkan.

	EGraphicsFeatures2_WriteBufferImmediate     = 1 << 12,

	//Experiment tiers the driver claims for itself, through device extensions a driver built for experiments may
	// advertise: VK_MESA_experiment_tier1 and VK_MESA_experiment_tier2. OxC3 enables the extension and reports the
	// claim, and that is all: it gives the tiers no meaning and says nothing about what an experiment at one may use.
	//That is between the driver that claims a tier and the application relying on it. A binary declares the tier it
	// needs with [[oxc::extension("ExperimentTier1")]] (ESHExtension2), and a device whose driver doesn't claim it
	// refuses the binary, an UnsafeExperimentExecution one included, so first fit takes its fallback there.
	//Vulkan only, as D3D12 has no such extension.

	EGraphicsFeatures2_ExperimentTier1          = 1 << 13,
	EGraphicsFeatures2_ExperimentTier2          = 1 << 14,

	//Packed 4 x 8 bit integer dot products with a 32 bit accumulate in shaders (ESHExtension2_IntegerDot4x8).
	//D3D12 always, as shader model 6.4 is below the 6.5 a device needs here.
	//Vulkan with VK_KHR_shader_integer_dot_product's shaderIntegerDotProduct.

	EGraphicsFeatures2_IntegerDot4x8            = 1 << 15,

	//Cooperative matrices of 16 x 16 x 16 at subgroup scope with F16 A and B and an F32 accumulator and result, the
	// shape a quantized GEMM stages dequantized F16 tiles into.
	//Vulkan lists every shape a device runs (vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR) and the bit says this
	// one is among them, on a device that reports EGraphicsFeatures_CoopMat. D3D12 asks its wave matrix multiply query
	// for an F32 accumulator, and marks the bit experimental with the rest of the SM6.10 cooperative features.
	//The D3D12 query is compile checked only: no D3D12 device at hand reports the shape.
	//A device with CoopMat and without this bit runs the F16 accumulator shape only.

	EGraphicsFeatures2_CoopMatF32Acc            = 1 << 16,

	//Cooperative matrices of 16 x 16 x 32 at subgroup scope with signed 8 bit A and B and a signed 32 bit accumulator
	// and result, the shape an exact integer GEMM multiplies 8 bit weights and activations on.
	//Vulkan: the shape is in the list the device reports and the device has EGraphicsDataTypes_I8 (the component type),
	// on top of what CoopMat needs.
	//The integer sums are exact, so every device that runs the shape gives the same results.
	//D3D12 reports no int8 cooperative matrix yet.

	EGraphicsFeatures2_CoopMatI8                = 1 << 17,

	//The same two multiplies on the shapes of 8 rows instead of 16: 8 x 16 x 16 with F16 A and B and an F32 accumulator
	// and result (CoopMatF32AccM8), 8 x 16 x 32 with signed 8 bit A and B and a signed 32 bit accumulator and result
	// (CoopMatI8M8), the shapes Intel Xe2 lists at subgroup scope instead of the 16 row ones.
	//Set when the shape is in the Vulkan list, whatever the 16 row shape does (a device may list both).
	//CoopMatI8M8 also needs EGraphicsDataTypes_I8, as CoopMatI8 does.

	EGraphicsFeatures2_CoopMatF32AccM8          = 1 << 18,
	EGraphicsFeatures2_CoopMatI8M8              = 1 << 19,

	EGraphicsFeatures2_RaytracingFeats           =
		EGraphicsFeatures2_RayReorderActual | EGraphicsFeatures2_RayClusterAS | EGraphicsFeatures2_RayPartitionedTLAS |
		EGraphicsFeatures2_RayIndirectASBuild | EGraphicsFeatures2_RayMicromapOpacityActual | EGraphicsFeatures2_RaySoftware,

	EGraphicsFeatures2_Count                    = 20

} EGraphicsFeatures2;

typedef enum EGraphicsDataTypes {

	EGraphicsDataTypes_None                     = 0,

	//What operations are available on native data types

	EGraphicsDataTypes_F64                      = 1 << 0,
	EGraphicsDataTypes_I64                      = 1 << 1,
	EGraphicsDataTypes_F16                      = 1 << 2,
	EGraphicsDataTypes_I16                      = 1 << 3,

	EGraphicsDataTypes_AtomicI64                = 1 << 4,
	EGraphicsDataTypes_AtomicF32                = 1 << 5,
	EGraphicsDataTypes_AtomicF64                = 1 << 6,

	//What texture formats are available
	//These can be both supported.

	EGraphicsDataTypes_ASTC                     = 1 << 7,            //If false, BCn has to be supported
	EGraphicsDataTypes_BCn                      = 1 << 8,            //If false, ASTC has to be supported

	//If render targets can have MSAA8x or 2x.

	EGraphicsDataTypes_MSAA2x                   = 1 << 9,
	EGraphicsDataTypes_MSAA8x                   = 1 << 10,

	//Formats for use other than just vertex buffer usage

	EGraphicsDataTypes_RGB32f                   = 1 << 11,
	EGraphicsDataTypes_RGB32i                   = 1 << 12,
	EGraphicsDataTypes_RGB32u                   = 1 << 13,

	//Depth stencil

	EGraphicsDataTypes_D24S8                    = 1 << 14,
	EGraphicsDataTypes_S8                       = 1 << 15,

	EGraphicsDataTypes_D32S8                    = 1 << 16,

	//Linear filtering is a SEPARATE capability from being able to sample a format at all, and Vulkan only
	// mandates it for a subset. Every format below can be sampled everywhere OxC3 runs; these bits say
	// whether a linear sampler over one does anything, since a device without it either fails validation
	// or silently point samples.
	//
	//Two bits and not one: the hardware that lacks each is almost disjoint. Measured over the devices
	// reporting Vulkan 1.1+ within a year, 42 lack the 16 bit norm filter and 40 lack the 32 bit float one,
	// and only 9 lack both, because it splits by vendor. ARM (Mali) filters 32 bit float but not 16 bit
	// norm; Qualcomm (Adreno) is the mirror image. Folding them together would deny each vendor the half
	// it actually supports.

	EGraphicsDataTypes_LinearFilter16Norm       = 1 << 17,        //R16, RG16, RGBA16 and their snorm twins
	EGraphicsDataTypes_LinearFilter32f          = 1 << 18,        //R32f, RG32f, RGBA32f

	//RGB9E5 splits cleanly in two: SAMPLING it (and filtering it) is available on effectively everything,
	// measured at 100% of Vulkan 1.1+ devices reporting within a year, so reading needs no bit and OxC3
	// requires it. WRITING is the optional half, around a quarter of devices for storage and a third for
	// render targets, so anything that produces the format rather than consuming it has to check this and
	// carry a fallback.

	EGraphicsDataTypes_WriteRGB9E5              = 1 << 19,

	//8 bit integer arithmetic types in shaders: Vulkan's shaderInt8 (VK_KHR_shader_float16_int8), the SPIR-V Int8
	// capability (ESHExtension2_I8).
	//DXIL has no 8 bit scalar type (8 bit data is packed into 32 bit words there), so D3D12 never reports it.

	EGraphicsDataTypes_I8                       = 1 << 20,

	EGraphicsDataTypes_Count                    = 21

} EGraphicsDataTypes;

typedef struct GraphicsDeviceCapFlags {

	EGraphicsFeatures features;
	EGraphicsFeatures2 features2;

	EGraphicsDataTypes dataTypes;
	U32 featuresExt;                //Extended device features, API dependent

} GraphicsDeviceCapFlags;

//This struct represents the abilities a graphics device has.

typedef struct GraphicsDeviceCapabilities {

	GraphicsDeviceCapFlags flags;

	//Subsets of flags.features and flags.features2 that are experimental/preview on this device+build
	// (not final; can change or be removed across SDK/driver updates).
	//On D3D12 the SM6.10-gated cooperative features land here
	// (enabled via the preview SDK + D3D12ExperimentalShaderModels + Developer Mode).
	//On Vulkan they're real extensions, so this stays empty.
	EGraphicsFeatures experimentalFeatures;
	EGraphicsFeatures2 experimentalFeatures2;

	F32 timestampPeriod;            //Nanoseconds per GPU timestamp tick under EGraphicsFeatures2_Timestamps, else 0

	//The wave sizes a compute shader's [WaveSize] can name, in lanes: every power of two from min to max.
	//On Vulkan without EVkGraphicsFeatures_SubgroupSizeControl both are the device's one subgroup size.
	//Both are zero when SubgroupOperations is disabled. waveSizeDefault is Vulkan's native subgroup size,
	// or zero for an api without a fixed subgroup size.

	U8 waveSizeMin, waveSizeMax;
	U8 waveSizeDefault;
	U8 padding;

	U64 dedicatedMemory;            //Memory accessible directly to the device
	U64 sharedMemory;               //Memory accessible through the CPU (can be equal to dedicatedMemory if iGPU or CPU)

	U64 maxBufferSize;
	U64 maxAllocationSize;
	U64 maxBufferDescriptorRange;        //Most bytes one buffer descriptor may span
	U64 minBufferViewOffsetAlignment;    //A buffer descriptor's start is a multiple of this (a power of two, at least 4)

} GraphicsDeviceCapabilities;

//Why OxC3 refuses an adapter (GraphicsDeviceInfo::ignored); see docs/graphics_api.md.

typedef enum EGraphicsDeviceIgnored {
	EGraphicsDeviceIgnored_None         = 0,
	EGraphicsDeviceIgnored_Env          = 1 << 0,        //OXC3_GPU_IGNORE lists its PCI address
	EGraphicsDeviceIgnored_Unreachable  = 1 << 1         //off the bus: the platform finds its PCI config space reading all ones
} EGraphicsDeviceIgnored;

//The device info struct represents a physical device.

typedef struct GraphicsDeviceInfo {

	C8 name[256];
	C8 driverInfo[256];             //Can be empty if unsupported

	EGraphicsDeviceType type;
	EGraphicsVendorId vendor;

	U64 id;

	GraphicsDeviceCapabilities capabilities;

	U64 luid;                       //Check SupportsLUID

	U64 uuid[2];                    //If UUIDs aren't supported, uuid[0] will be luid and uuid[1] will be 0

	void *ext;

	//PCI address: domain << 16 | bus << 8 | device << 3 | function, U64_MAX where the address can't be had: a Vulkan
	// driver without VK_EXT_pci_bus_info such as lavapipe, or a D3D12 adapter whose kernel query fails. Every backend
	// sets it, as 0 is a real address.

	U64 pciSlot;

	EGraphicsDeviceIgnored ignored;        //Why OxC3 refuses the adapter, None for an adapter it can use
	U32 padding;

} GraphicsDeviceInfo;

//Defined here rather than in instance.h (which includes this header):
// a C11 forward `typedef enum EGraphicsApi EGraphicsApi;` before the definition is ill-formed C++,
// and the C++ graphics layer (graphics/graphics.hpp) includes these headers inside namespace oxc::c.

#define GRAPHICS_API_VULKAN 0
#define GRAPHICS_API_D3D12 1

typedef enum EGraphicsApi {
	EGraphicsApi_Vulkan            = GRAPHICS_API_VULKAN,
	EGraphicsApi_Direct3D12        = GRAPHICS_API_D3D12,
	//EGraphicsApi_Metal, EGraphicsApi_WebGPU,
	EGraphicsApi_Count
} EGraphicsApi;

void GraphicsDeviceInfo_print(EGraphicsApi api, const GraphicsDeviceInfo *deviceInfo, Bool printCapabilities);

//Every capability bit by name, bit indexed: entry i names 1 << i, and a bit with nothing behind it is named
// ReservedN so the tables stay dense and a name can never silently resolve to the wrong bit.
//The names are the enum's own, minus the prefix, so EGraphicsFeatures_Raytracing is "Raytracing".
//featuresExt is api dependent, which is why it takes two tables rather than one.

extern const C8 *EGraphicsFeatures_names[EGraphicsFeatures_Count];
extern const C8 *EGraphicsFeatures2_names[EGraphicsFeatures2_Count];
extern const C8 *EGraphicsDataTypes_names[EGraphicsDataTypes_Count];
extern const C8 *EVkGraphicsFeatures_names[EVkGraphicsFeatures_Count];
extern const C8 *EDxGraphicsFeatures_names[EDxGraphicsFeatures_Count];

//Clears a capability by its case-sensitive enum suffix, plus capabilities that depend on it.
//Apply this to queried device info before passing it to GraphicsDeviceRef_create.
//Only the selected api's names resolve against flags.featuresExt.
//Disabling a D3D12 shader model also disables higher models and features requiring them.
//Returns true for a recognized name, including one already disabled; false for NULL deviceInfo, an empty
// or NULL name, an invalid api, or an unknown name. False leaves the device info unchanged.

Bool GraphicsDeviceInfo_disableCapability(GraphicsDeviceInfo *deviceInfo, EGraphicsApi api, CharString name);

//If a texture and render texture can be created with the format.
Bool GraphicsDeviceInfo_supportsFormat(const GraphicsDeviceInfo *deviceInfo, ETextureFormat format);

//If a render texture can be created with the format.
Bool GraphicsDeviceInfo_supportsRenderTextureFormat(const GraphicsDeviceInfo *deviceInfo, ETextureFormat format);

//If a texture format is allowed as a vertex attribute
Bool GraphicsDeviceInfo_supportsFormatVertexAttribute(ETextureFormat format);

//Whether a LINEAR sampler over this format actually filters, which is not implied by supportsFormat:
// the formats this can answer false for are all sampleable everywhere OxC3 runs.
//Only meaningful for a sampled texture; point sampling and every non sampling use are unaffected.

Bool GraphicsDeviceInfo_supportsFormatLinearFilter(const GraphicsDeviceInfo *deviceInfo, ETextureFormat format);

Bool GraphicsDeviceInfo_supportsDepthStencilFormat(const GraphicsDeviceInfo *deviceInfo, EDepthStencilFormat format);

//PCI addresses (GraphicsDeviceInfo::pciSlot) as text, and the adapters OxC3 ignores.

#define GRAPHICS_PCI_SLOT_CHARS 17        //What GraphicsDeviceInfo_formatPciSlot writes at most, its null terminator included

//One PCI address: domain:bus:device.function as lspci -D and sysfs write it (0000:c6:00.0), bus:device.function with
// domain 0 (c6:00.0), or either with an underscore for every separator (0000_c6_00_0, which a file name can hold).
//The domain has 4 to 8 hex digits, the bus and the device 2 (a device below 0x20) and the function 1 (0 to 7), in either
// case. Anything else is refused, spaces around the address included: false, with *pciSlot left as it was.

Bool GraphicsDeviceInfo_parsePciSlot(CharString str, U64 *pciSlot);

//pciSlot as domain:bus:device.function in lower case with a domain of at least 4 digits, the way sysfs names the device
// (0000:c6:00.0), or "unknown" for U64_MAX.

void GraphicsDeviceInfo_formatPciSlot(U64 pciSlot, C8 result[GRAPHICS_PCI_SLOT_CHARS]);

//Whether list names pciSlot: PCI addresses in any form of GraphicsDeviceInfo_parsePciSlot, separated by commas, each one
// trimmed of whitespace, empty entries skipped. An unknown slot (U64_MAX) is never named.
//An entry that isn't an address names nothing.

Bool GraphicsDeviceInfo_pciListContains(CharString list, U64 pciSlot);

//The EGraphicsDeviceIgnored bits of the adapter at pciSlot: Env when ignoreList (OXC3_GPU_IGNORE's value, read as
// GraphicsDeviceInfo_pciListContains reads it) names it, Unreachable when the platform finds the card off
// the bus (its PCI config space reads all ones; a platform that can't check never sets it).
//Best effort and read only: a config space that can't be read counts as reachable. None for an unknown slot (U64_MAX).
//GraphicsInstance_getDeviceInfos fills GraphicsDeviceInfo::ignored with this.

EGraphicsDeviceIgnored GraphicsDeviceInfo_findIgnored(CharString ignoreList, U64 pciSlot);

//What the reasons say in a log line or a skip message ("OXC3_GPU_IGNORE lists it", ...); never NULL.

const C8 *EGraphicsDeviceIgnored_reason(EGraphicsDeviceIgnored ignored);

//The check GraphicsDeviceRef_create starts with, for a caller that wants to refuse an adapter before it loads anything.
//It fails with Unsupported when info->ignored is set or a fresh GraphicsDeviceInfo_findIgnored over OXC3_GPU_IGNORE finds a
// reason, so a card that dropped off the bus after the enumeration is refused too. errorSubId is 1 for an adapter off
// the bus, 0 for one the list names.

Bool GraphicsDeviceInfo_checkUsable(const GraphicsDeviceInfo *info, const Allocator *alloc, Error *e_rr);

#ifdef __cplusplus
	}
#endif
