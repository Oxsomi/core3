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

//graphics/vulkan/generic/vk_device.c

#include "types/container/list_impl.h"
#include "graphics/vulkan/vk_interface.h"
#include "graphics/vulkan/vk_device.h"
#include "graphics/vulkan/vk_instance.h"
#include "graphics/vulkan/vk_swapchain.h"
#include "graphics/vulkan/vk_buffer.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/instance.h"
#include "graphics/generic/swapchain.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/descriptor_layout.h"
#include "types/container/string.h"
#include "types/base/string_read_helper.h"
#include "platforms/logx.h"
#include "platforms/platform.h"
#include "platforms/window.h"
#include "types/base/buffer_base.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"

TListImpl(VkCommandAllocator);
TListImpl(VkSemaphore);
TListImpl(VkResult);
TListImpl(VkSwapchainKHR);
TListImpl(VkPipelineStageFlags);
TListImpl(VkDescriptorPool);
TListImpl(VkQueryPool);

#define bindNextVkStruct(T, condition, ...) \
	T tmp##T = __VA_ARGS__;                 \
											\
	if(condition) {                         \
		*currPNext = &tmp##T;               \
		currPNext = &tmp##T.pNext;          \
	}

TList(VkDeviceQueueCreateInfo);
TList(VkQueueFamilyProperties);
TListImpl(VkDeviceQueueCreateInfo);
TListImpl(VkQueueFamilyProperties);

TList(VkDeviceFaultAddressInfoEXT);
TList(VkDeviceFaultVendorInfoEXT);
TListImpl(VkDeviceFaultAddressInfoEXT);
TListImpl(VkDeviceFaultVendorInfoEXT);

//Declared only, since vk_instance.c in the same library provides the implementation.

TList(VkExtensionProperties);

TListImpl(VkDescriptorBufferInfo);
TListImpl(VkDescriptorImageInfo);
TListImpl(VkAccelerationStructureKHR);
TListImpl(VkCommandBuffer);
TListImpl(VkReplayState);
TListImpl(VkReplayKept);
TListImpl(VkReplayRetired);
TListImpl(VkReplayTiming);
TListImpl(VkDescriptorTableRange);

#define getVkFunctionDevice(label, function, result) {                                          \
																								\
	PFN_vkVoidFunction v = instanceExt->getDeviceProcAddr(deviceExt->device, #function);        \
																								\
	if(!v)                                                                                      \
		retError(clean, Error_nullPointer(0, "getVkFunction() " #function " failed"));          \
																								\
	*(void**)&result = (void*) v;                                                               \
} (void) 0

//Names the extensions vkCreateDevice refused, since it only reports that one of them was missing.
//Most are requested because the device advertised them, but the raytracing, render pass and depth stencil resolve
// ones are requested off a feature bit instead, so those can be asked for on a device that never offered them.

static Bool VkGraphicsDevice_logMissingExtensions(
	const VkGraphicsInstance *instanceExt,
	VkPhysicalDevice physicalDevice,
	const ListConstC8 *requested,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	ListVkExtensionProperties supported = (ListVkExtensionProperties) { 0 };
	U32 count = 0;

	gotoIfError3(clean, checkVkError(
		instanceExt->enumerateDeviceExtensionProperties(physicalDevice, NULL, &count, NULL), e_rr
	));

	gotoIfError3(clean, ListVkExtensionProperties_resize(&supported, count, alloc, e_rr));

	gotoIfError3(clean, checkVkError(
		instanceExt->enumerateDeviceExtensionProperties(physicalDevice, NULL, &count, supported.ptrNonConst), e_rr
	));

	for (U64 i = 0; i < requested->length; ++i) {

		const CharString name = CharString_createRefCStrConst(requested->ptr[i]);
		Bool found = false;

		for (U64 j = 0; j < supported.length && !found; ++j)
			found = CharString_equalsCStringSensitive(&name, supported.ptr[j].extensionName);

		if(!found)
			Log_errorLnx("Vulkan: vkCreateDevice() requires %s, which this device doesn't support", requested->ptr[i]);
	}

clean:
	ListVkExtensionProperties_free(&supported, alloc);
	return s_uccess;
}

static void VkGraphicsDevice_createBreadcrumbs(GraphicsDevice *device, VkGraphicsDevice *deviceExt) {

	const U64 size = GRAPHICS_BREADCRUMB_BYTES;          //Whole pages from the OS, so any driver can import them
	const VkExternalMemoryHandleTypeFlagBits handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;

	deviceExt->breadcrumbHost = Platform_allocPages(size);

	VkMemoryHostPointerPropertiesEXT hostProps = (VkMemoryHostPointerPropertiesEXT) {
		.sType = VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT
	};

	const VkExternalMemoryBufferCreateInfo external = (VkExternalMemoryBufferCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,
		.handleTypes = handleType
	};

	const VkBufferCreateInfo bufferInfo = (VkBufferCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.pNext = &external,
		.size = size,
		.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE
	};

	if (
		!deviceExt->breadcrumbHost ||
		deviceExt->getMemoryHostPointerProperties(
			deviceExt->device, handleType, deviceExt->breadcrumbHost, &hostProps
		) != VK_SUCCESS ||
		deviceExt->createBuffer(deviceExt->device, &bufferInfo, NULL, &deviceExt->breadcrumbBuffer) != VK_SUCCESS
	) {
		Log_warnLnx("Vulkan: breadcrumbs couldn't be set up, a lost device won't say which scope it was in");
		return;
	}

	VkBufferMemoryRequirementsInfo2 reqInfo = (VkBufferMemoryRequirementsInfo2) {
		.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2,
		.buffer = deviceExt->breadcrumbBuffer
	};

	VkMemoryRequirements2 req = (VkMemoryRequirements2) { .sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2 };
	deviceExt->getBufferMemoryRequirements2(deviceExt->device, &reqInfo, &req);

	const U32 types = hostProps.memoryTypeBits & req.memoryRequirements.memoryTypeBits;

	const VkImportMemoryHostPointerInfoEXT import = (VkImportMemoryHostPointerInfoEXT) {
		.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT,
		.handleType = handleType,
		.pHostPointer = deviceExt->breadcrumbHost
	};

	//Host coherent, or the GPU's writes may sit in a cache nobody can flush once the device is lost; not device local
	// where there is a choice, since these are read by the CPU.

	const VkMemoryPropertyFlags coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	U32 typeIndex = U32_MAX;

	for(U32 i = 0; i < deviceExt->memoryProperties.memoryTypeCount; ++i) {

		const VkMemoryPropertyFlags flags = deviceExt->memoryProperties.memoryTypes[i].propertyFlags;

		if(!(types >> i & 1) || (flags & coherent) != coherent)
			continue;

		if(typeIndex == U32_MAX || !(flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
			typeIndex = i;

		if(!(flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
			break;
	}

	const VkMemoryAllocateInfo allocInfo = (VkMemoryAllocateInfo) {
		.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		.pNext = &import,
		.allocationSize = size,
		.memoryTypeIndex = typeIndex
	};

	if (
		typeIndex == U32_MAX ||
		deviceExt->allocateMemory(deviceExt->device, &allocInfo, NULL, &deviceExt->breadcrumbMemory) != VK_SUCCESS ||
		deviceExt->bindBufferMemory(deviceExt->device, deviceExt->breadcrumbBuffer, deviceExt->breadcrumbMemory, 0) !=
		VK_SUCCESS
	) {
		Log_warnLnx("Vulkan: breadcrumbs couldn't be set up, a lost device won't say which scope it was in");
		return;
	}

	device->breadcrumbs = (U32*) deviceExt->breadcrumbHost;
}

Bool VK_WRAP_FUNC(GraphicsDevice_init)(
	const GraphicsInstance *instance,
	const GraphicsDeviceInfo *physicalDevice,
	GraphicsDeviceRef **deviceRef,
	Error *e_rr
) {

	const Allocator *alloc = instance->alloc;

	Bool s_uccess = true;

	const VkGraphicsInstance *instanceExt = GraphicsInstance_ext(instance, Vk);
	(void) instanceExt;

	EGraphicsFeatures feat = physicalDevice->capabilities.flags.features;
	EGraphicsFeatures2 feat2 = physicalDevice->capabilities.flags.features2;
	EVkGraphicsFeatures featEx = physicalDevice->capabilities.flags.featuresExt;
	EGraphicsDataTypes types = physicalDevice->capabilities.flags.dataTypes;

	VkPhysicalDeviceFeatures features = (VkPhysicalDeviceFeatures) {

		.fullDrawIndexUint32 = true,
		.imageCubeArray = true,
		.independentBlend = true,

		.geometryShader = (Bool) (feat & EGraphicsFeatures_GeometryShader),
		.tessellationShader = true,

		.multiDrawIndirect = true,
		.sampleRateShading = true,
		.shaderStorageImageReadWithoutFormat = true,
		.shaderStorageImageWriteWithoutFormat = true,

		.drawIndirectFirstInstance = true,
		.depthClamp = true,
		.depthBiasClamp = true,
		.samplerAnisotropy = true,

		.textureCompressionASTC_LDR = (Bool) (types & EGraphicsDataTypes_ASTC),
		.textureCompressionBC = (Bool) (types & EGraphicsDataTypes_BCn),

		.shaderUniformBufferArrayDynamicIndexing = true,
		.shaderSampledImageArrayDynamicIndexing = true,
		.shaderStorageBufferArrayDynamicIndexing = true,
		.shaderStorageImageArrayDynamicIndexing = true,

		.shaderFloat64 = (Bool) (types & EGraphicsDataTypes_F64),
		.shaderInt64 = (Bool) (types & EGraphicsDataTypes_I64),
		.shaderInt16 = true,

		.fillModeNonSolid = (Bool) (feat & EGraphicsFeatures_Wireframe),
		.logicOp = (Bool) (feat & EGraphicsFeatures_LogicOp),
		.dualSrcBlend = (Bool) (feat & EGraphicsFeatures_DualSrcBlend),
		.shaderStorageImageMultisample = (Bool) (feat & EGraphicsFeatures_WriteMSTexture)
	};

	VkPhysicalDeviceFeatures2 features2 = (VkPhysicalDeviceFeatures2) {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
		.features = features
	};

	void **currPNext = &features2.pNext;

	bindNextVkStruct(
		VkPhysicalDeviceDescriptorIndexingFeatures,
		feat & EGraphicsFeatures_Bindless,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES,
			.shaderUniformTexelBufferArrayDynamicIndexing = true,
			.shaderStorageTexelBufferArrayDynamicIndexing = true,
			.shaderUniformBufferArrayNonUniformIndexing = true,
			.shaderSampledImageArrayNonUniformIndexing = true,
			.shaderStorageBufferArrayNonUniformIndexing = true,
			.shaderStorageImageArrayNonUniformIndexing = true,
			.shaderUniformTexelBufferArrayNonUniformIndexing = true,
			.shaderStorageTexelBufferArrayNonUniformIndexing = true,
			.descriptorBindingSampledImageUpdateAfterBind = true,
			.descriptorBindingStorageImageUpdateAfterBind = true,
			.descriptorBindingStorageBufferUpdateAfterBind = true,
			.descriptorBindingUniformTexelBufferUpdateAfterBind = true,
			.descriptorBindingStorageTexelBufferUpdateAfterBind = true,
			.descriptorBindingUpdateUnusedWhilePending = true,
			.descriptorBindingPartiallyBound = true,
			.descriptorBindingVariableDescriptorCount = true,
			.runtimeDescriptorArray = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDevicePerformanceQueryFeaturesKHR,
		physicalDevice->capabilities.flags.featuresExt & EVkGraphicsFeatures_PerfQuery,
		(VkPhysicalDevicePerformanceQueryFeaturesKHR) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PERFORMANCE_QUERY_FEATURES_KHR,
			.performanceCounterQueryPools = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceBufferDeviceAddressFeaturesKHR,
		physicalDevice->capabilities.flags.featuresExt & EVkGraphicsFeatures_BufferDeviceAddress,
		(VkPhysicalDeviceBufferDeviceAddressFeaturesKHR) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES_KHR,
			.bufferDeviceAddress = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceConditionalRenderingFeaturesEXT,
		feat2 & EGraphicsFeatures2_Predication,
		(VkPhysicalDeviceConditionalRenderingFeaturesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT,
			.conditionalRendering = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceFaultFeaturesEXT,
		feat2 & EGraphicsFeatures2_DeviceFault,
		(VkPhysicalDeviceFaultFeaturesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT,
			.deviceFault = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceMemoryPriorityFeaturesEXT,
		featEx & EVkGraphicsFeatures_MemoryPriority,
		(VkPhysicalDeviceMemoryPriorityFeaturesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PRIORITY_FEATURES_EXT,
			.memoryPriority = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDevicePageableDeviceLocalMemoryFeaturesEXT,
		featEx & EVkGraphicsFeatures_PageableMemory,
		(VkPhysicalDevicePageableDeviceLocalMemoryFeaturesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PAGEABLE_DEVICE_LOCAL_MEMORY_FEATURES_EXT,
			.pageableDeviceLocalMemory = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceSubgroupSizeControlFeaturesEXT,
		featEx & EVkGraphicsFeatures_SubgroupSizeControl,
		(VkPhysicalDeviceSubgroupSizeControlFeaturesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES_EXT,
			.subgroupSizeControl = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceShaderIntegerDotProductFeatures,
		feat2 & EGraphicsFeatures2_IntegerDot4x8,
		(VkPhysicalDeviceShaderIntegerDotProductFeatures) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_FEATURES,
			.shaderIntegerDotProduct = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceAddressBindingReportFeaturesEXT,
		featEx & EVkGraphicsFeatures_AddressBindingReport,
		(VkPhysicalDeviceAddressBindingReportFeaturesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ADDRESS_BINDING_REPORT_FEATURES_EXT,
			.reportAddressBinding = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceSynchronization2Features,
		true,
		(VkPhysicalDeviceSynchronization2Features) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
			.synchronization2 = true
		}
	)

	//Required (vk_instance.c): DXIL's buffer layout, which every OxC3 shader is compiled with

	bindNextVkStruct(
		VkPhysicalDeviceScalarBlockLayoutFeatures,
		true,
		(VkPhysicalDeviceScalarBlockLayoutFeatures) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SCALAR_BLOCK_LAYOUT_FEATURES,
			.scalarBlockLayout = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceDynamicRenderingFeatures,
		feat & EGraphicsFeatures_DirectRendering,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
			.dynamicRendering = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceMeshShaderFeaturesEXT,
		feat & EGraphicsFeatures_MeshShader,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT,
			.meshShader = true,
			.taskShader = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceMultiviewFeatures,
		feat & EGraphicsFeatures_Multiview,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES,
			.multiview = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceFragmentShadingRateFeaturesKHR,
		feat & EGraphicsFeatures_VariableRateShading,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR,
			.pipelineFragmentShadingRate = true,
			.attachmentFragmentShadingRate = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceAccelerationStructureFeaturesKHR,
		feat & EGraphicsFeatures_Raytracing,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR,
			.accelerationStructure = true,
			.descriptorBindingAccelerationStructureUpdateAfterBind = true,
			.accelerationStructureIndirectBuild = !!(feat2 & EGraphicsFeatures2_RayIndirectASBuild)
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceRayQueryFeaturesKHR,
		feat & EGraphicsFeatures_RayQuery,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR,
			.rayQuery = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceRayTracingValidationFeaturesNV,
		feat & EGraphicsFeatures_RayValidation,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_VALIDATION_FEATURES_NV,
			.rayTracingValidation = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceRayTracingPipelineFeaturesKHR,
		feat & EGraphicsFeatures_RayPipeline,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR,
			.rayTracingPipeline = true,
			.rayTraversalPrimitiveCulling = true,
			.rayTracingPipelineTraceRaysIndirect = true
		}
	)

	//No NV fallback: on an SDK without the EXT struct the RayReorder claim can never be set (the feature
	// query site skips it), so there is nothing to chain.

	#ifdef VK_EXT_RAY_TRACING_INVOCATION_REORDER_EXTENSION_NAME
		bindNextVkStruct(
			VkPhysicalDeviceRayTracingInvocationReorderFeaturesEXT,
			feat & EGraphicsFeatures_RayReorder,
			{
				.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_INVOCATION_REORDER_FEATURES_EXT,
				.rayTracingInvocationReorder = true
			}
		)
	#endif

	bindNextVkStruct(
		VkPhysicalDeviceOpacityMicromapFeaturesKHR,
		feat & EGraphicsFeatures_RayMicromapOpacity,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPACITY_MICROMAP_FEATURES_KHR,
			.micromap = true
		}
	)

	//8-bit OMM indices are legal wherever micromaps are, which needs VK_INDEX_TYPE_UINT8

	bindNextVkStruct(
		VkPhysicalDeviceIndexTypeUint8FeaturesKHR,
		feat & EGraphicsFeatures_RayMicromapOpacity,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INDEX_TYPE_UINT8_FEATURES_KHR,
			.indexTypeUint8 = true
		}
	)

	//A micromap array is created through vkCreateAccelerationStructure2KHR, which this feature gates

	bindNextVkStruct(
		VkPhysicalDeviceDeviceAddressCommandsFeaturesKHR,
		feat & EGraphicsFeatures_RayMicromapOpacity,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEVICE_ADDRESS_COMMANDS_FEATURES_KHR,
			.deviceAddressCommands = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceCooperativeVectorFeaturesNV,
		feat & EGraphicsFeatures_CoopVec,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_VECTOR_FEATURES_NV,
			.cooperativeVector = true,
			.cooperativeVectorTraining = !!(feat & EGraphicsFeatures_CoopVecTraining)
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceCooperativeMatrixFeaturesKHR,
		feat & EGraphicsFeatures_CoopMat,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR,
			.cooperativeMatrix = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceShaderFloat8FeaturesEXT,
		feat & EGraphicsFeatures_CoopFP8,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT,
			.shaderFloat8 = true,
			.shaderFloat8CooperativeMatrix = !!(feat & EGraphicsFeatures_CoopMat)
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceRayTracingPositionFetchFeaturesKHR,
		feat & EGraphicsFeatures_RayTriPosition,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR,
			.rayTracingPositionFetch = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceFragmentShaderBarycentricFeaturesKHR,
		feat & EGraphicsFeatures_Barycentrics,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_BARYCENTRIC_FEATURES_KHR,
			.fragmentShaderBarycentric = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceDescriptorHeapFeaturesEXT,
		feat2 & EGraphicsFeatures2_DescriptorHeap,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_HEAP_FEATURES_EXT,
			.descriptorHeap = true
		}
	)

	//Both derivative group modes are requested, not just the one detection happens to look at.
	//Enabling the extension alone isn't enough for a features struct: without this the device advertises
	// ComputeDeriv while neither mode is actually on, and every ddx/ddy in a compute shader is then rejected
	// by validation at vkCreateShaderModule.
	//Which mode a shader needs is DXC's choice rather than ours: it emits the quad group for an even 2D
	// thread group and the linear group otherwise, and both map to this one OxC3 feature.

	//The KHR and NV structs are aliases of one another, so either enables the feature.
	//The #ifdef only picks whichever name the SDK in use actually declares, matching how vk_instance.c queries it.

	#ifdef VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME
		bindNextVkStruct(
			VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR,
			feat & EGraphicsFeatures_ComputeDeriv,
			{
				.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR,
				.computeDerivativeGroupQuads = true,
				.computeDerivativeGroupLinear = true
			}
		)
	#else
		bindNextVkStruct(
			VkPhysicalDeviceComputeShaderDerivativesFeaturesNV,
			feat & EGraphicsFeatures_ComputeDeriv,
			{
				.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_NV,
				.computeDerivativeGroupQuads = true,
				.computeDerivativeGroupLinear = true
			}
		)
	#endif

	bindNextVkStruct(
		VkPhysicalDeviceClusterAccelerationStructureFeaturesNV,
		feat2 & EGraphicsFeatures2_RayClusterAS,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CLUSTER_ACCELERATION_STRUCTURE_FEATURES_NV,
			.clusterAccelerationStructure = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDevicePartitionedAccelerationStructureFeaturesNV,
		feat2 & EGraphicsFeatures2_RayPartitionedTLAS,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PARTITIONED_ACCELERATION_STRUCTURE_FEATURES_NV,
			.partitionedAccelerationStructure = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR,
		feat2 & EGraphicsFeatures2_PipelineExecutableInfo,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR,
			.pipelineExecutableInfo = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceShaderAtomicInt64Features,
		types & EGraphicsDataTypes_AtomicI64,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_INT64_FEATURES_KHR,
			.shaderBufferInt64Atomics = true
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceShaderAtomicFloatFeaturesEXT,
		types & (EGraphicsDataTypes_AtomicF32 | EGraphicsDataTypes_AtomicF64),
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT,
			.shaderBufferFloat32AtomicAdd = (Bool) (types & EGraphicsDataTypes_AtomicF32),
			.shaderBufferFloat32Atomics = (Bool) (types & EGraphicsDataTypes_AtomicF32),
			.shaderBufferFloat64AtomicAdd = (Bool) (types & EGraphicsDataTypes_AtomicF64),
			.shaderBufferFloat64Atomics = (Bool) (types & EGraphicsDataTypes_AtomicF64)
		}
	)

	bindNextVkStruct(
		VkPhysicalDeviceShaderFloat16Int8Features,
		types & EGraphicsDataTypes_F16,
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES_KHR,
			.shaderFloat16 = true
		}
	)

	GraphicsDevice *device = GraphicsDeviceRef_ptr(*deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	deviceExt->framesInFlight = device->framesInFlight;        //Copy so it's known at delete

	ListConstC8 extensions = (ListConstC8) { 0 };
	ListVkDeviceQueueCreateInfo queues = (ListVkDeviceQueueCreateInfo) { 0 };
	ListVkQueueFamilyProperties queueFamilies = (ListVkQueueFamilyProperties) { 0 };
	CharString tempStr = CharString_createNull();

	gotoIfError3(clean, ListConstC8_reserve(&extensions, 32, alloc, e_rr));
	gotoIfError3(clean, ListVkDeviceQueueCreateInfo_reserve(&queues, EVkCommandQueue_Count, alloc, e_rr));

	for(U64 i = 0; i < reqExtensionsNameCount; ++i)
		gotoIfError3(clean, ListConstC8_pushBack(&extensions, reqExtensionsName[i], alloc, e_rr));

	//Every extension below comes from the optional table, so nothing is ever requested that the device didn't
	// advertise during enumeration.
	//The dependency extensions used to be pushed here off a feature bit instead, which is how a device could be
	// offered a feature it advertised and then refused for an extension it never had.

	for (U64 i = 0; i < optExtensionsNameCount; ++i) {

		const C8 *ptr = optExtensionsName[i];
		Bool on = false;

		switch (i) {

			case EOptExtensions_PerfQuery:                  on = featEx & EVkGraphicsFeatures_PerfQuery;            break;
			case EOptExtensions_RayPipeline:                on = feat & EGraphicsFeatures_RayPipeline;              break;
			case EOptExtensions_RayQuery:                   on = feat & EGraphicsFeatures_RayQuery;                 break;
			case EOptExtensions_RayAcceleration:            on = feat & EGraphicsFeatures_Raytracing;               break;
			case EOptExtensions_RayReorder:                 on = feat & EGraphicsFeatures_RayReorder;               break;
			case EOptExtensions_MeshShader:                 on = feat & EGraphicsFeatures_MeshShader;               break;
			case EOptExtensions_VariableRateShading:        on = feat & EGraphicsFeatures_VariableRateShading;      break;
			case EOptExtensions_DynamicRendering:           on = feat & EGraphicsFeatures_DirectRendering;          break;

			case EOptExtensions_RayMicromapOpacity:
			case EOptExtensions_DeviceAddressCommands:
			case EOptExtensions_ExtendedDynamicState:        //device_address_commands' dependency below Vulkan 1.3
			case EOptExtensions_IndexTypeUint8:              //8-bit OMM indices
				on = feat & EGraphicsFeatures_RayMicromapOpacity;
				break;

			case EOptExtensions_AtomicF32:                    on = types & EGraphicsDataTypes_AtomicF32;                  break;
			case EOptExtensions_DeferredHostOperations:       on = feat & EGraphicsFeatures_Raytracing;                   break;
			case EOptExtensions_RaytracingValidation:         on = feat & EGraphicsFeatures_RayValidation;                break;
			case EOptExtensions_ComputeDeriv:                 on = feat & EGraphicsFeatures_ComputeDeriv;                 break;
			case EOptExtensions_Maintenance4:                 on = featEx & EVkGraphicsFeatures_Maintenance4;             break;
			case EOptExtensions_BufferDeviceAddress:          on = featEx & EVkGraphicsFeatures_BufferDeviceAddress;      break;

			//Our Vulkan 1.1 path needs VK_EXT_descriptor_indexing for VK_KHR_acceleration_structure.
			//Only the extension dependency is enabled here; descriptor indexing features still depend on Bindless.

			case EOptExtensions_Bindless:
				on = feat & (EGraphicsFeatures_Bindless | EGraphicsFeatures_Raytracing);
				break;

			case EOptExtensions_DriverProperties:             on = featEx & EVkGraphicsFeatures_DriverProperties;         break;
			case EOptExtensions_AtomicI64:                    on = types & EGraphicsDataTypes_AtomicI64;                  break;
			case EOptExtensions_F16:                          on = types & EGraphicsDataTypes_F16;                        break;
			case EOptExtensions_MultiDrawIndirectCount:       on = feat & EGraphicsFeatures_MultiDrawIndirectCount;       break;
			case EOptExtensions_MemoryBudget:                 on = featEx & EVkGraphicsFeatures_MemoryBudget;             break;
			case EOptExtensions_CooperativeVector:            on = feat & EGraphicsFeatures_CoopVec;                      break;
			case EOptExtensions_CooperativeMatrix:            on = feat & EGraphicsFeatures_CoopMat;                      break;
			case EOptExtensions_ShaderFloat8:                 on = feat & EGraphicsFeatures_CoopFP8;                      break;
			case EOptExtensions_RayTriPosition:               on = feat & EGraphicsFeatures_RayTriPosition;               break;
			case EOptExtensions_Barycentrics:                 on = feat & EGraphicsFeatures_Barycentrics;                 break;
			case EOptExtensions_DescriptorHeap:               on = feat2 & EGraphicsFeatures2_DescriptorHeap;             break;
			case EOptExtensions_RayClusterAS:                 on = feat2 & EGraphicsFeatures2_RayClusterAS;               break;
			case EOptExtensions_RayPartitionedTLAS:           on = feat2 & EGraphicsFeatures2_RayPartitionedTLAS;         break;
			case EOptExtensions_PipelineExecutableProperties: on = feat2 & EGraphicsFeatures2_PipelineExecutableInfo;     break;
			case EOptExtensions_PushDescriptor:               on = featEx & EVkGraphicsFeatures_PerformantPushDescriptor; break;
			case EOptExtensions_ConditionalRendering:         on = feat2 & EGraphicsFeatures2_Predication;                break;
			case EOptExtensions_DeviceFault:                  on = feat2 & EGraphicsFeatures2_DeviceFault;                break;
			case EOptExtensions_DeviceAddressBindingReport:   on = featEx & EVkGraphicsFeatures_AddressBindingReport;     break;
			case EOptExtensions_MemoryPriority:               on = featEx & EVkGraphicsFeatures_MemoryPriority;           break;
			case EOptExtensions_PageableMemory:               on = featEx & EVkGraphicsFeatures_PageableMemory;           break;

			case EOptExtensions_BufferMarker:                 on = feat2 & EGraphicsFeatures2_WriteBufferImmediate;       break;
			case EOptExtensions_ExperimentTier1:              on = feat2 & EGraphicsFeatures2_ExperimentTier1;            break;
			case EOptExtensions_ExperimentTier2:              on = feat2 & EGraphicsFeatures2_ExperimentTier2;            break;
			case EOptExtensions_SubgroupSizeControl:          on = featEx & EVkGraphicsFeatures_SubgroupSizeControl;      break;
			case EOptExtensions_IntegerDotProduct:            on = feat2 & EGraphicsFeatures2_IntegerDot4x8;              break;

			//Only for breadcrumbs, which also need the buffer marker

			case EOptExtensions_ExternalMemoryHost:
				on = (featEx & EVkGraphicsFeatures_ExternalHostMemory) &&
					(feat2 & EGraphicsFeatures2_WriteBufferImmediate) &&
					(device->flags & (EGraphicsDeviceFlags_Breadcrumbs | EGraphicsDeviceFlags_IsDebug));
				break;

			//Dependencies, requested alongside whichever feature needs them

			case EOptExtensions_DepthStencilResolve:        on = feat & EGraphicsFeatures_DirectRendering;          break;
			case EOptExtensions_Maintenance5:               on = feat2 & EGraphicsFeatures2_DescriptorHeap;         break;

			case EOptExtensions_CreateRenderpass2:
				on = feat & (EGraphicsFeatures_VariableRateShading | EGraphicsFeatures_DirectRendering);
				break;

			//VK_EXT_mesh_shader depends on VK_KHR_spirv_1_4 the same way the raytracing extensions do, and
			// spirv_1_4 is only core from Vulkan 1.2 while the instance asks for 1.1, so it stays an
			// extension that has to be listed explicitly.
			//Leaving mesh shaders out here enables VK_EXT_mesh_shader without its dependency, which fails
			// vkCreateDevice with VUID-vkCreateDevice-ppEnabledExtensionNames-01387.

			case EOptExtensions_Spirv14:
			case EOptExtensions_ShaderFloatControls:
				on = feat & (EGraphicsFeatures_RayPipeline | EGraphicsFeatures_RayQuery | EGraphicsFeatures_MeshShader);
				break;

			default:
				continue;
		}

		if(on)
			gotoIfError3(clean, ListConstC8_pushBack(&extensions, ptr, alloc, e_rr));
	}

	VkPhysicalDevice physicalDeviceExt = (VkPhysicalDevice) physicalDevice->ext;

	//Get queues

	U32 familyCount = 0;
	instanceExt->getPhysicalDeviceQueueFamilyProperties(physicalDeviceExt, &familyCount, NULL);

	if(!familyCount)
		retError(clean, Error_invalidOperation(0, "VkGraphicsDevice_init() no supported queues"));

	gotoIfError3(clean, ListVkQueueFamilyProperties_resize(&queueFamilies, familyCount, alloc, e_rr));
	instanceExt->getPhysicalDeviceQueueFamilyProperties(physicalDeviceExt, &familyCount, queueFamilies.ptrNonConst);

	//Assign queues to deviceExt (don't have to be unique)

	//Find queues

	U32 copyQueueId = U32_MAX;
	U32 computeQueueId = U32_MAX;
	U32 graphicsQueueId = U32_MAX;

	U32 fallbackCopyQueueId = U32_MAX;
	U32 fallbackComputeQueueId = U32_MAX;

	VkQueueFlags importantFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT;

	for (U32 i = 0; i < familyCount; ++i) {

		VkQueueFamilyProperties q = queueFamilies.ptr[i];

		if(!q.queueCount)
			continue;

		if(copyQueueId == U32_MAX) {

			if((q.queueFlags & importantFlags) == VK_QUEUE_TRANSFER_BIT)
				copyQueueId = i;

			if(q.queueFlags & VK_QUEUE_TRANSFER_BIT)
				fallbackCopyQueueId = i;
		}

		if(computeQueueId == U32_MAX) {

			if(((q.queueFlags & importantFlags) &~ VK_QUEUE_TRANSFER_BIT) == VK_QUEUE_COMPUTE_BIT)
				computeQueueId = i;

			if(q.queueFlags & VK_QUEUE_COMPUTE_BIT)
				fallbackComputeQueueId = i;
		}

		if(graphicsQueueId == U32_MAX && q.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
			graphicsQueueId = i;
			deviceExt->timestampValidBits = q.timestampValidBits;
		}

		if(graphicsQueueId != U32_MAX && computeQueueId != U32_MAX && copyQueueId != U32_MAX)
			break;
	}

	//If there's no dedicated queue, we should use the one that supports it.

	if(computeQueueId == U32_MAX)
		computeQueueId = fallbackComputeQueueId;

	if(copyQueueId == U32_MAX)
		copyQueueId = fallbackCopyQueueId;

	//Ensure we have all queues.
	//Should be impossible, but still.

	if(copyQueueId == U32_MAX || computeQueueId == U32_MAX || graphicsQueueId == U32_MAX)
		retError(clean, Error_invalidOperation(1, "VkGraphicsDevice_init() doesn't have copy, comp or gfx queue"));

	//Assign queues to queues (deviceInfo)

	F32 prio = 1;

	VkDeviceQueueCreateInfo graphicsQueue = (VkDeviceQueueCreateInfo){
		.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
		.queueFamilyIndex = graphicsQueueId,
		.queueCount = 1,
		.pQueuePriorities = &prio
	};

	gotoIfError3(clean, ListVkDeviceQueueCreateInfo_pushBack(&queues, graphicsQueue, alloc, e_rr));

	VkDeviceQueueCreateInfo copyQueue = graphicsQueue;
	copyQueue.queueFamilyIndex = copyQueueId;

	if(copyQueueId != graphicsQueueId)
		gotoIfError3(clean, ListVkDeviceQueueCreateInfo_pushBack(&queues, copyQueue, alloc, e_rr));

	VkDeviceQueueCreateInfo computeQueue = graphicsQueue;
	computeQueue.queueFamilyIndex = computeQueueId;

	if(computeQueueId != graphicsQueueId && computeQueueId != copyQueueId)
		gotoIfError3(clean, ListVkDeviceQueueCreateInfo_pushBack(&queues, computeQueue, alloc, e_rr));

	//Create device

	VkDeviceCreateInfo deviceInfo = (VkDeviceCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.pNext = &features2,
		.enabledExtensionCount = (U32) extensions.length,
		.ppEnabledExtensionNames = extensions.ptr,
		.queueCreateInfoCount = (U32) queues.length,
		.pQueueCreateInfos = queues.ptr
	};

	if (device->flags & EGraphicsDeviceFlags_IsVerbose) {

		Log_debugLnx("Enabling extensions:");

		for(U32 i = 0; i < (U32) extensions.length; ++i)
			Log_debugLnx("\t%s", extensions.ptr[i]);
	}

	const VkResult createResult = instanceExt->createDevice(physicalDeviceExt, &deviceInfo, NULL, &deviceExt->device);

	//vkCreateDevice reports that an extension was missing but never which one.
	//Four of them are requested from a feature bit rather than from the device's own extension list, so a device
	// advertising the feature without the extension fails here with nothing to go on.
	//Diagnostic only, so its own errors are swallowed and the original result is what propagates.

	if(createResult == VK_ERROR_EXTENSION_NOT_PRESENT)
		VkGraphicsDevice_logMissingExtensions(instanceExt, physicalDeviceExt, &extensions, alloc, NULL);

	gotoIfError3(clean, checkVkError(createResult, e_rr));

	//Load functions even generic 1.1 functionality;
	//This is not done statically to prevent hard to track down issues if a function is missing.
	//Which can happen if an old vulkan runtime is present.

	getVkFunctionDevice(clean, vkAllocateMemory, deviceExt->allocateMemory);
	getVkFunctionDevice(clean, vkMapMemory, deviceExt->mapMemory);
	getVkFunctionDevice(clean, vkFreeMemory, deviceExt->freeMemory);
	getVkFunctionDevice(clean, vkCmdClearColorImage, deviceExt->cmdClearColorImage);
	getVkFunctionDevice(clean, vkCmdCopyImage, deviceExt->cmdCopyImage);
	getVkFunctionDevice(clean, vkCmdSetViewport, deviceExt->cmdSetViewport);
	getVkFunctionDevice(clean, vkCmdSetScissor, deviceExt->cmdSetScissor);
	getVkFunctionDevice(clean, vkCmdSetBlendConstants, deviceExt->cmdSetBlendConstants);
	getVkFunctionDevice(clean, vkCmdSetStencilReference, deviceExt->cmdSetStencilReference);
	getVkFunctionDevice(clean, vkCmdBindPipeline, deviceExt->cmdBindPipeline);
	getVkFunctionDevice(clean, vkCmdPushConstants, deviceExt->cmdPushConstants);
	getVkFunctionDevice(clean, vkCmdBindIndexBuffer, deviceExt->cmdBindIndexBuffer);
	getVkFunctionDevice(clean, vkCmdBindVertexBuffers, deviceExt->cmdBindVertexBuffers);
	getVkFunctionDevice(clean, vkCmdDrawIndexed, deviceExt->cmdDrawIndexed);
	getVkFunctionDevice(clean, vkCmdDraw, deviceExt->cmdDraw);
	getVkFunctionDevice(clean, vkCmdDrawIndexedIndirect, deviceExt->cmdDrawIndexedIndirect);
	getVkFunctionDevice(clean, vkCmdDrawIndirect, deviceExt->cmdDrawIndirect);
	getVkFunctionDevice(clean, vkCmdDispatch, deviceExt->cmdDispatch);
	getVkFunctionDevice(clean, vkCmdDispatchIndirect, deviceExt->cmdDispatchIndirect);
	getVkFunctionDevice(clean, vkCreateComputePipelines, deviceExt->createComputePipelines);
	getVkFunctionDevice(clean, vkCreatePipelineCache, deviceExt->createPipelineCache);
	getVkFunctionDevice(clean, vkDestroyPipelineCache, deviceExt->destroyPipelineCache);
	getVkFunctionDevice(clean, vkGetPipelineCacheData, deviceExt->getPipelineCacheData);
	getVkFunctionDevice(clean, vkMergePipelineCaches, deviceExt->mergePipelineCaches);
	getVkFunctionDevice(clean, vkDestroyPipeline, deviceExt->destroyPipeline);
	getVkFunctionDevice(clean, vkDestroyShaderModule, deviceExt->destroyShaderModule);
	getVkFunctionDevice(clean, vkDestroyBuffer, deviceExt->destroyBuffer);
	getVkFunctionDevice(clean, vkCreateBuffer, deviceExt->createBuffer);
	getVkFunctionDevice(clean, vkGetBufferMemoryRequirements2, deviceExt->getBufferMemoryRequirements2);
	getVkFunctionDevice(clean, vkBindBufferMemory, deviceExt->bindBufferMemory);
	getVkFunctionDevice(clean, vkUpdateDescriptorSets, deviceExt->updateDescriptorSets);
	getVkFunctionDevice(clean, vkCmdCopyImageToBuffer, deviceExt->cmdCopyImageToBuffer);
	getVkFunctionDevice(clean, vkFlushMappedMemoryRanges, deviceExt->flushMappedMemoryRanges);
	getVkFunctionDevice(clean, vkCmdCopyBuffer, deviceExt->cmdCopyBuffer);
	getVkFunctionDevice(clean, vkCmdFillBuffer, deviceExt->cmdFillBuffer);
	getVkFunctionDevice(clean, vkCmdCopyBufferToImage, deviceExt->cmdCopyBufferToImage);
	getVkFunctionDevice(clean, vkGetDeviceQueue, deviceExt->getDeviceQueue);
	getVkFunctionDevice(clean, vkCreateSemaphore, deviceExt->createSemaphore);
	getVkFunctionDevice(clean, vkCreateDescriptorSetLayout, deviceExt->createDescriptorSetLayout);
	getVkFunctionDevice(clean, vkCreatePipelineLayout, deviceExt->createPipelineLayout);
	getVkFunctionDevice(clean, vkCreateDescriptorPool, deviceExt->createDescriptorPool);
	getVkFunctionDevice(clean, vkResetDescriptorPool, deviceExt->resetDescriptorPool);
	getVkFunctionDevice(clean, vkAllocateDescriptorSets, deviceExt->allocateDescriptorSets);
	getVkFunctionDevice(clean, vkFreeCommandBuffers, deviceExt->freeCommandBuffers);
	getVkFunctionDevice(clean, vkDestroyCommandPool, deviceExt->destroyCommandPool);
	getVkFunctionDevice(clean, vkDestroySemaphore, deviceExt->destroySemaphore);
	getVkFunctionDevice(clean, vkDestroyDescriptorSetLayout, deviceExt->destroyDescriptorSetLayout);
	getVkFunctionDevice(clean, vkDestroyDescriptorPool, deviceExt->destroyDescriptorPool);
	getVkFunctionDevice(clean, vkDestroyPipelineLayout, deviceExt->destroyPipelineLayout);
	getVkFunctionDevice(clean, vkDeviceWaitIdle, deviceExt->deviceWaitIdle);
	getVkFunctionDevice(clean, vkCreateCommandPool, deviceExt->createCommandPool);
	getVkFunctionDevice(clean, vkResetCommandPool, deviceExt->resetCommandPool);
	getVkFunctionDevice(clean, vkAllocateCommandBuffers, deviceExt->allocateCommandBuffers);
	getVkFunctionDevice(clean, vkBeginCommandBuffer, deviceExt->beginCommandBuffer);
	getVkFunctionDevice(clean, vkCmdBindDescriptorSets, deviceExt->cmdBindDescriptorSets);
	//Only resolvable when the extension was enabled, so a device without it leaves this NULL.
	//GraphicsDevice_rebindDescriptors reads that as "emulate" and binds a per frame set instead.

	if(featEx & EVkGraphicsFeatures_PerformantPushDescriptor)
		getVkFunctionDevice(clean, vkCmdPushDescriptorSetKHR, deviceExt->cmdPushDescriptorSet);

	getVkFunctionDevice(clean, vkEndCommandBuffer, deviceExt->endCommandBuffer);
	getVkFunctionDevice(clean, vkQueueSubmit, deviceExt->queueSubmit);
	getVkFunctionDevice(clean, vkCreateQueryPool, deviceExt->createQueryPool);
	getVkFunctionDevice(clean, vkDestroyQueryPool, deviceExt->destroyQueryPool);
	getVkFunctionDevice(clean, vkCmdResetQueryPool, deviceExt->cmdResetQueryPool);
	getVkFunctionDevice(clean, vkCmdWriteTimestamp, deviceExt->cmdWriteTimestamp);

	if(device->info.capabilities.flags.features2 & EGraphicsFeatures2_Predication) {
		getVkFunctionDevice(clean, vkCmdBeginConditionalRenderingEXT, deviceExt->cmdBeginConditionalRendering);
		getVkFunctionDevice(clean, vkCmdEndConditionalRenderingEXT, deviceExt->cmdEndConditionalRendering);
	}

	if(device->info.capabilities.flags.features2 & EGraphicsFeatures2_DeviceFault)
		getVkFunctionDevice(clean, vkGetDeviceFaultInfoEXT, deviceExt->getDeviceFaultInfo);

	if(device->info.capabilities.flags.features2 & EGraphicsFeatures2_WriteBufferImmediate)
		getVkFunctionDevice(clean, vkCmdWriteBufferMarker2AMD, deviceExt->cmdWriteBufferMarker2);

	if (
		(device->info.capabilities.flags.featuresExt & EVkGraphicsFeatures_ExternalHostMemory) &&
		(device->info.capabilities.flags.features2 & EGraphicsFeatures2_WriteBufferImmediate) &&
		(device->flags & (EGraphicsDeviceFlags_Breadcrumbs | EGraphicsDeviceFlags_IsDebug))
	)
		getVkFunctionDevice(clean, vkGetMemoryHostPointerPropertiesEXT, deviceExt->getMemoryHostPointerProperties);

	getVkFunctionDevice(clean, vkGetQueryPoolResults, deviceExt->getQueryPoolResults);
	getVkFunctionDevice(clean, vkQueuePresentKHR, deviceExt->queuePresentKHR);
	getVkFunctionDevice(clean, vkCreateGraphicsPipelines, deviceExt->createGraphicsPipelines);
	getVkFunctionDevice(clean, vkDestroyImageView, deviceExt->destroyImageView);
	getVkFunctionDevice(clean, vkCreateImage, deviceExt->createImage);
	getVkFunctionDevice(clean, vkGetImageMemoryRequirements2, deviceExt->getImageMemoryRequirements2);
	getVkFunctionDevice(clean, vkBindImageMemory, deviceExt->bindImageMemory);
	getVkFunctionDevice(clean, vkCreateImageView, deviceExt->createImageView);
	getVkFunctionDevice(clean, vkDestroySampler, deviceExt->destroySampler);
	getVkFunctionDevice(clean, vkCreateSampler, deviceExt->createSampler);
	getVkFunctionDevice(clean, vkCreateShaderModule, deviceExt->createShaderModule);
	getVkFunctionDevice(clean, vkDestroyImage, deviceExt->destroyImage);
	getVkFunctionDevice(clean, vkCreateFence, deviceExt->createFence);
	getVkFunctionDevice(clean, vkWaitForFences, deviceExt->waitForFences);
	getVkFunctionDevice(clean, vkResetFences, deviceExt->resetFences);
	getVkFunctionDevice(clean, vkDestroyFence, deviceExt->destroyFence);
	getVkFunctionDevice(clean, vkFreeDescriptorSets, deviceExt->freeDescriptorSets);

	getVkFunctionDevice(clean, vkCmdPipelineBarrier2KHR, deviceExt->cmdPipelineBarrier2);
	getVkFunctionDevice(clean, vkGetSwapchainImagesKHR, deviceExt->getSwapchainImages);

	getVkFunctionDevice(clean, vkAcquireNextImageKHR, deviceExt->acquireNextImage);
	getVkFunctionDevice(clean, vkCreateSwapchainKHR, deviceExt->createSwapchain);
	getVkFunctionDevice(clean, vkDestroySwapchainKHR, deviceExt->destroySwapchain);

	if(feat & EGraphicsFeatures_MultiDrawIndirectCount) {
		getVkFunctionDevice(clean, vkCmdDrawIndexedIndirectCountKHR, deviceExt->cmdDrawIndexedIndirectCount);
		getVkFunctionDevice(clean, vkCmdDrawIndirectCountKHR, deviceExt->cmdDrawIndirectCount);
	}

	if(feat & EGraphicsFeatures_Raytracing) {
		getVkFunctionDevice(clean, vkCmdBuildAccelerationStructuresKHR, deviceExt->cmdBuildAccelerationStructures);
		getVkFunctionDevice(clean, vkCreateAccelerationStructureKHR, deviceExt->createAccelerationStructure);
		getVkFunctionDevice(clean, vkCmdCopyAccelerationStructureKHR, deviceExt->copyAccelerationStructure);
		getVkFunctionDevice(
			clean, vkCmdWriteAccelerationStructuresPropertiesKHR, deviceExt->writeAccelerationStructuresProperties
		);

		getVkFunctionDevice(clean, vkDestroyAccelerationStructureKHR, deviceExt->destroyAccelerationStructure);
		getVkFunctionDevice(clean, vkGetAccelerationStructureBuildSizesKHR, deviceExt->getAccelerationStructureBuildSizes);
		getVkFunctionDevice(
			clean,
			vkGetAccelerationStructureDeviceAddressKHR,
			deviceExt->getAccelerationStructureDeviceAddress
		);

		getVkFunctionDevice(
			clean,
			vkGetDeviceAccelerationStructureCompatibilityKHR,
			deviceExt->getAccelerationStructureCompatibility
		);

		//A micromap array builds, sizes and destroys through the AS calls above; only its creation needs the
		// address based entry point, since VkAccelerationStructureCreateInfoKHR can't name the micromap type.

		if(feat & EGraphicsFeatures_RayMicromapOpacity)
			getVkFunctionDevice(clean, vkCreateAccelerationStructure2KHR, deviceExt->createAccelerationStructure2);
	}

	if (feat & EGraphicsFeatures_RayPipeline) {
		getVkFunctionDevice(clean, vkCmdTraceRaysKHR, deviceExt->traceRays);
		getVkFunctionDevice(clean, vkCmdTraceRaysIndirectKHR, deviceExt->traceRaysIndirect);
		getVkFunctionDevice(clean, vkCreateRayTracingPipelinesKHR, deviceExt->createRaytracingPipelines);
		getVkFunctionDevice(clean, vkGetRayTracingShaderGroupHandlesKHR, deviceExt->getRayTracingShaderGroupHandles);
	}

	if(feat & EGraphicsFeatures_DirectRendering) {
		getVkFunctionDevice(clean, vkCmdBeginRenderingKHR, deviceExt->cmdBeginRendering);
		getVkFunctionDevice(clean, vkCmdEndRenderingKHR, deviceExt->cmdEndRendering);
	}

	if(feat2 & EGraphicsFeatures2_PipelineExecutableInfo) {
		getVkFunctionDevice(clean, vkGetPipelineExecutablePropertiesKHR, deviceExt->getPipelineExecutableProperties);
		getVkFunctionDevice(clean, vkGetPipelineExecutableStatisticsKHR, deviceExt->getPipelineExecutableStatistics);
		getVkFunctionDevice(
			clean, vkGetPipelineExecutableInternalRepresentationsKHR, deviceExt->getPipelineExecutableInternalRepresentations
		);
	}

	if(featEx & EVkGraphicsFeatures_BufferDeviceAddress)
		getVkFunctionDevice(clean, vkGetBufferDeviceAddressKHR, deviceExt->getBufferDeviceAddress);

	//Get queues

	//Graphics

	VkCommandQueue *graphicsQueueExt = &deviceExt->queues[EVkCommandQueue_Graphics];

	U32 resolvedId = 0;

	deviceExt->getDeviceQueue(
		deviceExt->device,
		graphicsQueueExt->queueId = graphicsQueueId,
		0,
		&graphicsQueueExt->queue
	);

	deviceExt->uniqueQueues[resolvedId] = graphicsQueueId;
	graphicsQueueExt->resolvedQueueId = resolvedId++;
	graphicsQueueExt->type = EVkCommandQueue_Graphics;

	VkDebugUtilsObjectNameInfoEXT debugName = (VkDebugUtilsObjectNameInfoEXT) {
		.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
		.objectType = VK_OBJECT_TYPE_QUEUE
	};

	if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName) {
		debugName.pObjectName = "Graphics queue";
		debugName.objectHandle = (U64) graphicsQueueExt->queue;
		gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));
	}

	//Compute

	VkCommandQueue *computeQueueExt = &deviceExt->queues[EVkCommandQueue_Compute];

	if(computeQueueId == graphicsQueueId)
		*computeQueueExt = *graphicsQueueExt;

	else {

		deviceExt->getDeviceQueue(
			deviceExt->device,
			computeQueueExt->queueId = computeQueueId,
			0,
			&computeQueueExt->queue
		);

		if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName) {
			debugName.pObjectName = "Compute queue";
			debugName.objectHandle = (U64) computeQueueExt->queue;
			gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));
		}

		deviceExt->uniqueQueues[resolvedId] = computeQueueId;
		computeQueueExt->resolvedQueueId = resolvedId++;
		computeQueueExt->type = EVkCommandQueue_Compute;
	}

	//Copy

	VkCommandQueue *copyQueueExt = &deviceExt->queues[EVkCommandQueue_Copy];

	if(copyQueueId == graphicsQueueId)
		*copyQueueExt = *graphicsQueueExt;

	else if(copyQueueId == computeQueueId)
		*copyQueueExt = *computeQueueExt;

	else {

		deviceExt->getDeviceQueue(
			deviceExt->device,
			copyQueueExt->queueId = copyQueueId,
			0,
			&copyQueueExt->queue
		);

		if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName) {
			debugName.pObjectName = "Copy queue";
			debugName.objectHandle = (U64) copyQueueExt->queue;
			gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));
		}

		deviceExt->uniqueQueues[resolvedId] = copyQueueId;
		copyQueueExt->resolvedQueueId = resolvedId++;
		copyQueueExt->type = EVkCommandQueue_Copy;
	}

	//Create command recorder per queue per thread per frame in flight.
	//These will be initialized JIT because we don't know what thread will be accessing them.

	U64 threads = Platform_getThreads();
	gotoIfError3(clean, ListVkCommandAllocator_resize(
		&deviceExt->commandPools,
		device->framesInFlight * threads * resolvedId,
		alloc,
		e_rr
	));

	//Semaphores

	gotoIfError3(clean, ListVkSemaphore_resize(&deviceExt->submitSemaphores, device->framesInFlight, alloc, e_rr));

	for (U64 k = 0; k < device->framesInFlight; ++k) {

		VkSemaphoreCreateInfo semaphoreInfo = (VkSemaphoreCreateInfo) { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
		VkSemaphore *semaphore = deviceExt->submitSemaphores.ptrNonConst + k;

		gotoIfError3(clean, checkVkError(deviceExt->createSemaphore(deviceExt->device, &semaphoreInfo, NULL, semaphore), e_rr));

		if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName) {

			gotoIfError3(clean, CharString_format(alloc, &tempStr, e_rr, "Queue submit semaphore %"PRIu64, k));

			VkDebugUtilsObjectNameInfoEXT debugName2 = (VkDebugUtilsObjectNameInfoEXT) {
				.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
				.objectType = VK_OBJECT_TYPE_SEMAPHORE,
				.objectHandle = (U64) *semaphore,
				.pObjectName = tempStr.ptr,
			};

			gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName2), e_rr));

			CharString_free(&tempStr, alloc);
		}
	}

	//Create timeline semaphore

	VkFenceCreateInfo fenceInfo = (VkFenceCreateInfo) { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };

	for(U64 i = 0; i < device->framesInFlight; ++i)
		gotoIfError3(clean, checkVkError(
			deviceExt->createFence(deviceExt->device, &fenceInfo, NULL, &deviceExt->commitFence[i]),
			e_rr
		));

	deviceExt->resolvedQueues = resolvedId;

	//Get memory properties

	instanceExt->getPhysicalDeviceMemoryProperties((VkPhysicalDevice) physicalDevice->ext, &deviceExt->memoryProperties);

	//Allocate temp storage for transitions

	gotoIfError3(clean, ListVkBufferMemoryBarrier2_reserve(&deviceExt->bufferTransitions, 17, alloc, e_rr));
	gotoIfError3(clean, ListVkImageMemoryBarrier2_reserve(&deviceExt->imageTransitions, 16, alloc, e_rr));
	gotoIfError3(clean, ListVkImageCopy_reserve(&deviceExt->imageCopyRanges, 8, alloc, e_rr));

	//Alignment rules

	deviceExt->descriptorHeapProperties = (VkPhysicalDeviceDescriptorHeapPropertiesEXT) {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_HEAP_PROPERTIES_EXT
	};

	//An extension's struct is chained only where the extension is on: at the Vulkan 1.1 the instance asks for, it doesn't
	// exist otherwise.

	VkPhysicalDeviceSubgroupSizeControlPropertiesEXT subgroupSizeProperties =
		(VkPhysicalDeviceSubgroupSizeControlPropertiesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES_EXT,
			.pNext = device->info.capabilities.flags.features2 & EGraphicsFeatures2_DescriptorHeap ?
				&deviceExt->descriptorHeapProperties : NULL
		};

	VkPhysicalDeviceSubgroupProperties subgroupProperties = (VkPhysicalDeviceSubgroupProperties) {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES,
		.pNext = featEx & EVkGraphicsFeatures_SubgroupSizeControl ?
			(void*) &subgroupSizeProperties : subgroupSizeProperties.pNext
	};

	VkPhysicalDeviceProperties2 properties2 = (VkPhysicalDeviceProperties2) {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
		.pNext = &subgroupProperties
	};

	instanceExt->getPhysicalDeviceProperties2((VkPhysicalDevice) device->info.ext, &properties2);
	deviceExt->descriptorHeapProperties.pNext = NULL;

	deviceExt->subgroupSize = (U16) subgroupProperties.subgroupSize;

	if(featEx & EVkGraphicsFeatures_SubgroupSizeControl)
		deviceExt->maxComputeWorkgroupSubgroups = (U16) U32_min(subgroupSizeProperties.maxComputeWorkgroupSubgroups, U16_MAX);

	//A disabled size-control feature leaves only the native subgroup size available. The physical device's
	// range may still describe sizes that required that extension, so shader validation must see the narrowed range.

	else if(feat & EGraphicsFeatures_SubgroupOperations)
		device->info.capabilities.waveSizeMin = device->info.capabilities.waveSizeMax = (U8) subgroupProperties.subgroupSize;

	deviceExt->atomSize = (U8) properties2.properties.limits.nonCoherentAtomSize;

	deviceExt->pipelineCacheHeader = (VkPipelineCacheHeaderVersionOne) {
		.headerSize = sizeof(VkPipelineCacheHeaderVersionOne),
		.headerVersion = VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
		.vendorID = properties2.properties.vendorID,
		.deviceID = properties2.properties.deviceID
	};

	Buffer_memcpy(
		Buffer_createRef(deviceExt->pipelineCacheHeader.pipelineCacheUUID, VK_UUID_SIZE),
		Buffer_createRefConst(properties2.properties.pipelineCacheUUID, VK_UUID_SIZE)
	);

	deviceExt->nonLinearAlignment = (U32) properties2.properties.limits.bufferImageGranularity;
	deviceExt->timestampPeriod = properties2.properties.limits.timestampPeriod;

	//One timestamp query pool per frame in flight, only where the device reports the capability.

	if(device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps) {

		VkQueryPoolCreateInfo queryInfo = (VkQueryPoolCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
			.queryType = VK_QUERY_TYPE_TIMESTAMP,
			.queryCount = GRAPHICS_TIMESTAMP_QUERIES
		};

		for(U64 i = 0; i < device->framesInFlight; ++i) {
			gotoIfError3(clean, checkVkError(
				deviceExt->createQueryPool(deviceExt->device, &queryInfo, NULL, &deviceExt->timestampPool[i]),
				e_rr
			));

			deviceExt->timestampCapacity[i] = GRAPHICS_TIMESTAMP_QUERIES;
		}
	}

	//DXGI adapter in case there's no other way to query memory

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		LUID luid = (LUID) { 0 };
		Buffer_memcpy(Buffer_createRef(&luid, sizeof(U64)), Buffer_createRefConst(&device->info.luid, sizeof(U64)));

		if(instanceExt->dxgiFactory && (device->info.capabilities.flags.features & EGraphicsFeatures_LUID))
			instanceExt->dxgiFactory->lpVtbl->EnumAdapterByLuid(
				instanceExt->dxgiFactory,
				luid,
				&IID_IDXGIAdapter3,
				(void**) &deviceExt->dxgiAdapter
			);

	#endif

	//Find memory types

	gotoIfError3(clean, VkGraphicsDevice_findAllMemory(deviceExt, e_rr));

	//The empty set layout every pipeline layout can fill its unused set indices with (see vk_device.h)

	{
		const VkDescriptorSetLayoutCreateInfo emptyInfo = (VkDescriptorSetLayoutCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO
		};

		gotoIfError3(clean, checkVkError(deviceExt->createDescriptorSetLayout(
			deviceExt->device, &emptyInfo, NULL, &deviceExt->emptySetLayout
		), e_rr));
	}

	//The pipeline cache every pipeline merges into; without it pipelines still build, only uncached and estimated

	const VkPipelineCacheCreateInfo pipelineCacheInfo = (VkPipelineCacheCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO
	};

	if(deviceExt->createPipelineCache(deviceExt->device, &pipelineCacheInfo, NULL, &deviceExt->pipelineCache) != VK_SUCCESS)
		deviceExt->pipelineCache = VK_NULL_HANDLE;

	//Breadcrumbs, in memory the process owns so they outlive a lost device. Anything missing only costs a loss its
	// breadcrumbs, so a failure warns rather than failing the device.

	if(deviceExt->getMemoryHostPointerProperties)
		VkGraphicsDevice_createBreadcrumbs(device, deviceExt);

	else if(device->flags & EGraphicsDeviceFlags_Breadcrumbs)
		Log_warnLnx("Vulkan: breadcrumbs need VK_EXT_external_memory_host and VK_AMD_buffer_marker, which are missing");

clean:

	if(!s_uccess)
		RefPtr_dec(deviceRef);

	CharString_free(&tempStr, alloc);
	ListConstC8_free(&extensions, alloc);
	ListVkDeviceQueueCreateInfo_free(&queues, alloc);
	ListVkQueueFamilyProperties_free(&queueFamilies, alloc);
	return s_uccess;
}

Bool VkGraphicsDevice_findAllMemory(VkGraphicsDevice *deviceExt, Error *e_rr) {

	Bool s_uccess = true;

	deviceExt->hasDistinctMemory = true;
	deviceExt->hasLocalMemory = true;
	deviceExt->hasOnlyLocalMemory = false;

	for (U32 i = 0; i < deviceExt->memoryProperties.memoryHeapCount; ++i) {

		VkMemoryHeap heap = deviceExt->memoryProperties.memoryHeaps[i];
		heap.flags &= 1;                                                //OOB

		//Ignore 256MB 'BAR' aperture to allow AMD APU to work.
		if (heap.size > deviceExt->maxHeapSizes[heap.flags] && heap.size > 256 * MIBI) {
			deviceExt->maxHeapSizes[heap.flags] = heap.size;
			deviceExt->heapIds[heap.flags] = i;
		}
	}

	if (!deviceExt->maxHeapSizes[0]) {            //If there's only local heaps then we know we're on mobile. Use local heap.
		deviceExt->maxHeapSizes[0] = deviceExt->maxHeapSizes[1];
		deviceExt->heapIds[0] = deviceExt->heapIds[1];
		deviceExt->hasDistinctMemory = false;
		deviceExt->hasOnlyLocalMemory = true;
	}

	else if (!deviceExt->maxHeapSizes[1]) {        //If there's only host heaps then we know we're on AMD APU. Use host heap.
		deviceExt->maxHeapSizes[1] = deviceExt->maxHeapSizes[0];
		deviceExt->heapIds[1] = deviceExt->heapIds[0];
		deviceExt->hasDistinctMemory = false;
		deviceExt->hasLocalMemory = false;
	}

	if (!deviceExt->maxHeapSizes[0] || !deviceExt->maxHeapSizes[1])
		retError(clean, Error_notFound(0, 0, "VkGraphicsDevice_findAllMemory() failed, no heaps found"));

	if(!deviceExt->hasDistinctMemory)
		deviceExt->hasLocalMemory = false;

clean:
	return s_uccess;
}

U64 VK_WRAP_FUNC(GraphicsDevice_getMemoryBudget)(GraphicsDevice *device, Bool isDeviceLocal) {
	return VkGraphicsDevice_getMemoryUsage(device, isDeviceLocal, NULL);
}

U64 VK_WRAP_FUNC(GraphicsDevice_getMemoryLimit)(GraphicsDevice *device, Bool isDeviceLocal) {
	U64 budget = U64_MAX;
	VkGraphicsDevice_getMemoryUsage(device, isDeviceLocal, &budget);
	return budget;
}

U64 VkGraphicsDevice_getMemoryUsage(GraphicsDevice *device, Bool isDeviceLocal, U64 *budget) {

	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	if(budget)
		*budget = U64_MAX;

	if(device->info.capabilities.flags.featuresExt & EVkGraphicsFeatures_MemoryBudget) {

		VkPhysicalDeviceMemoryBudgetPropertiesEXT propertiesMemoryBudget = (VkPhysicalDeviceMemoryBudgetPropertiesEXT) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT
		};

		VkPhysicalDeviceMemoryProperties2 properties = (VkPhysicalDeviceMemoryProperties2) {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
			.pNext = &propertiesMemoryBudget
		};

		VkGraphicsInstance *instanceExt = GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Vk);
		instanceExt->getPhysicalDeviceMemoryProperties2((VkPhysicalDevice) device->info.ext, &properties);

		if(budget)
			*budget = device->budgetOverride ?
				device->budgetOverride : propertiesMemoryBudget.heapBudget[deviceExt->heapIds[isDeviceLocal]];

		return propertiesMemoryBudget.heapUsage[deviceExt->heapIds[isDeviceLocal]];
	}

	//If on windows, we can actually use a fallback in case the extension isn't present,
	//We can use our DXGI adapter to query instead.

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		if(deviceExt->dxgiAdapter) {

			DXGI_QUERY_VIDEO_MEMORY_INFO vidMem = (DXGI_QUERY_VIDEO_MEMORY_INFO) { 0 };
			HRESULT hr = deviceExt->dxgiAdapter->lpVtbl->QueryVideoMemoryInfo(
				deviceExt->dxgiAdapter,
				0,
				isDeviceLocal || device->info.type != EGraphicsDeviceType_Dedicated ?
					DXGI_MEMORY_SEGMENT_GROUP_LOCAL : DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,
				&vidMem
			);

			if(FAILED(hr))
				return U64_MAX;

			if(budget)
				*budget = device->budgetOverride ? device->budgetOverride : vidMem.Budget;

			return vidMem.CurrentUsage;
		}

	#endif

	return U64_MAX;
}

void VK_WRAP_FUNC(GraphicsDevice_free)(const GraphicsInstance *instance, void *ext) {

	if(!instance || !ext)
		return;

	const Allocator *alloc = instance->alloc;

	VkGraphicsInstance *instanceExt = GraphicsInstance_ext(instance, Vk);
	VkGraphicsDevice *deviceExt = (VkGraphicsDevice*) ext;

	if(deviceExt->device) {

		for(U64 i = 0; i < deviceExt->commandPools.length; ++i) {

			const VkCommandAllocator vkAlloc = deviceExt->commandPools.ptr[i];

			if(vkAlloc.cmd)
				deviceExt->freeCommandBuffers(deviceExt->device, vkAlloc.pool, 1, &vkAlloc.cmd);

			if(vkAlloc.pool)
				deviceExt->destroyCommandPool(deviceExt->device, vkAlloc.pool, NULL);
		}

		for(U64 i = 0; i < deviceExt->submitSemaphores.length; ++i) {

			const VkSemaphore semaphore = deviceExt->submitSemaphores.ptr[i];

			if(semaphore)
				deviceExt->destroySemaphore(deviceExt->device, semaphore, NULL);
		}

		for(U64 i = 0; i < deviceExt->framesInFlight; ++i)
			if(deviceExt->commitFence[i])
				deviceExt->destroyFence(deviceExt->device, deviceExt->commitFence[i], NULL);

		for(U64 i = 0; i < deviceExt->framesInFlight; ++i)
			if(deviceExt->timestampPool[i])
				deviceExt->destroyQueryPool(deviceExt->device, deviceExt->timestampPool[i], NULL);

		for(U64 i = 0; i < deviceExt->compactionPools.length; ++i)
			deviceExt->destroyQueryPool(deviceExt->device, deviceExt->compactionPools.ptr[i], NULL);

		//The structures a compaction replaced outlive the frame that retired them, so a device torn down
		// before their fence came back still owns them.
		//They go here rather than with the lists below: destroying them is a DEVICE level entry point, and
		// leaving them alive across vkDestroyDevice trips VUID-vkDestroyDevice-device-05137.

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
			for(U64 j = 0; j < deviceExt->retiredAs[i].length; ++j)
				deviceExt->destroyAccelerationStructure(deviceExt->device, deviceExt->retiredAs[i].ptr[j], NULL);

		//Same for a retired swapchain the device outlived: destroying one is a device level entry point.

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
			for(U64 j = 0; j < deviceExt->retiredSwapchains[i].length; ++j)
				deviceExt->destroySwapchain(deviceExt->device, deviceExt->retiredSwapchains[i].ptr[j], NULL);

		//Destroying the pool frees every kept translation's command buffer, kept or retired; their query pools go one by one

		if(deviceExt->replayPool)
			deviceExt->destroyCommandPool(deviceExt->device, deviceExt->replayPool, NULL);

		for(U64 i = 0; i < deviceExt->replayKept.length; ++i)
			if(deviceExt->replayKept.ptr[i].timestamps)
				deviceExt->destroyQueryPool(deviceExt->device, deviceExt->replayKept.ptr[i].timestamps, NULL);

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
			for(U64 j = 0; j < deviceExt->replayRetired[i].length; ++j)
				if(deviceExt->replayRetired[i].ptr[j].timestamps)
					deviceExt->destroyQueryPool(deviceExt->device, deviceExt->replayRetired[i].ptr[j].timestamps, NULL);

		//Only set when push descriptors were emulated; destroying the pool frees the sets with it.

		if(deviceExt->cbufferPool)
			deviceExt->destroyDescriptorPool(deviceExt->device, deviceExt->cbufferPool, NULL);

		//Same for the caller push emulation, except it is a list per frame rather than a single pool.

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
			for(U64 j = 0; j < deviceExt->pushPools[i].length; ++j)
				deviceExt->destroyDescriptorPool(deviceExt->device, deviceExt->pushPools[i].ptr[j], NULL);

		if(deviceExt->emptySetLayout)
			deviceExt->destroyDescriptorSetLayout(deviceExt->device, deviceExt->emptySetLayout, NULL);

		if(deviceExt->breadcrumbBuffer)
			deviceExt->destroyBuffer(deviceExt->device, deviceExt->breadcrumbBuffer, NULL);

		if(deviceExt->pipelineCache)
			deviceExt->destroyPipelineCache(deviceExt->device, deviceExt->pipelineCache, NULL);

		if(deviceExt->breadcrumbMemory)
			deviceExt->freeMemory(deviceExt->device, deviceExt->breadcrumbMemory, NULL);

		instanceExt->destroyDevice(deviceExt->device, NULL);
	}

	//The memory itself is the process's, freed once nothing on the device can still name it.

	Platform_freePages(deviceExt->breadcrumbHost, GRAPHICS_BREADCRUMB_BYTES);

	for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
		ListVkDescriptorPool_free(&deviceExt->pushPools[i], alloc);

	ListVkCommandAllocator_free(&deviceExt->commandPools, alloc);
	ListVkSemaphore_free(&deviceExt->submitSemaphores, alloc);

	//Free temp storage

	ListVkPipelineStageFlags_free(&deviceExt->waitStages, alloc);
	ListVkSemaphore_free(&deviceExt->waitSemaphoresList, alloc);
	for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		ListVkAccelerationStructureKHR_free(&deviceExt->retiredAs[i], alloc);
		ListVkSwapchainKHR_free(&deviceExt->retiredSwapchains[i], alloc);
		ListVkReplayRetired_free(&deviceExt->replayRetired[i], alloc);
		ListVkReplayTiming_free(&deviceExt->replayTimings[i], alloc);
		ListVkCommandBuffer_free(&deviceExt->frameSegments[i], alloc);
	}

	for(U64 i = 0; i < deviceExt->replayKept.length; ++i) {
		ListVkReplayState_free(&deviceExt->replayKept.ptrNonConst[i].states, alloc);
		ListU32_free(&deviceExt->replayKept.ptrNonConst[i].breadcrumbScopes, alloc);
	}

	ListVkReplayKept_free(&deviceExt->replayKept, alloc);
	ListVkCommandBuffer_free(&deviceExt->submitBuffers, alloc);

	ListVkQueryPool_free(&deviceExt->compactionPools, alloc);
	ListVkResult_free(&deviceExt->results, alloc);
	ListU32_free(&deviceExt->swapchainIndices, alloc);
	ListVkSwapchainKHR_free(&deviceExt->swapchainHandles, alloc);
	ListVkBufferMemoryBarrier2_free(&deviceExt->bufferTransitions, alloc);
	ListVkImageMemoryBarrier2_free(&deviceExt->imageTransitions, alloc);
	ListVkImageCopy_free(&deviceExt->imageCopyRanges, alloc);
	ListVkMappedMemoryRange_free(&deviceExt->mappedMemoryRange, alloc);
	ListVkBufferImageCopy_free(&deviceExt->bufferImageCopyRanges, alloc);
	ListVkBufferCopy_free(&deviceExt->bufferCopies, alloc);

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		if(deviceExt->dxgiAdapter)
			deviceExt->dxgiAdapter->lpVtbl->Release(deviceExt->dxgiAdapter);
	#endif
}

//Executing commands

Bool VkGraphicsDevice_check(VkGraphicsDevice *deviceExt, VkResult res, Error *e_rr) {

	if(res == VK_ERROR_DEVICE_LOST)
		AtomicI64_store(&deviceExt->lost, 1);

	return checkVkError(res, e_rr);
}

static const C8 *VkDeviceFault_addressType(VkDeviceFaultAddressTypeEXT type) {

	switch(type) {
		case VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT:                  return "invalid read";
		case VK_DEVICE_FAULT_ADDRESS_TYPE_WRITE_INVALID_EXT:                 return "invalid write";
		case VK_DEVICE_FAULT_ADDRESS_TYPE_EXECUTE_INVALID_EXT:               return "invalid execute";
		case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_UNKNOWN_EXT:   return "instruction pointer";
		case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_INVALID_EXT:   return "invalid instruction pointer";
		case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_FAULT_EXT:     return "faulting instruction";
		default:                                                             return "address";
	}
}

//Names a fault address: a buffer by its own device address, an image (or a buffer without one) by the binding the
// instance's messenger reported for it.

static void VkGraphicsDevice_logFaultAddress(
	GraphicsDevice *device, VkGraphicsInstance *instanceExt, const VkDeviceFaultAddressInfoEXT *info,
	const Allocator *alloc
) {

	CharString str = CharString_createNull();
	U64 offset = 0;
	const U64 address = info->reportedAddress;
	const C8 *type = VkDeviceFault_addressType(info->addressType);

	Bool named = GraphicsDevice_describeResource(device, address, 0, &str, alloc, NULL);

	if(!named) {

		const U64 handle = VkGraphicsInstance_findBinding(instanceExt, address, &offset);

		if(handle && GraphicsDevice_describeResource(device, 0, handle, &str, alloc, NULL)) {
			Log_errorLnx(
				"\t%s at 0x%" PRIx64 " (precision 0x%" PRIx64 "), in %.*s, +0x%" PRIx64 " into its binding",
				type, address, (U64) info->addressPrecision, (int) CharString_length(str), str.ptr, offset
			);

			CharString_free(&str, alloc);
			return;
		}
	}

	if(named)
		Log_errorLnx(
			"\t%s at 0x%" PRIx64 " (precision 0x%" PRIx64 "), in %.*s",
			type, address, (U64) info->addressPrecision, (int) CharString_length(str), str.ptr
		);

	else {

		Log_errorLnx(
			"\t%s at 0x%" PRIx64 " (precision 0x%" PRIx64 "), in nothing this device registered",
			type, address, (U64) info->addressPrecision
		);

		//What lies around it, since a read past a buffer's end lands right after it: the registered ranges, then the
		// bound ones (which also cover images and anything the registry has no address for).

		if(GraphicsDevice_describeNearest(device, address, &str, alloc, NULL))
			Log_errorLnx("\t\tnearest registered: %.*s", (int) CharString_length(str), str.ptr);

		CharString_free(&str, alloc);

		VkAddressBinding below, above;
		const U64 count = VkGraphicsInstance_nearestBindings(instanceExt, address, &below, &above);

		Log_errorLnx("\t\t%" PRIu64 " bindings reported", count);

		const VkAddressBinding sides[2] = { below, above };

		for(U32 i = 0; i < 2; ++i) {

			if(!sides[i].handle)
				continue;

			const Bool sideNamed = GraphicsDevice_describeResource(device, 0, sides[i].handle, &str, alloc, NULL);
			const C8 *what = sideNamed ? str.ptr : "not a registered object";

			Log_errorLnx(
				"\t\tnearest binding %s: 0x%" PRIx64 " to 0x%" PRIx64 " (0x%" PRIx64 " away), %s",
				i ? "above" : "below", sides[i].address, sides[i].address + sides[i].size,
				i ? sides[i].address - address : address - (sides[i].address + sides[i].size), what
			);

			CharString_free(&str, alloc);
		}
	}

	CharString_free(&str, alloc);
}

Bool VK_WRAP_FUNC(GraphicsDeviceRef_reportLoss)(GraphicsDeviceRef *deviceRef) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);
	VkGraphicsInstance *instanceExt = GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Vk);
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	if(!deviceExt || !deviceExt->device || !AtomicI64_load(&deviceExt->lost))
		return false;

	Log_errorLnx("Vulkan: device \"%s\" was lost", device->info.name);

	if(!deviceExt->getDeviceFaultInfo) {
		Log_errorLnx("\tVK_EXT_device_fault isn't available, so nothing is known about what it faulted on");
		return true;
	}

	//The counts first, then every entry they announce; the vendor binary is left out, being opaque.

	VkDeviceFaultCountsEXT counts = (VkDeviceFaultCountsEXT) { .sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT };
	ListVkDeviceFaultAddressInfoEXT addresses = (ListVkDeviceFaultAddressInfoEXT) { 0 };
	ListVkDeviceFaultVendorInfoEXT vendors = (ListVkDeviceFaultVendorInfoEXT) { 0 };

	if(deviceExt->getDeviceFaultInfo(deviceExt->device, &counts, NULL) < 0) {
		Log_errorLnx("\tvkGetDeviceFaultInfoEXT failed, so nothing is known about what it faulted on");
		return true;
	}

	counts.vendorBinarySize = 0;

	if (
		!ListVkDeviceFaultAddressInfoEXT_resize(&addresses, counts.addressInfoCount, alloc, NULL) ||
		!ListVkDeviceFaultVendorInfoEXT_resize(&vendors, counts.vendorInfoCount, alloc, NULL)
	) {
		Log_errorLnx("\tcouldn't allocate the fault report's %" PRIu32 " addresses", counts.addressInfoCount);
		goto clean;
	}

	VkDeviceFaultInfoEXT info = (VkDeviceFaultInfoEXT) {
		.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT,
		.pAddressInfos = addresses.ptrNonConst,
		.pVendorInfos = vendors.ptrNonConst
	};

	if(deviceExt->getDeviceFaultInfo(deviceExt->device, &counts, &info) < 0) {
		Log_errorLnx("\tvkGetDeviceFaultInfoEXT failed, so nothing is known about what it faulted on");
		goto clean;
	}

	Log_errorLnx("\t%s", info.description[0] ? info.description : "no description");

	if(!counts.addressInfoCount)
		Log_errorLnx("\tno fault address reported (a timeout faults nothing)");

	for(U32 i = 0; i < counts.addressInfoCount; ++i)
		VkGraphicsDevice_logFaultAddress(device, instanceExt, &addresses.ptr[i], alloc);

	for(U32 i = 0; i < counts.vendorInfoCount; ++i)
		Log_errorLnx(
			"\tvendor: %s (code 0x%" PRIx64 ", data 0x%" PRIx64 ")",
			vendors.ptr[i].description, (U64) vendors.ptr[i].vendorFaultCode, (U64) vendors.ptr[i].vendorFaultData
		);

clean:
	ListVkDeviceFaultAddressInfoEXT_free(&addresses, alloc);
	ListVkDeviceFaultVendorInfoEXT_free(&vendors, alloc);
	return true;
}

static Bool VkGraphicsDevice_isFencePending(const VkGraphicsDevice *deviceExt, U8 fifId) {
	return (deviceExt->commitFencePending >> fifId) & 1;
}

static void VkGraphicsDevice_setFencePending(VkGraphicsDevice *deviceExt, U8 fifId, Bool pending) {
	deviceExt->commitFencePending = (U8) ((deviceExt->commitFencePending & ~(1 << fifId)) | (!!pending << fifId));
}

Bool VK_WRAP_FUNC(GraphicsDeviceRef_wait)(GraphicsDeviceRef *deviceRef, Error *e_rr) {

	Bool s_uccess = true;
	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	VkFence pending[MAX_FRAMES_IN_FLIGHT];
	U32 pendingCount = 0;

	//Creation failed before there was anything to wait on

	if(!deviceExt->device)
		goto clean;

	//vkDeviceWaitIdle has no timeout, so a wedged submit turns the caller into a SILENT forever-hang.
	//A hard deadline would be dishonest in both directions: a slow but correct workload would be failed
	// by a number, and a real wedge would come back as an ordinary error a caller might swallow with the
	// device in an unknown state. So the wait itself never gives up: it runs in one second slices over
	// the pending commit fences and reports the stall while it lasts, which is what lets a pinned CI run
	// name the exact wait, and it fails only on what the driver actually reports, device loss included.
	//VK_TIMEOUT is tested by name, since checkVkError treats every non-negative result as success.
	//Deadline policy stays with the harness that owns the run, not with the runtime.

	for(U8 i = 0; i < device->framesInFlight; ++i)
		if(VkGraphicsDevice_isFencePending(deviceExt, i))
			pending[pendingCount++] = deviceExt->commitFence[i];

	for(U64 waited = 0; pendingCount; ) {

		const VkResult res = deviceExt->waitForFences(deviceExt->device, pendingCount, pending, true, 1 * SECOND);

		if(res != VK_TIMEOUT) {
			gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, res, e_rr));
			break;
		}

		++waited;

		if(!(waited % 5))
			Log_performanceLnx(
				"GraphicsDeviceRef_wait() still waiting on the commit fences after %"PRIu64"s, "
				"the device may be wedged", waited
			);
	}

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->deviceWaitIdle(deviceExt->device), e_rr));

clean:
	return s_uccess;
}

VkCommandAllocator *VkGraphicsDevice_getCommandAllocator(
	VkGraphicsDevice *device,
	U32 resolvedQueueId,
	U64 threadId,
	U8 frameInFlightId,
	U8 fifCount
) {

	const U64 threadCount = Platform_getThreads();

	if (
		!device ||
		resolvedQueueId >= device->resolvedQueues ||
		threadId >= threadCount ||
		frameInFlightId >= fifCount
	)
		return NULL;

	const U64 id = resolvedQueueId + (frameInFlightId * threadCount + threadId) * device->resolvedQueues;

	if(id >= device->commandPools.length)    //This can technically happen if thread count changes at runtime (servers?)
		return NULL;

	return device->commandPools.ptrNonConst + id;
}

UnifiedTexture *TextureRef_getUnifiedTextureIntern(TextureRef *tex, DeviceResourceVersion *version);

//Stands in for VK_KHR_push_descriptor when it is unavailable or disabled.
//Only the globals constant buffer is ever pushed, and each frame in flight has its own buffer that lives as long as
// the device, so a set per frame can be written once here and bound unchanged from then on.
//That is what makes the emulation cheap; there is no per frame update and so no risk of writing a set still in flight.
//Nothing has bound these sets yet on the call that creates them, so writing all of them up front is safe.

static Bool VkGraphicsDevice_createCBufferSets(GraphicsDevice *device, VkGraphicsDevice *deviceExt, Error *e_rr) {

	Bool s_uccess = true;

	const U32 count = device->framesInFlight;

	VkDescriptorSetLayout layouts[MAX_FRAMES_IN_FLIGHT];
	VkDescriptorBufferInfo bufferInfo[MAX_FRAMES_IN_FLIGHT];
	VkWriteDescriptorSet writes[MAX_FRAMES_IN_FLIGHT];

	const VkDescriptorLayout *cbufferLayout =
		DescriptorLayout_ext(DescriptorLayoutRef_ptr(device->defaultCBufferLayout), Vk);

	if(!cbufferLayout || !cbufferLayout->layouts[0])
		retError(clean, Error_invalidState(0, "VkGraphicsDevice_createCBufferSets() missing constant buffer layout"));

	for(U32 i = 0; i < count; ++i)
		layouts[i] = cbufferLayout->layouts[0];

	const VkDescriptorPoolSize poolSize = (VkDescriptorPoolSize) {
		.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
		.descriptorCount = count
	};

	const VkDescriptorPoolCreateInfo poolInfo = (VkDescriptorPoolCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = count,
		.poolSizeCount = 1,
		.pPoolSizes = &poolSize
	};

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->createDescriptorPool(deviceExt->device, &poolInfo, NULL, &deviceExt->cbufferPool), e_rr
	));

	const VkDescriptorSetAllocateInfo allocInfo = (VkDescriptorSetAllocateInfo) {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = deviceExt->cbufferPool,
		.descriptorSetCount = count,
		.pSetLayouts = layouts
	};

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->allocateDescriptorSets(deviceExt->device, &allocInfo, deviceExt->cbufferSets), e_rr
	));

	for (U32 i = 0; i < count; ++i) {

		DeviceBuffer *frameData = DeviceBufferRef_ptr(device->frameData[i]);

		bufferInfo[i] = (VkDescriptorBufferInfo) {
			.buffer = DeviceBuffer_ext(frameData, Vk)->buffer,
			.offset = 0,
			.range = frameData->resource.size
		};

		writes[i] = (VkWriteDescriptorSet) {
			.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			.dstSet = deviceExt->cbufferSets[i],
			.dstBinding = 0,
			.dstArrayElement = 0,
			.descriptorCount = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.pBufferInfo = &bufferInfo[i]
		};
	}

	deviceExt->updateDescriptorSets(deviceExt->device, count, writes, 0, NULL);

	Log_performanceLnx("Vulkan: emulating push descriptors with descriptor sets");

clean:

	if (!s_uccess && deviceExt->cbufferPool) {
		deviceExt->destroyDescriptorPool(deviceExt->device, deviceExt->cbufferPool, NULL);
		deviceExt->cbufferPool = NULL;
	}

	return s_uccess;
}

Bool VK_WRAP_FUNC(GraphicsDevice_finishInit)(GraphicsDeviceRef *deviceRef, Error *e_rr) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	if(deviceExt->cmdPushDescriptorSet || !device->defaultCBufferLayout)
		return true;

	return VkGraphicsDevice_createCBufferSets(device, deviceExt, e_rr);
}

//Sized for every descriptor type a push layout can hold: buffers, textures and, where the device has
// raytracing, acceleration structures. createDescriptorLayout refuses a sampler in a push layout on every
// backend, so no emulated set ever needs a SAMPLER or COMBINED_IMAGE_SAMPLER descriptor.
//INPUT_ATTACHMENT is deliberately absent: the work op refuses a subpass input as a push descriptor, so no
// set is ever allocated from a layout holding one. If that refusal is ever lifted, this list is the other
// place that has to hear about it (the fresh-pool error below is what fires otherwise).
//Over provisioned on purpose: one set holds at most OXC3_MAX_PUSH_DESCRIPTORS descriptors TOTAL, but a pool
// has to name a count per type, and descriptors are small enough that reserving the max for each is cheaper
// than being clever.
//64 sets is a frame's worth for anything ordinary. Going past it appends another pool rather than failing,
// so this is a stride and not a limit: the only cost of it being wrong is one more pool.

#define VK_PUSH_POOL_SETS 64

static Bool VkGraphicsDevice_addPushPool(
	GraphicsDevice *device,
	VkGraphicsDevice *deviceExt,
	ListVkDescriptorPool *pools,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	VkDescriptorPool pool = NULL;

	//Acceleration structures are the one type that can't simply be named: a pool size for them is only legal
	// where the device has raytracing, so that entry sits last and is dropped by poolSizeCount otherwise.

	const Bool hasRt = !!(device->info.capabilities.flags.features & EGraphicsFeatures_Raytracing);
	const U32 perType = VK_PUSH_POOL_SETS * OXC3_MAX_PUSH_DESCRIPTORS;

	const VkDescriptorPoolSize sizes[5] = {
		(VkDescriptorPoolSize) { .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,          .descriptorCount = perType },
		(VkDescriptorPoolSize) { .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,          .descriptorCount = perType },
		(VkDescriptorPoolSize) { .type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,           .descriptorCount = perType },
		(VkDescriptorPoolSize) { .type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,           .descriptorCount = perType },
		(VkDescriptorPoolSize) { .type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, .descriptorCount = perType }
	};

	const VkDescriptorPoolCreateInfo poolInfo = (VkDescriptorPoolCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = VK_PUSH_POOL_SETS,
		.poolSizeCount = hasRt ? 5 : 4,
		.pPoolSizes = sizes
	};

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->createDescriptorPool(deviceExt->device, &poolInfo, NULL, &pool), e_rr
	));

	gotoIfError3(clean, ListVkDescriptorPool_pushBack(pools, pool, alloc, e_rr));
	pool = NULL;        //Owned by the list now, so the cleanup below must not double destroy it

clean:

	if(pool)
		deviceExt->destroyDescriptorPool(deviceExt->device, pool, NULL);

	return s_uccess;
}

Bool VkGraphicsDevice_allocPushDescriptorSet(
	GraphicsDevice *device,
	VkDescriptorSetLayout layout,
	VkDescriptorSet *result,
	Error *e_rr
) {

	Bool s_uccess = true;

	VkGraphicsDevice *deviceExt = NULL;
	const Allocator *alloc = NULL;
	ListVkDescriptorPool *pools = NULL;

	if(!device || !layout || !result)
		retError(clean, Error_nullPointer(
			!device ? 0 : (!layout ? 1 : 2),
			"VkGraphicsDevice_allocPushDescriptorSet()::device, layout and result are required"
		));

	deviceExt = GraphicsDevice_ext(device, Vk);
	alloc = GraphicsDevice_getAlloc(device);
	pools = &deviceExt->pushPools[device->fifId];

	//Tracks whether the pool being tried was made a moment ago, because "exhausted" and "wrong shape for this
	// layout" are the SAME VkResult. Appending pools on the second one would spin forever making pools that
	// cannot serve the request either.

	Bool freshPool = false;

	for(;;) {

		//The set limit is known. Advancing before allocation avoids an expected out-of-pool allocation
		// failure (and its validation warning) every time a full pool rolls over.

		if(deviceExt->pushPoolSetCount[device->fifId] == VK_PUSH_POOL_SETS) {
			++deviceExt->pushPoolActive[device->fifId];
			deviceExt->pushPoolSetCount[device->fifId] = 0;
		}

		if(deviceExt->pushPoolActive[device->fifId] >= pools->length) {
			gotoIfError3(clean, VkGraphicsDevice_addPushPool(device, deviceExt, pools, alloc, e_rr));
			freshPool = true;
		}

		const VkDescriptorSetAllocateInfo allocInfo = (VkDescriptorSetAllocateInfo) {
			.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
			.descriptorPool = pools->ptr[deviceExt->pushPoolActive[device->fifId]],
			.descriptorSetCount = 1,
			.pSetLayouts = &layout
		};

		const VkResult res = deviceExt->allocateDescriptorSets(deviceExt->device, &allocInfo, result);

		if(res == VK_SUCCESS) {
			++deviceExt->pushPoolSetCount[device->fifId];
			break;
		}

		//A full pool is the expected end of that pool's life rather than a failure, and the spec allows both
		// of these for it. Move to the next pool, making one if this was the last. Anything else is real.

		if(res != VK_ERROR_OUT_OF_POOL_MEMORY && res != VK_ERROR_FRAGMENTED_POOL)
			gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, res, e_rr));

		//A pool that can't serve the layout when it is brand new is not exhausted, it is the wrong shape for it,
		// and every pool this makes is identical. Report that rather than allocating pools until the host is out
		// of memory.

		if(freshPool)
			retError(clean, Error_invalidState(
				0,
				"VkGraphicsDevice_allocPushDescriptorSet() a fresh pool couldn't serve this push descriptor layout, "
				"so it needs a descriptor type the pool doesn't reserve (see VkGraphicsDevice_addPushPool)"
			));

		++deviceExt->pushPoolActive[device->fifId];
		deviceExt->pushPoolSetCount[device->fifId] = 0;
	}

clean:
	return s_uccess;
}

void GraphicsDevice_rebindDescriptors(GraphicsDevice *device, VkCommandBuffer commandBuffer) {

	//Without bindless there's no default pipeline layout, table or push descriptor set to bind.
	//Every pipeline brings its own layout in that case, so there's nothing to do per frame.

	if(!device->defaultPipelineLayout || !device->defaultDescriptorTable)
		return;

	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	U64 bindingCount = device->info.capabilities.flags.features & EGraphicsFeatures_RayPipeline ? 3 : 2;

	VkPipelineLayout *defaultLayoutExt = PipelineLayout_ext(PipelineLayoutRef_ptr(device->defaultPipelineLayout), Vk);

	VkDescriptorTable *table = DescriptorTable_ext(DescriptorTableRef_ptr(device->defaultDescriptorTable), Vk);

	for(U64 i = 0; i < bindingCount; ++i) {

		VkPipelineBindPoint bindPoint = i == 0 ? VK_PIPELINE_BIND_POINT_COMPUTE : (
			i == 1 ? VK_PIPELINE_BIND_POINT_GRAPHICS : VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR
		);

		for(U64 j = 0, k = 0; j < table->bindCommands; ++j) {

			deviceExt->cmdBindDescriptorSets(
				commandBuffer,
				bindPoint,
				*defaultLayoutExt,
				table->offsets[j], table->counts[j], &table->sets[k],
				0, NULL
			);

			k += table->counts[j];
		}

		//The emulated path binds the set that was already written for this frame, so it costs one bind either way.

		//The globals set index is the space the device's cbuffer layout declares (see resources.hlsli's
		// vk::binding for the globals), which on SPIR-V is the set index itself.

		const VkDescriptorLayout *cbufferLayoutExt =
			DescriptorLayout_ext(DescriptorLayoutRef_ptr(device->defaultCBufferLayout), Vk);

		const U32 globalsSet = cbufferLayoutExt->setIds[0];

		if (!deviceExt->cmdPushDescriptorSet) {

			deviceExt->cmdBindDescriptorSets(
				commandBuffer,
				bindPoint,
				*defaultLayoutExt,
				globalsSet, 1, &deviceExt->cbufferSets[device->fifId],
				0, NULL
			);

			continue;
		}

		DeviceBuffer *frameData = DeviceBufferRef_ptr(device->frameData[device->fifId]);
		VkDeviceBuffer *frameDataExt = DeviceBuffer_ext(frameData, Vk);

		VkDescriptorBufferInfo bufferInfo = (VkDescriptorBufferInfo) {
			.buffer = frameDataExt->buffer,
			.offset = 0,
			.range = frameData->resource.size
		};

		VkWriteDescriptorSet cbv = (VkWriteDescriptorSet) {
			.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			.dstBinding = 0,
			.dstArrayElement = 0,
			.descriptorCount = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.pBufferInfo = &bufferInfo
		};

		deviceExt->cmdPushDescriptorSet(
			commandBuffer,
			bindPoint,
			*defaultLayoutExt,
			globalsSet,
			1,
			&cbv
		);
	}
}

//Replay (ECommandListFlags_Replayable), see VkReplayKept

//Moves the kept translation to the retired list of its frame in flight, the only frame that ran it, which frees it once
// that frame's fence came back and its timestamps were read

static Bool VkGraphicsDevice_retireKept(VkGraphicsDevice *deviceExt, U64 i, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	VkReplayKept kept = deviceExt->replayKept.ptr[i];
	ListVkReplayRetired *retired = &deviceExt->replayRetired[kept.fifId];

	//Room first and the entry out of replayKept next, so the push can't fail and no list ever owns what the other does

	gotoIfError3(clean, ListVkReplayRetired_reserve(retired, retired->length + 1, alloc, e_rr));
	gotoIfError3(clean, ListVkReplayKept_erase(&deviceExt->replayKept, i, e_rr));

	ListVkReplayState_free(&kept.states, alloc);
	ListU32_free(&kept.breadcrumbScopes, alloc);

	gotoIfError3(clean, ListVkReplayRetired_pushBack(
		retired, (VkReplayRetired) { .cmd = kept.cmd, .timestamps = kept.timestamps }, alloc, e_rr
	));

clean:
	return s_uccess;
}

//Puts each resource's trackers back to the state the translation found at its first use; takeExits takes the current
// state as its exit first.

static void VkReplayStates_restore(ListVkReplayState states, Bool takeExits) {

	for (U64 i = 0; i < states.length; ++i) {

		VkReplayState *state = &states.ptrNonConst[i];

		if (state->isImage) {

			if (takeExits) {
				state->exitStage = state->image->lastStage;
				state->exitAccess = state->image->lastAccess;
				state->exitLayout = state->image->lastLayout;
			}

			state->image->lastStage = state->savedStage;
			state->image->lastAccess = state->savedAccess;
			state->image->lastLayout = state->savedLayout;
			continue;
		}

		if (takeExits) {
			state->exitStage = state->buffer->lastStage;
			state->exitAccess = state->buffer->lastAccess;
		}

		state->buffer->lastStage = state->savedStage;
		state->buffer->lastAccess = state->savedAccess;
	}
}

//Translates the recording into a new kept translation for this frame in flight and image key, as a primary command
// buffer of its own that starts from the entry states (VkCommandBufferState_takeReplayEntry). Nothing of it runs here:
// every tracker gets its state back, and the submit moves them through entry and exit as it does at every replay.

static Bool VkGraphicsDevice_translateKept(
	GraphicsDeviceRef *deviceRef,
	CommandList *commandList,
	U64 imageKey,
	U64 stamp,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	VkReplayKept kept = (VkReplayKept) {
		.list = commandList,
		.recordId = commandList->recordId,
		.imageKey = imageKey,
		.stamp = stamp,
		.lastSubmitId = device->submitId,
		.fifId = device->fifId,
		.breadcrumbBase = (U32) device->breadcrumbScopes[device->fifId].length
	};

	//Its scopes claim the frame's breadcrumb slots from breadcrumbBase on, as a plain translation's do; those claims are
	// what a replay claims again, and a failed translation takes them back

	ListU32 *crumbs = &device->breadcrumbScopes[device->fifId];
	Bool translating = false, installed = false;

	if(!deviceExt->replayPool) {

		//Not TRANSIENT: a kept translation lives as long as its recording is submitted

		const VkCommandPoolCreateInfo poolInfo = (VkCommandPoolCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
			.queueFamilyIndex = deviceExt->queues[EVkCommandQueue_Graphics].queueId
		};

		gotoIfError3(clean, VkGraphicsDevice_check(
			deviceExt, deviceExt->createCommandPool(deviceExt->device, &poolInfo, NULL, &deviceExt->replayPool), e_rr
		));
	}

	const VkCommandBufferAllocateInfo bufferInfo = (VkCommandBufferAllocateInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = deviceExt->replayPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1
	};

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->allocateCommandBuffers(deviceExt->device, &bufferInfo, &kept.cmd), e_rr
	));

	//Query slots of its own for the list's timing points, numbered in the op order GraphicsDevice_buildTimings numbers
	// the frame's in: its slot i is the frame's slot base + i, wherever the list lands in a frame.

	if((device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps) && commandList->timingSlotCount) {

		const VkQueryPoolCreateInfo queryInfo = (VkQueryPoolCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
			.queryType = VK_QUERY_TYPE_TIMESTAMP,
			.queryCount = commandList->timingSlotCount
		};

		gotoIfError3(clean, VkGraphicsDevice_check(
			deviceExt, deviceExt->createQueryPool(deviceExt->device, &queryInfo, NULL, &kept.timestamps), e_rr
		));

		kept.timestampCount = commandList->timingSlotCount;
	}

	//Without ONE_TIME_SUBMIT, since it is submitted again; without SIMULTANEOUS_USE, since only submits of its own
	// frame in flight run it, after that frame's fence came back (a second use in one submit takes another one).

	const VkCommandBufferBeginInfo beginInfo = (VkCommandBufferBeginInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
	};

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->beginCommandBuffer(kept.cmd, &beginInfo), e_rr));

	if(kept.timestamps)
		deviceExt->cmdResetQueryPool(kept.cmd, kept.timestamps, 0, kept.timestampCount);

	VkCommandBufferState keptState = (VkCommandBufferState) {
		.buffer = kept.cmd,
		.breadcrumbSlot = U32_MAX,
		.replayStates = &kept.states,
		.replayTimestamps = kept.timestamps,
		.replayTimestampCount = kept.timestampCount
	};

	//Room for a slot per scope first (GraphicsDevice_replayKeeps checked they fit), so none of them goes without one

	if(device->breadcrumbs)
		gotoIfError3(clean, ListU32_reserve(crumbs, crumbs->length + commandList->activeScopes.list.length, alloc, e_rr));

	translating = true;

	const U8 *ptr = commandList->data.ptr;

	for (U64 j = 0; j < commandList->commandOps.length; ++j) {
		CommandOpInfo info = commandList->commandOps.ptr[j];
		(VK_WRAP_FUNC(CommandList_process))(commandList, deviceRef, info.op, ptr, &keptState);
		ptr += info.opSize;
	}

	//A plain translation prints a failed step and skips it for this submit only; a kept one would skip it at every one

	if(keptState.replayFailed)
		retError(clean, Error_invalidState(
			0, "VkGraphicsDevice_translateKept() a step of the recording failed (printed above), so it isn't kept"
		));

	if(crumbs->length > kept.breadcrumbBase)
		gotoIfError3(clean, ListU32_createCopySubset(
			*crumbs, kept.breadcrumbBase, crumbs->length - kept.breadcrumbBase, alloc, &kept.breadcrumbScopes, e_rr
		));

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->endCommandBuffer(kept.cmd), e_rr));

	VkReplayStates_restore(kept.states, true);
	translating = false;

	gotoIfError3(clean, ListVkReplayKept_pushBack(&deviceExt->replayKept, kept, alloc, e_rr));
	installed = true;
	++device->replayMisses;

clean:

	if(translating)
		VkReplayStates_restore(kept.states, false);

	if (!installed) {

		if(kept.cmd)
			deviceExt->freeCommandBuffers(deviceExt->device, deviceExt->replayPool, 1, &kept.cmd);

		if(kept.timestamps)
			deviceExt->destroyQueryPool(deviceExt->device, kept.timestamps, NULL);

		ListVkReplayState_free(&kept.states, alloc);
		ListU32_free(&kept.breadcrumbScopes, alloc);

		if(crumbs->length > kept.breadcrumbBase)        //Shrinking doesn't allocate
			ListU32_resize(crumbs, kept.breadcrumbBase, alloc, NULL);
	}

	return s_uccess;
}

//Runs the kept translation of a Replayable recording (GraphicsDevice_replayKeeps) for this frame in flight, image key
// and breadcrumb claim position, translating one first when there is none. The frame's current command buffer ends with
// the transitions of the recording's resources to their entry states, the kept one follows it in the submit, and the
// frame goes on in the next command buffer of its pool (frameSegments, segment counts the ones this frame took), with
// nothing bound yet.

static Bool VkGraphicsDevice_replay(
	GraphicsDeviceRef *deviceRef,
	CommandList *commandList,
	VkCommandBufferState *state,
	U32 *segment,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	const U64 imageKey = CommandList_replayImageKey(commandList);
	const U64 stamp = CommandList_replayStamp(commandList);
	const U32 timestampBase = deviceExt->timestampCursor;
	const U32 graphicsQueueId = deviceExt->queues[EVkCommandQueue_Graphics].queueId;
	ListU32 *crumbs = &device->breadcrumbScopes[device->fifId];

	//A translation of an earlier recording of the list (or of a freed list at its address), or of an older stamp
	// (a swapchain resized, a bound descriptor table written), never matches again

	for(U64 i = deviceExt->replayKept.length; i > 0; --i) {

		const VkReplayKept *kept = &deviceExt->replayKept.ptr[i - 1];

		if(kept->list == commandList && (kept->recordId != commandList->recordId || kept->stamp != stamp))
			gotoIfError3(clean, VkGraphicsDevice_retireKept(deviceExt, i - 1, alloc, e_rr));
	}

	//One per frame in flight, swapchain images and breadcrumb claim position (its slots are baked in; in a steady frame it
	// is always the same); not one this submit runs already (the list twice in one submit)

	U64 found = U64_MAX;

	for(U64 i = 0; i < deviceExt->replayKept.length && found == U64_MAX; ++i) {

		const VkReplayKept *kept = &deviceExt->replayKept.ptr[i];

		if (
			kept->list == commandList && kept->fifId == device->fifId && kept->imageKey == imageKey &&
			kept->breadcrumbBase == crumbs->length && kept->lastSubmitId != device->submitId
		)
			found = i;
	}

	//A replay claims the slots its scopes were translated with, at the same position, so the frame's breadcrumbScopes name
	// what the GPU writes there (a translation claims them as it goes)

	if (found != U64_MAX) {

		if(device->breadcrumbs)
			gotoIfError3(clean, ListU32_pushAll(crumbs, deviceExt->replayKept.ptr[found].breadcrumbScopes, alloc, e_rr));

		++device->replayHits;
	}

	else {
		gotoIfError3(clean, VkGraphicsDevice_translateKept(deviceRef, commandList, imageKey, stamp, e_rr));
		found = deviceExt->replayKept.length - 1;
	}

	VkReplayKept *kept = &deviceExt->replayKept.ptrNonConst[found];

	//The transitions from the tracked states to the entry states, merged into one barrier: the same ones a fresh
	// translation makes at each resource's first scope, moved in front of the scopes before it, which don't name it

	//Room for one barrier per resource first, so no transition fails after an earlier one moved its tracker

	gotoIfError3(clean, ListVkImageMemoryBarrier2_reserve(
		&deviceExt->imageTransitions, deviceExt->imageTransitions.length + kept->states.length, alloc, e_rr
	));

	gotoIfError3(clean, ListVkBufferMemoryBarrier2_reserve(
		&deviceExt->bufferTransitions, deviceExt->bufferTransitions.length + kept->states.length, alloc, e_rr
	));

	VkDependencyInfo dependency = (VkDependencyInfo) { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO };

	for (U64 i = 0; i < kept->states.length; ++i) {

		const VkReplayState *entry = &kept->states.ptr[i];

		if(entry->isImage)
			gotoIfError3(clean, VkUnifiedTexture_transition(
				entry->image, entry->entryStage, entry->entryAccess, entry->entryLayout, graphicsQueueId, &entry->range,
				&deviceExt->imageTransitions, &dependency, alloc, e_rr
			));

		else gotoIfError3(clean, VkDeviceBuffer_transition(
			entry->buffer, entry->entryStage, entry->entryAccess, graphicsQueueId, 0, 0,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));
	}

	if(dependency.imageMemoryBarrierCount || dependency.bufferMemoryBarrierCount)
		deviceExt->cmdPipelineBarrier2(state->buffer, &dependency);

	ListVkBufferMemoryBarrier2_clear(&deviceExt->bufferTransitions, e_rr);
	ListVkImageMemoryBarrier2_clear(&deviceExt->imageTransitions, e_rr);

	//What it takes is allocated first, so once the frame's command buffer ended nothing fails before the kept one and
	// its exit states are in: the submit's command buffers (these two and the frame's last one), its timing slots and the
	// frame's next command buffer

	gotoIfError3(clean, ListVkCommandBuffer_reserve(
		&deviceExt->submitBuffers, deviceExt->submitBuffers.length + 3, alloc, e_rr
	));

	//Its timing points take the frame's slots GraphicsDevice_buildTimings gave the list; the frame's timestamp read
	// takes them from its own pool

	if(kept->timestamps && device->timingSlots[device->fifId]) {

		const VkReplayTiming timing = (VkReplayTiming) {
			.pool = kept->timestamps, .base = timestampBase, .count = kept->timestampCount
		};

		gotoIfError3(clean, ListVkReplayTiming_pushBack(&deviceExt->replayTimings[device->fifId], timing, alloc, e_rr));
	}

	deviceExt->timestampCursor = timestampBase + commandList->timingSlotCount;

	//The frame goes on in a command buffer of its own pool, reset with it

	ListVkCommandBuffer *segments = &deviceExt->frameSegments[device->fifId];

	if (*segment == segments->length) {

		const VkCommandAllocator *allocator = VkGraphicsDevice_getCommandAllocator(
			deviceExt, deviceExt->queues[EVkCommandQueue_Graphics].resolvedQueueId, 0, device->fifId, device->framesInFlight
		);

		const VkCommandBufferAllocateInfo bufferInfo = (VkCommandBufferAllocateInfo) {
			.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
			.commandPool = allocator->pool,
			.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
			.commandBufferCount = 1
		};

		VkCommandBuffer next = NULL;

		gotoIfError3(clean, VkGraphicsDevice_check(
			deviceExt, deviceExt->allocateCommandBuffers(deviceExt->device, &bufferInfo, &next), e_rr
		));

		if(!ListVkCommandBuffer_pushBack(segments, next, alloc, e_rr)) {
			deviceExt->freeCommandBuffers(deviceExt->device, allocator->pool, 1, &next);
			s_uccess = false;
			goto clean;
		}
	}

	//The frame's command buffer ends here, and the kept one follows it in the frame's vkQueueSubmit

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->endCommandBuffer(state->buffer), e_rr));
	gotoIfError3(clean, ListVkCommandBuffer_pushBack(&deviceExt->submitBuffers, state->buffer, alloc, e_rr));
	gotoIfError3(clean, ListVkCommandBuffer_pushBack(&deviceExt->submitBuffers, kept->cmd, alloc, e_rr));

	kept->lastSubmitId = device->submitId;

	//It leaves every resource it transitions in the exit state

	for (U64 i = 0; i < kept->states.length; ++i) {

		const VkReplayState *exit = &kept->states.ptr[i];

		if (exit->isImage) {
			exit->image->lastStage = exit->exitStage;
			exit->image->lastAccess = exit->exitAccess;
			exit->image->lastLayout = exit->exitLayout;
		}

		else {
			exit->buffer->lastStage = exit->exitStage;
			exit->buffer->lastAccess = exit->exitAccess;
		}
	}

	state->buffer = segments->ptr[(*segment)++];

	const VkCommandBufferBeginInfo beginInfo = (VkCommandBufferBeginInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
	};

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->beginCommandBuffer(state->buffer, &beginInfo), e_rr));
	VkCommandBufferState_forgetBound(state);

clean:
	return s_uccess;
}

Bool VK_WRAP_FUNC(GraphicsDevice_submitCommands)(
	GraphicsDeviceRef *deviceRef,
	const ListCommandListRef *commandLists,
	const ListSwapchainRef *swapchains,
	CBufferData *cbufferData,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	//Unpack ext

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	GraphicsInstance *instance = GraphicsInstanceRef_ptr(device->instance);
	VkGraphicsInstance *instanceExt = GraphicsInstance_ext(instance, Vk);

	CharString temp = CharString_createNull();
	U32 acquiredImages = 0;                     //Entries of waitSemaphoresList this submit acquired into

	//Reserve temp storage

	gotoIfError3(clean, ListVkCommandBuffer_clear(&deviceExt->submitBuffers, e_rr));
	gotoIfError3(clean, ListVkSwapchainKHR_clear(&deviceExt->swapchainHandles, e_rr));
	gotoIfError3(clean, ListVkSwapchainKHR_reserve(
		&deviceExt->swapchainHandles, !swapchains ? 0 : swapchains->length, alloc, e_rr
	));

	gotoIfError3(clean, ListU32_clear(&deviceExt->swapchainIndices, e_rr));
	gotoIfError3(clean, ListU32_reserve(&deviceExt->swapchainIndices, !swapchains ? 0 : swapchains->length, alloc, e_rr));

	gotoIfError3(clean, ListVkResult_clear(&deviceExt->results, e_rr));
	gotoIfError3(clean, ListVkResult_resize(&deviceExt->results, !swapchains ? 0 : swapchains->length, alloc, e_rr));

	gotoIfError3(clean, ListVkSemaphore_clear(&deviceExt->waitSemaphoresList, e_rr));
	gotoIfError3(clean, ListVkSemaphore_reserve(
		&deviceExt->waitSemaphoresList, (!swapchains ? 0 : swapchains->length) + 1, alloc, e_rr
	));

	gotoIfError3(clean, ListVkPipelineStageFlags_clear(&deviceExt->waitStages, e_rr));
	gotoIfError3(clean, ListVkPipelineStageFlags_reserve(
		&deviceExt->waitStages, (!swapchains ? 0 : swapchains->length) + 1, alloc, e_rr
	));

	//Wait for previous frame semaphore

	VkFence *fence = &deviceExt->commitFence[device->fifId];

	//Only wait when a submit is actually pending on this fence; see commitFencePending.
	//Whether one was is kept for the timestamp read below, since the flag is cleared as soon as the fence is reset.

	const Bool slotWasPending = VkGraphicsDevice_isFencePending(deviceExt, device->fifId);

	if (device->submitId > device->framesInFlight && slotWasPending) {

		//Until it signals, however long that takes: the fence and the slot's command pool are reset right after, and
		// resetting either while the submit still runs is undefined. VK_TIMEOUT is tested by name, since checkVkError
		// treats every non-negative result as success. A CPU device executing a backlog of slow frames is where a
		// single bounded wait runs out.

		for(U64 waited = 0; ; ) {

			const VkResult res = deviceExt->waitForFences(deviceExt->device, 1, fence, true, 1 * SECOND);

			if(res != VK_TIMEOUT) {
				gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, res, e_rr));
				break;
			}

			++waited;

			if(!(waited % 5))
				Log_performanceLnx(
					"GraphicsDevice_submitCommands() still waiting on the frame's commit fence after %"PRIu64"s, "
					"the device may be wedged", waited
				);
		}

		gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->resetFences(deviceExt->device, 1, fence), e_rr));
		VkGraphicsDevice_setFencePending(deviceExt, device->fifId, false);

		//That fence also proves any compaction copy recorded in this slot has run, so the structures it
		// replaced can go. Their buffers ride resourcesInFlight; only the handles are left to us.

		ListVkAccelerationStructureKHR *retired = &deviceExt->retiredAs[device->fifId];

		for(U64 i = 0; i < retired->length; ++i)
			deviceExt->destroyAccelerationStructure(deviceExt->device, retired->ptr[i], NULL);

		gotoIfError3(clean, ListVkAccelerationStructureKHR_clear(retired, e_rr));

		//And the swapchains a resize replaced: the same fence proves nothing still uses their images.

		ListVkSwapchainKHR *retiredChains = &deviceExt->retiredSwapchains[device->fifId];

		for(U64 i = 0; i < retiredChains->length; ++i)
			deviceExt->destroySwapchain(deviceExt->device, retiredChains->ptr[i], NULL);

		gotoIfError3(clean, ListVkSwapchainKHR_clear(retiredChains, e_rr));
	}

	//An emulated push descriptor set lives exactly as long as the frame that recorded it, and the fence above
	// is what proves the GPU is done reading it. So the frame's pools go back wholesale here rather than a set
	// at a time, which is the entire reason they are per frame in the first place.
	//No-op on a device with VK_KHR_push_descriptor, where nothing ever allocates one, and on the skip paths
	// above: an unused slot has empty pools, and a failed submit left nothing on the GPU to outlive.

	for(U64 i = 0; i < deviceExt->pushPools[device->fifId].length; ++i)
		gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->resetDescriptorPool(
			deviceExt->device, deviceExt->pushPools[device->fifId].ptr[i], 0
		), e_rr));

	deviceExt->pushPoolActive[device->fifId] = 0;
	deviceExt->pushPoolSetCount[device->fifId] = 0;

	//Read back and resolve the timestamps of the frame that used this slot framesInFlight submits ago, now that its
	// fence has proven it done. A host read, no GPU copy: the fence is the barrier. Best effort, since a failed read
	// back only costs a frame of timings, never the submit.

	if (
		(device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps) &&
		device->submitId > device->framesInFlight && slotWasPending && device->timingSlots[device->fifId]
	) {
		const U32 slots = device->timingSlots[device->fifId];
		Buffer ticks = Buffer_createNull();

		if(Buffer_createUninitializedBytes(slots * sizeof(U64), alloc, &ticks, NULL)) {

			//The slots of a kept translation the frame ran are in that translation's pool (replayTimings, in slot order),
			// so the frame's own pool is only read in between: it never wrote those, and an unwritten query isn't available.

			const ListVkReplayTiming kept = deviceExt->replayTimings[device->fifId];
			U64 *t = (U64*) ticks.ptrNonConst;
			VkResult qr = VK_SUCCESS;

			for (U64 k = 0, at = 0; k <= kept.length && qr == VK_SUCCESS; ++k) {

				const U32 end = k < kept.length ? kept.ptr[k].base : slots;

				if(end > at)
					qr = deviceExt->getQueryPoolResults(
						deviceExt->device, deviceExt->timestampPool[device->fifId], (U32) at, (U32) (end - at),
						(end - at) * sizeof(U64), t + at, sizeof(U64), VK_QUERY_RESULT_64_BIT
					);

				if(k == kept.length || qr != VK_SUCCESS)
					continue;

				const VkReplayTiming range = kept.ptr[k];

				if(range.base + range.count > slots)        //Never, as the frame's slots count every list's
					qr = VK_INCOMPLETE;

				else qr = deviceExt->getQueryPoolResults(
					deviceExt->device, range.pool, 0, range.count,
					range.count * sizeof(U64), t + range.base, sizeof(U64), VK_QUERY_RESULT_64_BIT
				);

				at = range.base + range.count;
			}

			if(qr == VK_ERROR_DEVICE_LOST)
				AtomicI64_store(&deviceExt->lost, 1);

			if(qr == VK_SUCCESS) {

				const U32 vb = deviceExt->timestampValidBits;
				const U64 mask = vb >= 64 ? U64_MAX : (((U64) 1 << vb) - 1);

				for(U32 k = 0; k < slots; ++k)
					t[k] &= mask;

				GraphicsDevice_resolveTimings(device, device->fifId, t, slots, deviceExt->timestampPeriod, alloc, NULL);
			}

			Buffer_free(&ticks, alloc);
		}
	}

	gotoIfError3(clean, ListVkReplayTiming_clear(&deviceExt->replayTimings[device->fifId], e_rr));

	//Whatever this frame last ran is done now, its fence came back above or had nothing pending, and its timestamps
	// were read: the kept translations retired from it can go.

	ListVkReplayRetired *retired = &deviceExt->replayRetired[device->fifId];

	for (U64 i = 0; i < retired->length; ++i) {

		deviceExt->freeCommandBuffers(deviceExt->device, deviceExt->replayPool, 1, &retired->ptr[i].cmd);

		if(retired->ptr[i].timestamps)
			deviceExt->destroyQueryPool(deviceExt->device, retired->ptr[i].timestamps, NULL);
	}

	gotoIfError3(clean, ListVkReplayRetired_clear(retired, e_rr));

	//Acquire swapchain images

	for(U64 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

		Swapchain *swapchain = SwapchainRef_ptr(swapchains->ptr[i]);
		UnifiedTexture *unifiedTexture = TextureRef_getUnifiedTextureIntern(swapchains->ptr[i], NULL);

		//A swapchain that owns its images has no presentation engine to acquire from and nothing to present to,
		// so the next image is simply the next one in the ring and no semaphore has to be waited on.
		//It is left out of the present lists entirely,
		// which is what keeps a frame with only these from presenting at all.

		if(swapchain->base.resource.flags & EGraphicsResourceFlag_InternalOwnsImages) {
			unifiedTexture->currentImageId = (U8) ((unifiedTexture->currentImageId + 1) % unifiedTexture->images);
			continue;
		}

		VkSwapchain *swapchainExt = TextureRef_getImplExtT(VkSwapchain, swapchains->ptr[i]);

		//Which submit a later resize has to wait out. Stamped at ACQUIRE, because a frame may carry swapchains
		//and no command lists at all, and such a frame still acquires and presents.

		swapchainExt->lastSubmitId = device->submitId;

		VkSemaphore semaphore = swapchainExt->semaphores.ptr[device->fifId];

		U32 currImg = 0;

		const VkResult acquired = deviceExt->acquireNextImage(
			deviceExt->device,
			swapchainExt->swapchain,
			1 * SECOND,
			semaphore,
			VK_NULL_HANDLE,
			&currImg
		);

		//Tested by name, since checkVkError passes every non-negative result: with no image acquired the semaphore
		// is never signalled, and a submit waiting on it would never complete.

		if(acquired == VK_TIMEOUT || acquired == VK_NOT_READY)
			retError(clean, Error_timedOut(
				0, 1 * SECOND, "VkGraphicsDevice_submitCommands() no swapchain image became available"
			));

		gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, acquired, e_rr));

		//The semaphore first, and counted, since from here on a failed frame still has to wait on it (see clean).

		VkPipelineStageFlagBits pipelineStage =
			(swapchain->base.resource.flags & EGraphicsResourceFlag_ShaderWrite ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : 0) |
			VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
			VK_PIPELINE_STAGE_TRANSFER_BIT |
			VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

		gotoIfError3(clean, ListVkSemaphore_pushBack(&deviceExt->waitSemaphoresList, semaphore, alloc, e_rr));
		gotoIfError3(clean, ListVkPipelineStageFlags_pushBack(&deviceExt->waitStages, pipelineStage, alloc, e_rr));
		++acquiredImages;

		unifiedTexture->currentImageId = (U8) currImg;

		//Pushed rather than written at i, since the virtual ones above leave gaps the present lists must not carry.

		gotoIfError3(clean, ListVkSwapchainKHR_pushBack(&deviceExt->swapchainHandles, swapchainExt->swapchain, alloc, e_rr));
		gotoIfError3(clean, ListU32_pushBack(&deviceExt->swapchainIndices, unifiedTexture->currentImageId, alloc, e_rr));
	}

	//Prepare per frame cbuffer

	{
		DeviceBuffer *frameData = DeviceBufferRef_ptr(device->frameData[device->fifId]);

		for (U32 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

			SwapchainRef *swapchainRef = swapchains->ptr[i];
			Swapchain *swapchain = SwapchainRef_ptr(swapchainRef);

			Bool allowComputeExt = swapchain->base.resource.flags & EGraphicsResourceFlag_ShaderWrite;

			UnifiedTextureImage managedImage = TextureRef_getCurrImage(swapchainRef, 0);

			if(cbufferData) {
				cbufferData->swapchains[i * 2 + 0] = managedImage.readHandle;
				cbufferData->swapchains[i * 2 + 1] = allowComputeExt ? managedImage.writeHandle : 0;
			}
		}

		if(cbufferData)
			*(CBufferData*)frameData->resource.mappedMemoryExt = *cbufferData;

		DeviceMemoryBlock block = device->allocator.blocks.ptr[frameData->resource.blockId];
		Bool incoherent = !(block.allocationTypeExt & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

		if (incoherent) {

			VkMappedMemoryRange range = (VkMappedMemoryRange){
				.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
				.memory = (VkDeviceMemory)block.ext,
				.offset = frameData->resource.blockOffset,
				.size = sizeof(CBufferData)
			};

			gotoIfError3(clean, VkGraphicsDevice_check(
				deviceExt, deviceExt->flushMappedMemoryRanges(deviceExt->device, 1, &range), e_rr
			));
		}
	}

	//Record command list

	VkCommandBuffer commandBuffer = NULL;

	VkCommandQueue queue = deviceExt->queues[EVkCommandQueue_Graphics];
	U32 graphicsQueueId = queue.queueId;

	//Empty lists still record while there is pending CPU data or a pending pull: that submit only moves the data
	//(GraphicsDeviceRef_submitCommands refuses empty lists when nothing is pending)

	if((commandLists && commandLists->length) || device->pendingResources.length || device->pendingPulls.length) {

		U32 threadId = 0;

		VkCommandAllocator *allocator = VkGraphicsDevice_getCommandAllocator(
			deviceExt, queue.resolvedQueueId, threadId, device->fifId, device->framesInFlight
		);

		if(!allocator)
			retError(clean, Error_nullPointer(0, "VkGraphicsDevice_submitCommands() command allocator is NULL"));

		//We create command pools only the first FRAMES_IN_FLIGHT frames, after that they're cached.
		//This is because we have space for [queues][threads][FRAMES_IN_FLIGHT] command pools.
		//Allocating them all even though currently only 1 x FRAMES_IN_FLIGHT are used is quite suboptimal.
		//We only have the space to allow for using more in the future.

		if(!allocator->pool) {

			//TODO: Multi thread command recording

			VkCommandPoolCreateInfo poolInfo = (VkCommandPoolCreateInfo) {
				.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
				.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
				.queueFamilyIndex = queue.queueId
			};

			gotoIfError3(clean, checkVkError(
				deviceExt->createCommandPool(deviceExt->device, &poolInfo, NULL, &allocator->pool),
				e_rr
			));

			if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName) {

				gotoIfError3(clean, CharString_format(
					alloc, &temp, e_rr,
					"%s command pool (thread: %"PRIu32", frame id: %"PRIu32")",
					queue.type == EVkCommandQueue_Graphics ? "Graphics" : (
						queue.type == EVkCommandQueue_Compute ? "Compute" : "Copy"
					),
					threadId, device->fifId
				));

				VkDebugUtilsObjectNameInfoEXT debugName = (VkDebugUtilsObjectNameInfoEXT) {
					.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
					.objectType = VK_OBJECT_TYPE_COMMAND_POOL,
					.pObjectName = temp.ptr,
					.objectHandle = (U64) allocator->pool
				};

				gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));

				CharString_free(&temp, alloc);
			}
		}

		//The pool keeps its memory for the next recording of this frame, so the driver doesn't hand it out and take it back

		else gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->resetCommandPool(
			deviceExt->device, allocator->pool, 0
		), e_rr
		));

		//Allocate command buffer if not present yet

		if (!allocator->cmd) {

			VkCommandBufferAllocateInfo bufferInfo = (VkCommandBufferAllocateInfo) {
				.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
				.commandPool = allocator->pool,
				.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
				.commandBufferCount = 1
			};

			gotoIfError3(clean, checkVkError(
				deviceExt->allocateCommandBuffers(deviceExt->device, &bufferInfo, &allocator->cmd),
				e_rr
			));

			if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName) {

				gotoIfError3(clean, CharString_format(
					alloc, &temp, e_rr,
					"%s command buffer (thread: %"PRIu32", frame id: %"PRIu32")",
					queue.type == EVkCommandQueue_Graphics ? "Graphics" : (
						queue.type == EVkCommandQueue_Compute ? "Compute" : "Copy"
					),
					threadId, device->fifId
				));

				VkDebugUtilsObjectNameInfoEXT debugName = (VkDebugUtilsObjectNameInfoEXT) {
					.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
					.objectType = VK_OBJECT_TYPE_COMMAND_BUFFER,
					.pObjectName = temp.ptr,
					.objectHandle = (U64) allocator->cmd
				};

				gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));

				CharString_free(&temp, alloc);
			}
		}

		//Start buffer. A frame that runs kept translations goes on in more of them after each (frameSegments), which the
		// pool reset above reset as well.

		commandBuffer = allocator->cmd;
		U32 segment = 0;

		VkCommandBufferBeginInfo beginInfo = (VkCommandBufferBeginInfo) {
			.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
		};

		gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->beginCommandBuffer(commandBuffer, &beginInfo), e_rr));

		//Start copies

		VkCommandBufferState state = (VkCommandBufferState) { .buffer = commandBuffer };

		//The uploads handleNextFrame records get a breadcrumb of their own, as everything else outside a scope does

		GraphicsDevice_startBreadcrumbs(device);

		const U32 uploads = GraphicsDevice_claimBreadcrumb(device, GRAPHICS_BREADCRUMB_UPLOADS);
		VkGraphicsDevice_breadcrumb(device, deviceExt, commandBuffer, uploads, 1, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT);

		gotoIfError3(clean, GraphicsDeviceRef_handleNextFrame(deviceRef, &state, e_rr));

		VkGraphicsDevice_breadcrumb(device, deviceExt, commandBuffer, uploads, 2, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);

		//Build this frame's timing entries and reset the pool it will write into. buildTimings clears the previous
		// frame's entries at this slot, so it must run after the resolve above has read them.

		device->timingSlots[device->fifId] = (device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps)
			? GraphicsDevice_buildTimings(device, device->fifId, commandLists, alloc) : 0;

		deviceExt->timestampCursor = 0;

		//Grow the pool when a frame needs more slots than it currently holds; buildTimings capped total at the ceiling,
		// so the doubling converges. A pool is recreated only when a frame passes the high-water mark, so it happens
		// once and never for a caller that stays under the initial capacity.

		if(device->timingSlots[device->fifId] > deviceExt->timestampCapacity[device->fifId]) {

			U32 newCap = deviceExt->timestampCapacity[device->fifId] ? deviceExt->timestampCapacity[device->fifId] : 1;

			while(newCap < device->timingSlots[device->fifId])
				newCap <<= 1;

			if(deviceExt->timestampPool[device->fifId])
				deviceExt->destroyQueryPool(deviceExt->device, deviceExt->timestampPool[device->fifId], NULL);

			VkQueryPoolCreateInfo growInfo = (VkQueryPoolCreateInfo) {
				.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
				.queryType = VK_QUERY_TYPE_TIMESTAMP,
				.queryCount = newCap
			};

			if(deviceExt->createQueryPool(
				deviceExt->device, &growInfo, NULL, &deviceExt->timestampPool[device->fifId]
			) == VK_SUCCESS)
				deviceExt->timestampCapacity[device->fifId] = newCap;

			else {
				deviceExt->timestampPool[device->fifId] = NULL;
				deviceExt->timestampCapacity[device->fifId] = 0;
				device->timingSlots[device->fifId] = 0;
			}
		}

		if(device->timingSlots[device->fifId])
			deviceExt->cmdResetQueryPool(
				commandBuffer, deviceExt->timestampPool[device->fifId], 0, device->timingSlots[device->fifId]
			);

		//Ensure ubo and staging buffer are the correct states

		VkDependencyInfo dependency = (VkDependencyInfo) { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO };

		VkDeviceBuffer *uboExt = DeviceBuffer_ext(DeviceBufferRef_ptr(device->frameData[device->fifId]), Vk);

		gotoIfError3(clean, VkDeviceBuffer_transition(
			uboExt,
			VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
			VK_ACCESS_2_UNIFORM_READ_BIT,
			graphicsQueueId,
			0,
			0,
			&deviceExt->bufferTransitions,
			&dependency, alloc, e_rr
		));

		if(dependency.bufferMemoryBarrierCount)
			deviceExt->cmdPipelineBarrier2(commandBuffer, &dependency);

		ListVkBufferMemoryBarrier2_clear(&deviceExt->bufferTransitions, e_rr);

		//Descriptors bind lazily at the first work op that needs them (bindful), so a purely bindful frame
		// never pays for the default set setup.

		//Kept translations of recordings that weren't submitted for a while are retired; a freed list's never come back

		for(U64 i = deviceExt->replayKept.length; i > 0; --i)
			if(device->submitId - deviceExt->replayKept.ptr[i - 1].lastSubmitId > GRAPHICS_REPLAY_MAX_IDLE_SUBMITS)
				gotoIfError3(clean, VkGraphicsDevice_retireKept(deviceExt, i - 1, alloc, e_rr));

		//Record commands

		for (U64 i = 0; i < (!commandLists ? 0 : commandLists->length); ++i) {

			state.scopeCounter = 0;
			state.breadcrumbSlot = U32_MAX;
			CommandList *commandList = CommandListRef_ptr(commandLists->ptr[i]);

			//A Replayable recording runs its kept translation; one that can't be kept is translated as usual, with a
			// performance warning naming why

			if(GraphicsDevice_replayKeeps(device, commandList)) {
				gotoIfError3(clean, VkGraphicsDevice_replay(deviceRef, commandList, &state, &segment, e_rr));
				continue;
			}

			const U8 *ptr = commandList->data.ptr;

			for (U64 j = 0; j < commandList->commandOps.length; ++j) {
				CommandOpInfo info = commandList->commandOps.ptr[j];
				(VK_WRAP_FUNC(CommandList_process))(commandList, deviceRef, info.op, ptr, &state);
				ptr += info.opSize;
			}
		}

		//Readbacks are recorded after the frame's commands so they observe this frame's results

		const U32 readbacks = GraphicsDevice_claimBreadcrumb(device, GRAPHICS_BREADCRUMB_READBACKS);
		VkGraphicsDevice_breadcrumb(device, deviceExt, state.buffer, readbacks, 1, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT);

		gotoIfError3(clean, GraphicsDeviceRef_flushPendingPulls(deviceRef, &state, e_rr));

		VkGraphicsDevice_breadcrumb(device, deviceExt, state.buffer, readbacks, 2, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);

		//Transition back swapchains to present

		//Combine transitions into one call.

		dependency = (VkDependencyInfo) {
			.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
			.dependencyFlags = 0
		};

		for (U64 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

			SwapchainRef *swapchainRef = swapchains->ptr[i];

			//PRESENT_SRC is meaningless for a swapchain that owns its images: nothing presents it,
			// and whatever reads it next transitions it the way it would any other render target.
			//It is still tracked in flight, since its images are as much in use as a presented one's.

			if(!(SwapchainRef_ptr(swapchainRef)->base.resource.flags & EGraphicsResourceFlag_InternalOwnsImages)) {

				VkUnifiedTexture *imageExt = TextureRef_getCurrImgExtT(swapchainRef, Vk, 0);

				VkImageSubresourceRange range = (VkImageSubresourceRange) {
					.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
					.levelCount = 1,
					.layerCount = 1
				};

				gotoIfError3(clean, VkUnifiedTexture_transition(
					imageExt,
					VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
					0,
					VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
					graphicsQueueId,
					&range,
					&deviceExt->imageTransitions,
					&dependency, alloc, e_rr
				));
			}

			if(!GraphicsDevice_isInFlight(device, swapchainRef) && RefPtr_inc(swapchainRef))
				gotoIfError3(clean, GraphicsDevice_addInFlight(device, swapchainRef, alloc, e_rr));
		}

		if(dependency.imageMemoryBarrierCount)
			deviceExt->cmdPipelineBarrier2(state.buffer, &dependency);

		ListVkImageMemoryBarrier2_clear(&deviceExt->imageTransitions, e_rr);

		//End buffer, the last of the frame's when it ran kept translations

		gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->endCommandBuffer(state.buffer), e_rr));

		if(deviceExt->submitBuffers.length)
			gotoIfError3(clean, ListVkCommandBuffer_pushBack(&deviceExt->submitBuffers, state.buffer, alloc, e_rr));
	}

	//Submit queue
	//TODO: Multiple queues

	VkSemaphore signalSemaphores = deviceExt->submitSemaphores.ptr[device->fifId];

	VkSubmitInfo submitInfo = (VkSubmitInfo) {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.waitSemaphoreCount = (U32) deviceExt->waitSemaphoresList.length,
		.pWaitSemaphores = deviceExt->waitSemaphoresList.ptr,
		//Keyed on what will actually be PRESENTED, rather than on how many swapchains were submitted.
		//A binary semaphore signalled with nothing waiting on it stays signalled,
		// and signalling it again next frame is invalid,
		// so a frame whose swapchains all own their images must not signal one at all.

		.signalSemaphoreCount = (Bool) deviceExt->swapchainHandles.length,
		.pSignalSemaphores = swapchains && swapchains->length ? &signalSemaphores : NULL,
		.pCommandBuffers = deviceExt->submitBuffers.length ? deviceExt->submitBuffers.ptr : &commandBuffer,
		.commandBufferCount = deviceExt->submitBuffers.length ? (U32) deviceExt->submitBuffers.length : !!commandBuffer,
		.pWaitDstStageMask = deviceExt->waitStages.ptr
	};

	//Recorded BEFORE propagating any error, since clean submits empty only while the fence has nothing pending.

	VkResult submitRes = deviceExt->queueSubmit(queue.queue, 1, &submitInfo, *fence);
	VkGraphicsDevice_setFencePending(deviceExt, device->fifId, submitRes == VK_SUCCESS);
	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, submitRes, e_rr));

	//Presents

	//Only the swapchains the acquire above pushed, which is the physical ones.
	//A frame that drove nothing but swapchains owning their images presents nothing and ends in memory.

	if(deviceExt->swapchainHandles.length) {

		VkPresentInfoKHR presentInfo = (VkPresentInfoKHR) {
			.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
			.waitSemaphoreCount = 1,
			.pWaitSemaphores = &signalSemaphores,
			.swapchainCount = (U32) deviceExt->swapchainHandles.length,
			.pSwapchains = deviceExt->swapchainHandles.ptr,
			.pImageIndices = deviceExt->swapchainIndices.ptr,
			.pResults = deviceExt->results.ptrNonConst
		};

		gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->queuePresentKHR(queue.queue, &presentInfo), e_rr));

		//The results follow the PUSHED order, so walking the caller's list needs the same skip to stay in step.

		for(U64 i = 0, j = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

			SwapchainRef *swapchainRef = swapchains->ptr[i];
			Swapchain *swapchain = SwapchainRef_ptr(swapchainRef);

			if(swapchain->base.resource.flags & EGraphicsResourceFlag_InternalOwnsImages)
				continue;

			const VkResult res = deviceExt->results.ptr[j];
			++j;

			gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, res, e_rr));

			if(res == VK_SUBOPTIMAL_KHR) {

				Window *window = swapchain->info.window;

				if(window)
					window->requireResize = true;
			}
		}
	}

clean:

	//A frame that failed before its vkQueueSubmit still submits, empty, so its slot ends the way a successful one does.
	//The fence gets a signal pending, which is what the next submit at this slot and every device wait rely on: a
	// fence left reset with the flag still set would be waited on forever.
	//The acquire semaphores get their wait, since acquiring into one whose signal nobody consumed is invalid.
	//What is left is the acquired images, which stay unpresented until the swapchain is recreated.
	//The slot's recording state needs nothing: its pool is reset before the next use, and a pool may be reset
	// with a buffer still recording.
	//Its timings were never written, so the slot's next reuse must not resolve them.

	if(!s_uccess) {

		if(!VkGraphicsDevice_isFencePending(deviceExt, device->fifId)) {

			const VkSubmitInfo emptySubmit = (VkSubmitInfo) {
				.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
				.waitSemaphoreCount = acquiredImages,
				.pWaitSemaphores = acquiredImages ? deviceExt->waitSemaphoresList.ptr : NULL,
				.pWaitDstStageMask = acquiredImages ? deviceExt->waitStages.ptr : NULL
			};

			const VkResult emptyRes = deviceExt->queueSubmit(
				deviceExt->queues[EVkCommandQueue_Graphics].queue, 1, &emptySubmit, deviceExt->commitFence[device->fifId]
			);

			VkGraphicsDevice_setFencePending(deviceExt, device->fifId, emptyRes == VK_SUCCESS);

			if(emptyRes == VK_ERROR_DEVICE_LOST)        //Where a frame failing for another reason finds the loss
				AtomicI64_store(&deviceExt->lost, 1);
		}

		device->timingSlots[device->fifId] = 0;
	}

	ListVkImageCopy_clear(&deviceExt->imageCopyRanges, e_rr);
	ListVkBufferMemoryBarrier2_clear(&deviceExt->bufferTransitions, e_rr);
	ListVkImageMemoryBarrier2_clear(&deviceExt->imageTransitions, e_rr);
	CharString_free(&temp, alloc);

	return s_uccess;
}

Bool VkGraphicsDevice_commitMemory(GraphicsDevice *device, VkBuffer buffer, Error *e_rr) {

	Bool s_uccess = true;

	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);
	const VkCommandQueue queue = deviceExt->queues[EVkCommandQueue_Graphics];

	VkCommandPool pool = NULL;
	VkFence fence = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;
	Bool submitted = false;

	if(AtomicI64_load(&deviceExt->lost))        //A lost device runs nothing, so there is nothing to commit
		goto clean;

	//Its own pool, buffer and fence: no state is shared with a frame or another commit, so only the queue needs a lock

	const VkCommandPoolCreateInfo poolInfo = (VkCommandPoolCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
		.queueFamilyIndex = queue.queueId
	};

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->createCommandPool(deviceExt->device, &poolInfo, NULL, &pool), e_rr
	));

	const VkCommandBufferAllocateInfo bufferInfo = (VkCommandBufferAllocateInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = pool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1
	};

	VkCommandBuffer cmd = NULL;
	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->allocateCommandBuffers(deviceExt->device, &bufferInfo, &cmd), e_rr
	));

	const VkCommandBufferBeginInfo beginInfo = (VkCommandBufferBeginInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
	};

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->beginCommandBuffer(cmd, &beginInfo), e_rr));

	deviceExt->cmdFillBuffer(cmd, buffer, 0, 4, 0);

	//Every later command on the queue, in any later submit, is ordered after the fill

	const VkMemoryBarrier2 barrier = (VkMemoryBarrier2) {
		.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
		.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
		.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
		.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
		.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT
	};

	const VkDependencyInfo dependency = (VkDependencyInfo) {
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.memoryBarrierCount = 1,
		.pMemoryBarriers = &barrier
	};

	deviceExt->cmdPipelineBarrier2(cmd, &dependency);

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->endCommandBuffer(cmd), e_rr));

	const VkFenceCreateInfo fenceInfo = (VkFenceCreateInfo) { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->createFence(deviceExt->device, &fenceInfo, NULL, &fence), e_rr
	));

	//The device lock is what every vkQueueSubmit holds, so it is held for the submit alone: the wait below would
	// otherwise stall the next frame's submit for as long as the commit takes. Already held when a resource is
	// created inside a submit, where submitting first is legal and lands ahead of that frame.

	const VkSubmitInfo submitInfo = (VkSubmitInfo) {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.commandBufferCount = 1,
		.pCommandBuffers = &cmd
	};

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "VkGraphicsDevice_commitMemory() couldn't acquire the device lock"));

	const VkResult submitRes = deviceExt->queueSubmit(queue.queue, 1, &submitInfo, fence);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	acq = ELockAcquire_Invalid;
	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, submitRes, e_rr));
	submitted = true;

	//Until it signals, however long the commit takes; the pool can't be destroyed while the buffer runs

	for(;;) {

		const VkResult res = deviceExt->waitForFences(deviceExt->device, 1, &fence, true, 1 * SECOND);

		if(res != VK_TIMEOUT) {
			gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, res, e_rr));
			break;
		}
	}

	submitted = false;

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	//A failed wait leaves the buffer possibly running: the device is lost then, so idling it is what makes the
	// destruction below legal

	if(submitted)
		deviceExt->deviceWaitIdle(deviceExt->device);

	if(fence)
		deviceExt->destroyFence(deviceExt->device, fence, NULL);

	if(pool)
		deviceExt->destroyCommandPool(deviceExt->device, pool, NULL);

	return s_uccess;
}

void VkCommandBufferState_forgetBound(VkCommandBufferState *commandBuffer) {

	//The emitted state trackers reset and the next work op's lazy bind re-emits whatever was last bound (default or
	// custom), rather than eagerly binding defaults the remaining commands might never use.

	commandBuffer->defaultDescriptorsBound = false;

	for(U8 bindfulI = 0; bindfulI < 3; ++bindfulI) {
		commandBuffer->lastBoundTable[bindfulI] = NULL;
		commandBuffer->lastBoundLayout[bindfulI] = VK_NULL_HANDLE;
		commandBuffer->lastPushLayout[bindfulI] = VK_NULL_HANDLE;
		commandBuffer->pushConstantsEmitted[bindfulI] = false;
		commandBuffer->lastPushDescLayout[bindfulI] = VK_NULL_HANDLE;
		commandBuffer->pushDescriptorsEmitted[bindfulI] = false;
	}

	//Reset temporary variables to avoid invalid caching behavior

	for (U64 i = 0; i < EPipelineType_Count; ++i)
		commandBuffer->pipelines[i] = NULL;

	commandBuffer->boundScissor = (VkRect2D) { 0 };
	commandBuffer->boundViewport = (VkViewport) { 0 };
	commandBuffer->boundBuffers = (SetPrimitiveBuffersCmd) { 0 };
	commandBuffer->stencilRef = 0;
	commandBuffer->stencilRefEmitted = false;
	commandBuffer->blendConstants = F32x4_zero();
	commandBuffer->blendConstantsEmitted = false;
}

Bool VkCommandBufferState_takeReplayEntry(
	VkCommandBufferState *temp,
	void *resource,
	Bool isImage,
	VkPipelineStageFlags2 stage,
	VkAccessFlags2 access,
	VkImageLayout layout,
	const VkImageSubresourceRange *range,
	Bool *taken,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	*taken = false;

	for(U64 i = 0; i < temp->replayStates->length; ++i)
		if(temp->replayStates->ptr[i].buffer == resource)        //Seen before: transitioned as usual
			return s_uccess;

	VkReplayState state = (VkReplayState) {
		.entryStage = (VkPipelineStageFlagBits2) stage,
		.entryAccess = (VkAccessFlagBits2) access,
		.entryLayout = layout,
		.isImage = isImage
	};

	if (isImage) {
		state.image = (VkUnifiedTexture*) resource;
		state.savedStage = state.image->lastStage;
		state.savedAccess = state.image->lastAccess;
		state.savedLayout = state.image->lastLayout;
		state.range = *range;
	}

	else {
		state.buffer = (VkDeviceBuffer*) resource;
		state.savedStage = state.buffer->lastStage;
		state.savedAccess = state.buffer->lastAccess;
	}

	gotoIfError3(clean, ListVkReplayState_pushBack(temp->replayStates, state, alloc, e_rr));

	//The translation goes on from the entry state, which the submit puts it in before it runs

	if (isImage) {
		state.image->lastStage = state.entryStage;
		state.image->lastAccess = state.entryAccess;
		state.image->lastLayout = layout;
	}

	else {
		state.buffer->lastStage = state.entryStage;
		state.buffer->lastAccess = state.entryAccess;
	}

	*taken = true;

clean:
	return s_uccess;
}

Bool VkGraphicsDevice_reserveBindings(GraphicsDevice *device, U64 count, Error *e_rr) {

	Bool s_uccess = true;
	VkGraphicsInstance *instanceExt = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!device)
		retError(clean, Error_nullPointer(0, "VkGraphicsDevice_reserveBindings()::device is required"));

	if(!count || !(device->info.capabilities.flags.featuresExt & EVkGraphicsFeatures_AddressBindingReport))
		goto clean;

	GraphicsInstance *instance = GraphicsInstanceRef_ptr(device->instance);
	instanceExt = GraphicsInstance_ext(instance, Vk);

	acq = SpinLock_lock(&instanceExt->bindingLock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "VkGraphicsDevice_reserveBindings() couldn't acquire the binding lock"));

	const U64 length = instanceExt->bindings.list.length;

	if(count > U64_MAX - length)
		retError(clean, Error_overflow(1, length, count, "VkGraphicsDevice_reserveBindings()::count overflows the records"));

	//With the allocator onAddressBinding inserts with, since the records have one owner

	gotoIfError3(clean, HashSetVkAddressBinding_reserve(&instanceExt->bindings, length + count, instance->alloc, e_rr));

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&instanceExt->bindingLock);

	return s_uccess;
}

Bool VkGraphicsDevice_flush(GraphicsDeviceRef *deviceRef, VkCommandBufferState *commandBuffer, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	//Uploads call this before the frame's first list; a BLAS update in a list can call it after a kept translation split the
	// frame, and then the pending copies and builds stay in the frame's one submit.

	if(deviceExt->submitBuffers.length)
		return s_uccess;

	const U64 splits = GraphicsDevice_logThrottled(
		device, EGraphicsDeviceMessage_SubmitFlushed, 1 * SECOND
	);

	if(splits)
		Log_performanceLnx(
			"Vulkan: submit was split mid recording because pending copies or AS builds crossed the flush "
			"threshold, which adds a GPU sync point; raise flushThreshold or batch smaller uploads "
			"(%u since the last report)", (U32) splits
		);

	//End current command list

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->endCommandBuffer(commandBuffer->buffer), e_rr));

	//Submit only the copy command list

	const VkSubmitInfo submitInfo = (VkSubmitInfo) {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.pCommandBuffers = &commandBuffer->buffer,
		.commandBufferCount = 1
	};

	//Pending as soon as the submit is accepted, so a failure before the reset below leaves the fence marked as
	// carrying a signal, and the frame's own failure path won't submit on it a second time.

	const VkCommandQueue queue = deviceExt->queues[EVkCommandQueue_Graphics];
	const VkResult submitRes = deviceExt->queueSubmit(queue.queue, 1, &submitInfo, deviceExt->commitFence[device->fifId]);
	VkGraphicsDevice_setFencePending(deviceExt, device->fifId, submitRes == VK_SUCCESS);
	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, submitRes, e_rr));

	//Wait for the device; the submit this flush splits is still being recorded, so it isn't complete yet

	gotoIfError3(clean, GraphicsDeviceRef_waitFlush(deviceRef, e_rr));

	//The flush borrowed this frame's commit fence and waited on it through deviceWaitIdle, so it is now signaled.
	//Reset it, otherwise the frame's own vkQueueSubmit below would be handed an already-signaled fence, which is invalid.
	//The pending flag stays false until that real submit sets it.

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->resetFences(deviceExt->device, 1, &deviceExt->commitFence[device->fifId]), e_rr
	));

	VkGraphicsDevice_setFencePending(deviceExt, device->fifId, false);

	//Reset command list

	const U32 threadId = 0;

	const VkCommandAllocator *allocator = VkGraphicsDevice_getCommandAllocator(
		deviceExt, queue.resolvedQueueId, threadId, device->fifId, device->framesInFlight
	);

	//The pool keeps its memory here too

	gotoIfError3(clean, VkGraphicsDevice_check(deviceExt, deviceExt->resetCommandPool(
		deviceExt->device, allocator->pool, 0
	), e_rr));

	//Re-open

	const VkCommandBufferBeginInfo beginInfo = (VkCommandBufferBeginInfo) {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
	};

	gotoIfError3(clean, VkGraphicsDevice_check(
		deviceExt, deviceExt->beginCommandBuffer(commandBuffer->buffer, &beginInfo), e_rr
	));

	//The fresh buffer has no descriptor state

	VkCommandBufferState_forgetBound(commandBuffer);

clean:
	return s_uccess;
}
