# Minimum spec

OxC3 is not made for devices older than 3 years. OxC3's spec for newer versions would require more recent devices to ensure developers don't keep on having to deal with the backwards compatibility for devices that aren't relevant anymore. For example; phones get replaced approx every 3 years. So it's safe to take 2 years back if you assume a development time/rollout of a year (at the time of OxC3 0.2).

*Keep in mind that a minor or major version change can change this spec! It might be that there was an oversight and a device/api was released that disagreed with our minimum spec. If the device/api is important enough, we might change the future spec (but never in patch versions. Only in minor/major). Please check the changelog to verify.*

We're mainly targeting the following systems in OxC3 0.2. Though older systems will work too, but without important features such as Bindless.

- Phones:
  - Apple iPhone 12 (A14); only via Metal3 support.

  - Samsung S21 (Samsung SM-G991x).
  - Google Pixel 5a.
  - Xiaomi Redmi Note 8.
  - Raytracing capable:
    - Samsung S22 (SM-S901x).

- Laptop:
  - Nvidia RTX 3060 Laptop GPU.
  - AMD RX 6600M.
  - Apple Macbook Pro 14 (M1 Pro); only via Metal3 support.
- PCs:
  - Nvidia RTX 3060.
  - AMD 6600 XT.
  - Intel A750.

*Just because these are the target minimum specs doesn't mean older hardware is unsupported*. The hard requirements should be looked at instead to determine if the device is supported. ***These are just minimum feature targets, they aren't all tested.***

## List of Vulkan requirements

Because of this, a device needs the following requirements to be OxC3 compatible:

- Vulkan 1.1 or higher.
- Tessellation shaders are required, but geometry shaders are optional.
- More than 512 MiB of CPU + GPU visible memory (At least 1GB total).
- Required instance extensions:
  - VK_KHR_get_physical_device_properties2
  - VK_KHR_external_memory_capabilities
  - EGraphicsFeatures_SwapchainCompute is always supported
- Supported instance extensions (optional):
  - Debug build only:
    - VK_EXT_debug_report
    - VK_EXT_debug_utils
  - VK_KHR_surface (and the variant of the platform such as VK_KHR_win32_surface)
  - VK_EXT_swapchain_colorspace
- Required device extensions:
  - VK_KHR_synchronization2
  - VK_EXT_scalar_block_layout (core in 1.2) with scalarBlockLayout: shaders are compiled with DXIL's buffer layout
    (`-fvk-use-dx-layout`), which places a structured element or cbuffer member the way D3D12 does, and only the scalar
    layout rules allow that on Vulkan (a 12 byte element, for one).
  - VK_KHR_swapchain
    - Requires at least 1 image layer.
    - Requires ability to make 3 images.
    - Requires usage flags of transfer (src, dst), sampled, storage, color attachment bits.
    - Requires FIFO or MAILBOX. Allows FIFO_RELAXED and IMMEDIATE as well.
    - Requires inherit alpha or opaque support.
    - Application is responsible for presenting image in the right rotation if SwapchainInfo::requiresManualComposite.
- Device extensions that can be queried (not all are supported yet):
  - VK_KHR_push_descriptor (with maxPushDescriptors >= OXC3_MAX_PUSH_DESCRIPTORS) as EVkGraphicsFeatures_PerformantPushDescriptor.
    Named for the performance rather than the capability: pushing descriptors always works, the flag only says
    the device does it natively instead of through the emulation described below.
    Vulkan only, because it's the only api where pushing descriptors isn't a given; D3D12 has root descriptors and
    Metal has argument buffers, so there'd be nothing to branch on there and it isn't a generic feature bit.
    A device without it is not rejected; both kinds of push are emulated. The device's own globals buffer is
    fixed for the whole frame, so each frame in flight gets one descriptor set for it, written once and bound
    unchanged from then on; backend finalization builds those sets during device creation, after the shared
    code creates the globals buffers and layouts. Allocation failure fails device creation. A caller's push
    descriptors (and the rotated copy's textures) change per work op, so every emission takes a set of its own from that frame's
    descriptor pools, which are reset wholesale once the frame's fence proves the GPU done with them and grow
    by appending another pool when one runs out.
    A one-time performance warning is logged when the emulated globals sets are created.
    Android emulators are the common case, since gfxstream drops the extension from the guest even when the host
    driver exposes it.
    Setting OXC3_DISABLE_CAPABILITIES=PerformantPushDescriptor runs the emulation on a device that has the
    extension, which is how it is tested without an emulator. That variable is not specific to this feature or
    to Vulkan: see "Disabling capabilities" below.
  - Debug build only:
    - VK_EXT_debug_marker as internal flag
  - VK_KHR_shader_float16_int8 as F16
  - VK_KHR_draw_indirect_count as MultiDrawIndirectCount
  - VK_KHR_shader_atomic_int64 as AtomicI64
  - VK_KHR_performance_query as internal flag
  - VK_KHR_ray_tracing_pipeline as RaytracingPipeline
  - VK_KHR_ray_query as RayQuery
  - VK_KHR_acceleration_structure && (RaytracingPipeline || RaytracingQuery) as Raytracing
  - VK_EXT_ray_tracing_invocation_reorder (.rayTracingInvocationReorder) as RayReorder, never the NV extension, whose SPIR-V form OxC3 doesn't emit; if its .rayTracingInvocationReorderReorderingHint property is also set, RayReorderActual (features2): the device actually reorders rather than exposing a no-op API
  - VK_KHR_ray_tracing_position_fetch as RayTriPosition (covers both the RayQuery and ray-pipeline shader forms)
  - VK_NV_cluster_acceleration_structure (.clusterAccelerationStructure) as RayClusterAS (features2; mega geometry cluster BLAS/CLAS)
  - VK_NV_partitioned_acceleration_structure (.partitionedAccelerationStructure) as RayPartitionedTLAS (features2; mega geometry PTLAS)
  - VK_KHR_acceleration_structure .accelerationStructureIndirectBuild as RayIndirectASBuild (features2; GPU-driven classic AS builds)
  - VK_EXT_descriptor_heap (.descriptorHeap) as DescriptorHeap (features2); only reported when Bindless also passed, so the feature implies the same baseline on both APIs
  - VkPhysicalDeviceLimits.timestampComputeAndGraphics, with a non-zero timestampValidBits on the graphics queue family, as Timestamps (features2); limits.timestampPeriod gives the nanoseconds per tick stored in capabilities.timestampPeriod, and results are masked to timestampValidBits before conversion
  - VkPhysicalDeviceLimits.maxComputeWorkGroupInvocations and maxComputeSharedMemorySize as the informational capabilities.nativeGroupThreads and nativeGroupSharedBytes
  - VK_NV_cooperative_vector as CoopVec (cooperative vectors; .cooperativeVectorTraining as CoopVecTraining)
  - VK_KHR_cooperative_matrix as CoopMat (cooperative matrix / GEMM)
  - VK_EXT_shader_float8 as CoopFP8 (.shaderFloat8 - the additive FP8 e4m3/e5m2 cooperative tier)
  - VK_EXT_mesh_shader as MeshShader
  - VK_KHR_opacity_micromap (.micromap) + its VK_KHR_device_address_commands dependency (.deviceAddressCommands, which micromap array creation needs) + VK_KHR_index_type_uint8 (.indexTypeUint8) as RayMicromapOpacity. VK_EXT_opacity_micromap is not used: a device offering only EXT gets no opacity micromaps. 8-bit OMM indices need no separate capability, since KHR permits VK_INDEX_TYPE_UINT8 (VUID-VkAccelerationStructureTrianglesOpacityMicromapKHR-indexType-11570); index_type_uint8 is required because that index type is only valid with it below Vulkan 1.4. RayMicromapOpacityActual (features2) is NOT read from Vulkan at all; it is derived, see below.
  - VK_KHR_dynamic_rendering as DirectRendering
  - VK_KHR_deferred_host_operations is required for raytracing. Otherwise all raytracing extensions will be forced off.
  - VK_KHR_multiview as Multiview.
  - VK_KHR_fragment_shading_rate as VariableRateShading
  - VK_NV_compute_shader_derivatives as ComputeDeriv as long as computeDerivativeGroupLinear is true.
  - VK_KHR_maintenance4 as Vk extension Maintainance4. Without this extension, max buffer size and allocation size is 256 MiB.
  - VK_KHR_buffer_device_address as Vk extension BufferDeviceAddress. Without this extension the device buffer addresses are 0.
  - VK_KHR_driver_properties as GraphicsDeviceInfo::driverInfo; empty if unsupported.
  - VK_EXT_conditional_rendering (.conditionalRendering) as Predication (features2).
  - VK_KHR_pipeline_executable_properties (.pipelineExecutableInfo) as PipelineExecutableInfo (features2).
  - VK_EXT_device_fault (.deviceFault) as DeviceFault (features2).
  - VK_AMD_buffer_marker as WriteBufferImmediate (features2).
  - VK_KHR_shader_integer_dot_product (.shaderIntegerDotProduct) as IntegerDot4x8 (features2).
  - VK_KHR_shader_clock (.shaderSubgroupClock and .shaderDeviceClock) as ShaderClockSubgroup and ShaderClockDevice (features2), one bit each.
  - VK_EXT_external_memory_host as Vk extension ExternalHostMemory.
  - VK_EXT_memory_priority (.memoryPriority) as Vk extension MemoryPriority.
  - VK_MESA_experiment_tier1 and VK_MESA_experiment_tier2 as ExperimentTier1 and ExperimentTier2 (features2), a tier the driver claims and OxC3 gives no meaning (see graphics_api.md).
  - VK_EXT_pageable_device_local_memory (.pageableDeviceLocalMemory), with MemoryPriority, as Vk extension PageableMemory.
  - VK_EXT_device_address_binding_report (.reportAddressBinding), when the instance has VK_EXT_debug_utils, as Vk extension AddressBindingReport.
  - VK_EXT_subgroup_size_control (.subgroupSizeControl, with compute in requiredSubgroupSizeStages) as Vk extension SubgroupSizeControl, and minSubgroupSize to maxSubgroupSize (held to 4 to 128) as waveSizeMin and waveSizeMax; without it both are subgroupSize.
- sampleRateShading of true.
- maxMemoryAllocationSize and maxBufferSize of a minimum of 256MiB (ideally should use <=128MiB).
- SubgroupOperations extension: subgroupSize of 4 - 128. subgroup operations of basic, vote, ballot are required. Available only in compute by default. arithmetic and shuffle are optional.
- shaderStorageImageReadWithoutFormat and shaderStorageImageWriteWithoutFormat turned on.
- shaderSampledImageArrayDynamicIndexing, shaderStorageBufferArrayDynamicIndexing, shaderUniformBufferArrayDynamicIndexing, shaderStorageBufferArrayDynamicIndexing, descriptorIndexing turned on.
- samplerAnisotropy, drawIndirectFirstInstance, independentBlend, imageCubeArray, fullDrawIndexUint32, depthClamp, depthBiasClamp, multiDrawIndirect turned on.
- Either BCn (textureCompressionBC) or ASTC (textureCompressionASTC_LDR) compression *must* be supported (can be both supported).
- shaderInt16 support.
- maxColorAttachments and maxFragmentOutputAttachments of 8 or higher.
- maxDescriptorSetInputAttachments, maxPerStageDescriptorInputAttachments of 7 or higher.
- MSAA support of 1 and 4 or higher (framebufferColorSampleCounts, framebufferDepthSampleCounts, framebufferNoAttachmentsSampleCounts, framebufferStencilSampleCounts, sampledImageColorSampleCounts, sampledImageDepthSampleCounts, sampledImageIntegerSampleCounts, sampledImageStencilSampleCounts). Support for MSAA 2 is non default.
  - MSAA2x and MSAA8x graphics features are enabled if all of these support it.
- maxComputeSharedMemorySize of 16KiB or higher.
- maxComputeWorkGroupCount[N] of U16_MAX or higher.
- maxComputeWorkGroupInvocations of 512 or higher.
- maxFragmentCombinedOutputResources of 16 or higher.
- maxFragmentInputComponents of 112 or higher.
- maxFramebufferWidth, maxFramebufferHeight, maxImageDimension1D,  maxImageDimension2D, maxImageDimensionCube, maxViewportDimensions[i] of 16Ki or higher.
- maxFramebufferLayers, maxImageDimension3D, maxImageArrayLayers of 256 or higher.
- maxPushConstantsSize of 128 or higher.
- maxSamplerAllocationCount of 996 or higher (see "Why 996 samplers" below).
- maxSamplerAnisotropy of 16 or higher.
- maxStorageBufferRange of 128MiB or higher.
- maxSamplerLodBias of 4 or higher.
- maxUniformBufferRange of 64KiB or higher.
- maxVertexInputAttributeOffset of 2047 or higher.
- maxVertexInputAttributes, maxVertexInputBindings of 16 or higher.
- maxVertexInputBindingStride of 2048 or higher.
- maxVertexOutputComponents of 124 or higher.
- maxComputeWorkGroupSize[0,1] of 512 or higher and maxComputeWorkGroupSize[2] of 64 or higher.
- maxMemoryAllocationCount of 4096 or higher.
- viewportBoundsRange[0] <= -32768.
- viewportBoundsRange[1] >= 32767.
- Requires UBO alignment of <=256.
- Supported tesselation:
  - maxTessellationControlPerVertexInputComponents, maxTessellationControlPerVertexOutputComponents, maxTessellationEvaluationInputComponents, maxTessellationEvaluationOutputComponents of 124 or higher.
  - maxTessellationControlTotalOutputComponents of 4088 or higher.
  - maxTessellationControlPerPatchOutputComponents of 120 or higher.
  - maxTessellationGenerationLevel of 64 or higher.
  - maxTessellationPatchSize of 32 or higher.

### Extensions

#### Bindless

Bindless is defined as having a large amount of descriptors bound that reduce the need to switch states (such as bindings or descriptor tables). There are generally three ways of bindless; statically sized arrays with a predefined size (placed at either different offsets or at the same position), dynamically sized arrays that get their size set by the engine or full bindless (a full buffer of descriptors exposed that can get cast to whatever descriptor). The first two are supported everywhere Bindless is. The third (full bindless / descriptor heaps) used to be D3D12-only, but VK_EXT_descriptor_heap now standardizes it on Vulkan too, so it's exposed as the separate DescriptorHeap feature (features2) + the DescriptorHeap shader extension (SM6.6 dynamic resources on DXIL, SPV_EXT_descriptor_heap on SPIRV); it stays optional since mobile support will lag. On SPIR-V such a shader compiles at vulkan1.3, which DXC requires for the heap lowering.

The shader side will expose these two versions of bindless as two different extensions; `Bindless` and `UnboundArraySize`.

From the graphics side, Bindless and UnboundArraySize are the same extension and so only Bindless will be exposed as a feature. The most important factor is device support; all modern PC hardware supports bindless, but older/cheaper phones don't or have performance issues with it.

Bindless is supported when the GPU has the following capabilities:

- maxBoundDescriptorSets of 4 or higher.
- maxPerStageDescriptorSamplers of 2048 or higher.
- maxPerStageDescriptorUniformBuffers of 12 or higher.
- maxPerStageDescriptorStorageBuffers of 500k or higher.
- maxPerStageDescriptorSampledImages of 250k or higher.
- maxPerStageDescriptorStorageImages of 250k or higher.
- maxPerStageResources of 1M or higher.
- maxDescriptorSetSamplers of 2048 or higher.
- maxDescriptorSetUniformBuffers of 12 or higher.
- maxDescriptorSetStorageBuffers of 500k or higher.
- maxDescriptorSetSampledImages of 250k or higher.
- maxDescriptorSetStorageImages of 250k or higher.
- 16 acceleration structures if RT is supported.
- VK_EXT_descriptor_indexing with all features true except shaderInputAttachmentArrayDynamicIndexing, descriptorBindingUniformBufferUpdateAfterBind and shaderInputAttachmentArrayNonUniformIndexing as Bindless.
  - on: shaderUniformTexelBufferArrayDynamicIndexing, shaderStorageTexelBufferArrayDynamicIndexing, shaderUniformBufferArrayNonUniformIndexing, shaderSampledImageArrayNonUniformIndexing, shaderStorageBufferArrayNonUniformIndexing, shaderStorageImageArrayNonUniformIndexing, shaderUniformTexelBufferArrayNonUniformIndexing, shaderStorageTexelBufferArrayNonUniformIndexing, descriptorBindingSampledImageUpdateAfterBind, descriptorBindingStorageImageUpdateAfterBind, descriptorBindingStorageBufferUpdateAfterBind, descriptorBindingUniformTexelBufferUpdateAfterBind, descriptorBindingStorageTexelBufferUpdateAfterBind, descriptorBindingUpdateUnusedWhilePending, descriptorBindingPartiallyBound, descriptorBindingVariableDescriptorCount, runtimeDescriptorArray
- maxDescriptorSetUpdateAfterBindInputAttachments 8
- maxDescriptorSetUpdateAfterBindSampledImages 1000000
- maxDescriptorSetUpdateAfterBindSamplers 996
- maxDescriptorSetUpdateAfterBindStorageBuffers 1000000
- maxDescriptorSetUpdateAfterBindStorageImages 1000000
- maxDescriptorSetUpdateAfterBindUniformBuffers 90
- maxPerStageDescriptorUpdateAfterBindInputAttachments 8
- maxPerStageDescriptorUpdateAfterBindSampledImages 1000000
- maxPerStageDescriptorUpdateAfterBindSamplers 996
- maxPerStageDescriptorUpdateAfterBindStorageBuffers 1000000
- maxPerStageDescriptorUpdateAfterBindStorageImages 1000000
- maxPerStageDescriptorUpdateAfterBindUniformBuffers 15
- maxPerStageUpdateAfterBindResources 1000000

Without bindless, it should be guaranteed that at least the following are available (any higher would indicate bindless):

- maxBoundDescriptorSets of 4 or higher.
- maxPerStageDescriptorSamplers of 16 or higher.
- maxPerStageDescriptorUniformBuffers of 12 or higher.
- maxPerStageDescriptorStorageBuffers of 8 or higher.
- maxPerStageDescriptorSampledImages of 16 or higher.
- maxPerStageDescriptorStorageImages of 4 or higher.
- maxPerStageResources of 44 or higher.
- maxDescriptorSetSamplers of 80 or higher.
- maxDescriptorSetUniformBuffers of 72 or higher.
- maxDescriptorSetStorageBuffers of 24 or higher.
- maxDescriptorSetSampledImages of 96 or higher.
- maxDescriptorSetStorageImages of 24 or higher.
- 16 acceleration structures if RT is supported.

##### Why 996 samplers

The sampler heap is 996 entries rather than a round 1024 because Metal caps the number of samplers
reachable per stage from an argument buffer at 996 on some GPUs; newer ones raise it to 500,000. A 1024
entry heap excluded every GPU with the cap from Bindless.

It also excluded them from running OxC3 at all, but that is a placement choice rather than a consequence:
maxSamplerAllocationCount is checked with the hard minimum spec limits, where a miss rejects the device,
even though the value itself is derived from the bindless sampler heap. The bindful path needs only the
baseline further down (16 per stage, 80 per set), and bindless can be disabled before device creation, so a
device that cannot host the heap could still run bindfully. Moving that one requireLimit into the Bindless
capability check would turn a rejection into a missing feature bit. That applies to a future native
Metal backend and to Vulkan through MoltenVK alike, since MoltenVK reports Metal's argument buffer
sampler cap as its sampler limit.

996 costs nothing elsewhere. OxC3 itself refuses any heap above 2048 samplers
(DescriptorHeapInfo validation in graphics/generic/descriptor_heap.c, matching D3D12's shader visible
sampler heap limit), and maxSamplers is a U16, so 996 is well inside what can actually be created.
The count reaches a real heap on both backends: the default bindless layout in device.c contributes it to
heapInfo.maxSamplers, which becomes NumDescriptors on D3D12 and a VkDescriptorPoolSize on Vulkan. Samplers are
also the one descriptor type with no packing consequence: EDescriptorTypeOffset_Sampler is 0 and samplers
live in their own heap, so unlike the texture and buffer counts this value shifts no other descriptor's
offset. ResourceId_mask is a shared 17 bit handle mask rather than a per array bound, so the array size
does not have to be a power of two.

Two values have to stay in sync: EDescriptorTypeCount_Sampler in src/graphics/generic/device.c and the
_samplers array in include/shader_compiler/shaders/resources.hlsli.

This covers the update after bind limits only. maxPerStageDescriptorSamplers and maxDescriptorSetSamplers
are separate Vulkan limits and are still required at 2048; whether MoltenVK reports those above 996 on
a GPU with the cap is unverified, and is one of the things a macOS runtime test would answer.

#### Multi draw indirect count

maxDrawIndirectCount of 1Gi or higher indicates support for multi draw indirect count, otherwise only regular MDI can be used if supported.

#### Geometry shader

Geometry shaders aren't always supported. They're only supported if there's hardware support and:

- maxGeometryInputComponents of >=64.
- maxGeometryOutputComponents of >=128.
- maxGeometryOutputVertices of >=256.
- maxGeometryShaderInvocations of >=32.
- maxGeometryTotalOutputComponents of >=1024.

#### Raytracing

Raytracing requires VK_KHR_acceleration_structure, but also requires either VK_KHR_ray_tracing_pipeline or VK_KHR_ray_query to be set.

OxC3 requests the highest Vulkan version up to 1.3 that the loader offers, and each device runs at the lower of that
and its own version, at least 1.1. That version decides the SPIR-V a device takes: 1.3 at Vulkan 1.1 (1.4 with
`VK_KHR_spirv_1_4` and `VK_KHR_shader_float_controls`, which such a device then always enables), up to 1.5 at 1.2 and
up to 1.6 at 1.3. Raytracing and mesh shaders need SPIR-V 1.4, and cooperative vectors and matrices and descriptor
heaps need 1.6, so a device that doesn't take that version doesn't get the feature. On a Vulkan 1.1 device, enabling
[`VK_KHR_acceleration_structure`](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_acceleration_structure.html)
also requires the
`VK_EXT_descriptor_indexing`, `VK_KHR_buffer_device_address` and `VK_KHR_deferred_host_operations` extension
names. The descriptor-indexing extension name therefore remains enabled when `Bindless` is disabled but
raytracing is retained; the optional descriptor-indexing feature bits remain gated by `Bindless`. Vulkan 1.2
provides the descriptor-indexing and buffer-device-address dependencies in core, so those extension names
are not a universal acceleration-structure requirement.

- Limits of:
- VK_KHR_acceleration_structure:
  - maxGeometryCount, maxInstanceCount >= U24_MAX (16777215).
  - maxPerStageDescriptorAccelerationStructures, maxPerStageDescriptorUpdateAfterBindAccelerationStructures, maxDescriptorSetAccelerationStructures, maxDescriptorSetUpdateAfterBindAccelerationStructures of >= 16.
  - maxPrimitiveCount of >= 16Mi - 1 (BLAS_MAX_PRIMITIVES), what lavapipe reports. One BLAS is limited to that many
    triangles or AABBs over all its geometries on every device and API, D3D12 included; a larger mesh is split into
    several BLASes, one TLAS instance each.
- VK_KHR_ray_tracing_pipeline:
  - maxRayDispatchInvocationCount >= 64 Mi. Below Vulkan's own 1 Gi minimum because lavapipe and a hardware driver report 64 Mi;
    one dispatchRays is limited to 64 Mi rays on every device and API, D3D12 included, so a dispatch that
    validates runs everywhere. 64 Mi is 8 rays a pixel at 4K.
  - maxRayHitAttributeSize >= 32.
  - maxRayRecursionDepth >= 1.
  - maxShaderGroupStride >= 4096.
  - shaderGroupHandleSize should be 32.
- shaderGroupBaseAlignment should be a power of two of at most 64; the alignment is a divisor
  requirement, so the shader binding table laid out at 64 satisfies any of them (ANV reports 16).
  - rayTraversalPrimitiveCulling and rayTracingPipelineTraceRaysIndirect should be enabled.
- VK_KHR_ray_tracing_position_fetch is claimed as RayTriPosition except on a Mesa hardware driver before Mesa 25.1
  and lavapipe before Mesa 25.2 (the version read from driverInfo): there a hit on any geometry but a BLAS's
  first fetched the first geometry's triangle.
- Compaction is a no-op on lavapipe before Mesa 24.3.4 (EVkGraphicsFeatures_NoCompactionQuery): resetting an
  acceleration structure query from a command buffer crashes it (Mesa issue 12289), so a compactable build records no
  query and is marked compacted. That lavapipe reports the full size as the compacted one, so nothing is lost.
- Raytracing is withheld as a whole on lavapipe from Mesa 25.1 up to 26.3 when its subgroup size isn't 8, which is
  whenever llvmpipe runs at 128 bit vectors: every arm64 device, and x86 without AVX. Those versions compile the radix
  sort of every acceleration structure build for a subgroup size of 8 regardless, and the build segfaults inside the
  driver.

#### Mesh shaders

Requires task shaders to be present.

- Limits of:
  - maxMeshOutputComponents of >= 127.
  - maxMeshOutputLayers of >= 8.
  - maxMeshOutputMemorySize of >= 32Ki.
  - maxMeshOutputPrimitives and maxMeshOutputVertices of >= 256.
  - maxMeshPayloadAndOutputMemorySize of >= 48128.
  - maxMeshPayloadAndSharedMemorySize, maxMeshSharedMemorySize of >= 28672.
  - maxMeshWorkGroupCount[i], maxTaskWorkGroupCount[i] of >= U16_MAX.
  - maxMeshWorkGroupInvocations, maxMeshWorkGroupSize[i], maxTaskWorkGroupInvocations, maxTaskWorkGroupSize[i] of >=128.
  - maxMeshWorkGroupTotalCount of >=4Mi.
  - maxTaskPayloadAndSharedMemorySize of >= 32Ki.
  - maxTaskPayloadSize of >= 16Ki.
  - maxTaskSharedMemorySize of >= 32Ki.
  - maxTaskWorkGroupTotalCount of >= 4 Mi.

The preference and hint properties are NOT required: prefersCompactPrimitiveOutput and the
maxPreferred*WorkGroupInvocations values are scheduling advice, and the meshOutputPer*Granularity
values only describe how coarsely output allocations round (ANV 8, NV 32); a device may report any
of them.

MeshShader does NOT guarantee the multiview interplay: a device may report maxMeshMultiviewViewCount of 1
with multiviewMeshShader disabled, so combining mesh shaders with multiview means checking those
properties yourself.

#### Atomics

- AtomicI64 means atomic operations of a 64-bit int on a buffer. Images are optional.
- AtomicF32 means atomic exchange/read and atomic float add operations on a buffer. Images are optional.
- AtomicF64 ^ except 64-bit.

#### Multiview

The following are required for multiview: maxMultiviewInstanceIndex >=134217727 and maxMultiviewViewCount >=4 as well as multiview=true.

#### VariableRateShading

Requires the pipelineFragmentShadingRate and attachmentFragmentShadingRate as well as the following properties:

- maxFragmentSize >= [2,2]
- maxFragmentSizeAspectRatio >= 2
- maxFragmentShadingRateCoverageSamples >= 16
- maxFragmentShadingRateRasterizationSamples >= 4
- on: fragmentShadingRateWithSampleMask

### Formats

A lossless format is defined as "supported" if it has the following flags in the format properties when using a tiled/non linear layout (check  "49.3. Required Format Support" of the Vulkan spec).

- VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT.
- VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT
- VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT
- VK_FORMAT_FEATURE_TRANSFER_DST_BIT
- VK_FORMAT_FEATURE_TRANSFER_SRC_BIT

The following lossless formats have to be supported for a valid OxC3 implementation:

- R8, R8s, R8u, R8i
- RG8, RG8s, RG8u, RG8i
- RGBA8, RGBA8s, RGBA8i, RGBA8u
- R16, R16s, R16u, R16i, R16f
- RG16, RG16s, RG16u, RG16i, RG16f
- RGBA16, RGBA16s, RGBA16u, RGBA16i, RGBA16f
- R32u, R32i, R32f
- RG32u, RG32i, RG32f
- RGBA32u, RGBA32i, RGBA32f
- BGRA8, BGR10A2

RGB9E5 (shared exponent HDR) is required for READING only: sampling and linear filtering it are available
on effectively every device OxC3 targets. Writing it is optional, see the data type list below.

Linear filtering is NOT implied by any of the above. Two families are commonly sampleable but not filterable,
and the hardware missing each is almost disjoint, splitting by vendor rather than by tier:

- 16 bit unorm/snorm (R16, RG16, RGBA16 and their snorm twins), gated by `EGraphicsDataTypes_LinearFilter16Norm`
- 32 bit float (R32f, RG32f, RGBA32f), gated by `EGraphicsDataTypes_LinearFilter32f`

Use `GraphicsDeviceInfo_supportsFormatLinearFilter` before attaching a linear sampler to one of these. A device
without the bit either fails validation or silently point samples, so this is not a case that reports itself.

The following are required with VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT only:

- RGB32u, RGB32i, RGB32f

The following depth stencil formats are required (meaning VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT and VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT are set):

- D16, D32

Only the following are not always supported properly by the Vulkan implementation (so certain devices might not support them and thus they won't support OxC3). OxC3 will still enforce them to be present. Minimum spec was enforced here and it seems like all targeted systems support them.

- R8s, RG8s, RGBA8s
- R16, R16s
- RG16, RG16s
- RGBA16, RGBA16s
- D32, D32S8, D24S8
- BGRA8 (write is optional, but is enforced by OxC3. The rest is required)

Lossy formats:

- The following always have to be supported (this is already forced by the Vulkan spec):
  - VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT
  - VK_FORMAT_FEATURE_BLIT_SRC_BIT
  - VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT
- All ASTC formats have to be supported if EGraphicsDataTypes_ASTC is on.
- All BCn formats have to be supported if EGraphicsDataTypes_BCn is on.

RGB9E5 writing is a single optional tier: `EGraphicsDataTypes_WriteRGB9E5` covers both storage image and
render target use, since a device that lacks one essentially always lacks the other. Reading is required and
so is never gated. Anything that PRODUCES the format rather than consuming it has to check this and carry a
fallback; `GraphicsDeviceInfo_supportsRenderTextureFormat` already returns false for it without the bit.

The following are optional: If they're not properly supported `GraphicsDeviceInfo_supportsFormat` or `GraphicsDeviceInfo_supportsDepthStencilFormat` will return false.

- All ASTC formats have to be supported if EGraphicsDataTypes_ASTC is on.
- All BCn formats have to be supported if EGraphicsDataTypes_BCn is on.

- RGB32u, RGB32i, RGB32f if they allow all other required bits (as mentioned at the start) besides VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT.
- S8, D24S8, D32S8.

`GraphicsDeviceInfo_supportsFormatVertexAttribute` returns whether or not a format is applicable as a vertex attribute. The following are explicitly prohibited:

- Any format that uses compression (ASTC or BCn).

If raytracing is enabled, the following formats will be enabled for BLAS building:

- RG32f, RGBA32f, RG16f, RGBA16f, RG16s, RGBA16s

## List of Direct3D12 requirements

- Direct3D12 Feature level 11_0.
  - This also means the adapter should support DXGI_ADAPTER_FLAG3_SUPPORT_MONITORED_FENCES.
- The following features:
  - Tiled resource tier 1 (Bindful) or 3 (Bindless).
  - waveSize of 4 to 128, WaveLaneCountMin and WaveLaneCountMax being waveSizeMin and waveSizeMax.
  - Logical blend operations.
  - OutputMergerLogicOp, TypedUAVLoadAdditionalFormats, HighestShaderModel of >= 6_5, WaveOps, Int64ShaderOps, EnhancedBarriersSupported, UnalignedBlockTexturesSupported.
  - All standard ETextureFormat types have to be supported. Meaning float/snorm/unorm textures can be sampled and all texture formats have typed uav read/write. Non standard types include RGB32f/RGB32u/RGB32i which only requires usage as vertex attribute. All BCn formats have to be supported. BGRA8 doesn't need to be writable.
- WDDM 2.7 and above.
- More than 512 MiB of CPU + GPU visible memory (At least 1GB total).
- GPU:
  - Nvidia Maxwell 2nd gen and above.
  - AMD GCN 5 and above.
  - Intel Arc Alchemist and above.
  - Intel Gen 9 and above.

#### Default features in DirectX

Since Vulkan is more fragmented, the features are more split up. However in DirectX, the features supported by default are the following:

- EGraphicsFeatures_SubgroupOperations, EGraphicsFeatures_SubgroupArithmetic, EGraphicsFeatures_SubgroupShuffle, EGraphicsFeatures_SubgroupQuad, EGraphicsFeatures_GeometryShader, EGraphicsFeatures_MultiDrawIndirectCount, EGraphicsFeatures_LUID, EGraphicsFeatures_LogicOp, EGraphicsFeatures_DualSrcBlend, EGraphicsFeatures_Wireframe and EGraphicsFeatures_Multiview are reported before capability exclusions. Debug markers have no public capability bit.
- EGraphicsFeatures_Raytracing, EGraphicsFeatures_RayPipeline, EGraphicsFeatures_RayQuery, EGraphicsFeatures_MeshShaders, EGraphicsFeatures_VariableRateShading are a part of Direct3D12 Ultimate (Turing, RDNA2, Arc and up).
- If EGraphicsFeatures_Raytracing is enabled, so is EGraphicsFeatures_RayPipeline. The other RT extensions are optional.
- EGraphicsFeatures_DirectRendering is most often available, only not on some mobile chips.
- EDeviceDataTypes_BCn, EGraphicsDataTypes_I64 are always set.
- MSAA8x and MSAA2x are supported by default (on top of already supported MSAA 1 and 4).

#### Extensions in DirectX and NVAPI

- Bindless is almost always supported (Resource binding tier 3), but if it's not then it's required to use resource binding tier 1 (11.1+ of 64 UAVs, 128 SRVs).
- Writeable MSAA textures as EGraphicsFeatures_WriteMSTexture.
- MeshShaderTier as EGraphicsFeatures_MeshShader.
- VariableShadingRateTier as EGraphicsFeatures_VariableRateShading.
- RaytracingTier>1_0 as EGraphicsFeatures_Raytracing + EGraphicsFeatures_RayPipeline
- RaytracingTier>1_1 as EGraphicsFeatures_Raytracing + EGraphicsFeatures_RayPipeline + EGraphicsFeatures_RayQuery.
- RaytracingTier>=1_2 (DXR 1.2) as EGraphicsFeatures_RayMicromapOpacity + EGraphicsFeatures_RayReorder (DXR accepts DXGI_FORMAT_R8_UINT OMM index buffers wherever it accepts micromaps, as Vulkan's KHR extension does). Additionally OPTIONS22.ShaderExecutionReorderingActuallyReorders as RayReorderActual (features2) - RayReorder only means the SER API is available (can be a no-op), RayReorderActual means the device really reorders. RayMicromapOpacityActual (features2) has no equivalent query on either API and is derived instead, see below.
- D3D12_CS_THREAD_GROUP_MAX_THREADS_PER_GROUP and D3D12_CS_TGSM_REGISTER_COUNT * 4 as the informational capabilities.nativeGroupThreads and nativeGroupSharedBytes, which D3D12 fixes for every device.
- Native16BitShaderOpsSupported as EGraphicsDataTypes_F16 and EGraphicsDataTypes_I16.
- DoublePrecisionFloatShaderOps as EGraphicsDataTypes_F64.
- EGraphicsDataTypes_D24S8 on everything except devices that allocate D32S8 internally, D32S8 is always available.
- For format RGB32(u/i) to be enabled, it has to support render target.
- For format RGB32f to be enabled, it has to support render target, blend, shader sample.
- D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE on every format of a family as EGraphicsDataTypes_LinearFilter16Norm (R16, RG16, RGBA16 and their snorm twins) and EGraphicsDataTypes_LinearFilter32f (R32f, RG32f, RGBA32f). SHADER_SAMPLE is D3D12's filter bit, since a format that can't be filtered can only be loaded. Feature level 11_0 mandates both families, so every supported device reports them, but they are queried like on Vulkan rather than assumed.
- If RGBA32f supports msaa 4x and 8x it will be exposed as EDxGraphicsFeatures_RGBX32fMSAA. However, it does also require RGB32f to also support it (if RGB32f textures are supported).
- AtomicInt64OnTypedResourceSupported, AtomicInt64OnGroupSharedSupported as EGraphicsDataTypes_AtomicI64.
- DerivativesInMeshAndAmplificationShadersSupported as MeshTaskTexDeriv.
- ShaderModel 6.6 support as ComputeDeriv.
- ShaderModel 6.6 support + resource binding tier 3 as DescriptorHeap (features2) - SM6.6 dynamic resources (ResourceDescriptorHeap/SamplerDescriptorHeap) on top of Bindless.
- Timestamps (features2) is always set: D3D12 supports timestamp queries on the direct and compute queues, and ID3D12CommandQueue::GetTimestampFrequency gives the ticks per second, inverted to the nanoseconds per tick stored in capabilities.timestampPeriod. There is no per-queue valid-bits concept, so results are full 64-bit and unmasked.
- NVAPI NvAPI_D3D12_GetRaytracingCaps cluster operations as RayClusterAS and partitioned TLAS as RayPartitionedTLAS (features2, mega geometry; NVAPI only until a vendor-neutral query exists). Either one also implies RayIndirectASBuild (features2): the mega geometry builds (BUILD_BLAS_FROM_CLAS cluster op, NvAPI_D3D12_BuildRaytracingPartitionedTlasIndirect) are GPU-driven by design, while classic BuildRaytracingAccelerationStructure(Ex) has no indirect variant on D3D12.
- ShaderModel 6.10 support as EGraphicsFeatures_CoopVec + CoopMat + CoopFP8 + CoopVecTraining + RayTriPosition (D3D12 has no separate caps query; SM6.10 is the proxy - the cooperative-vector TIER_1_0 Minimum Support Set already includes FP16/INT8/FP8; TIER_1_1 not yet a real query). These are gated on enabling D3D12ExperimentalShaderModels on both device factories at instance creation (best-effort: needs the preview Agility SDK + Windows Developer Mode; on failure they're simply not reported). Because they're preview, they're also flagged in GraphicsDeviceCapabilities.experimentalFeatures (a subset of `features` that isn't final); on Vulkan they're real extensions so experimentalFeatures stays empty.
- D3D12_FEATURE_ASYNC_COMMANDS Impl != NOT_SUPPORTED (Agility 1.722-preview; a runtime fallback counts as supported) as EDxGraphicsFeatures_BatchedAsyncCommandList.
- Predication (features2) is always set: SetPredication is core D3D12.
- PipelineExecutableInfo (features2) on AMD, when AGS initialized and the driver's shader analyzer could be opened.
- DRED page fault reporting (ID3D12DeviceRemovedExtendedDataSettings1 on both device factories) as DeviceFault (features2).
- WriteBufferImmediateSupportFlags with D3D12_COMMAND_LIST_SUPPORT_FLAG_DIRECT as WriteBufferImmediate (features2). Every command list is recorded for the direct queue today, so that is the only flag checked.
- D3D12_FEATURE_ARCHITECTURE1 CacheCoherentUMA as EDxGraphicsFeatures_CacheCoherentUMA, which switches upload heaps to WRITE_BACK (snooping is free there, and WRITE_COMBINE would make CPU reads disastrous for no gain).
- ExperimentTier1 and ExperimentTier2 (features2) are never set: D3D12 has no extension a driver could claim them through.
- IntegerDot4x8 (features2) is always set: the packed dot product is shader model 6.4, below the 6.5 a device needs here.
- ShaderClockSubgroup and ShaderClockDevice (features2) come from a vendor path. AMD, when AGS initialized: both, from `AGSDX12ExtensionsSupported::shaderClock` of a device made with `agsDriverExtensionsDX12_CreateDevice`, which then also has to destroy it. NVIDIA, when NVAPI initialized: the device scope, when `NvAPI_D3D12_IsNvShaderExtnOpCodeSupported` reports `NV_EXTN_OP_GET_SPECIAL`. Every root signature of such a device ends with a null root UAV at u0 of the AGS space (AMD) or of the space handed to NVAPI (NVIDIA). Other vendors never set them.

#### Direct3D12 specific extensions

There are specific extensions that are not relevant to other extensions, hence they've not been added to the standard extensions and have instead become API specific extensions.

- GPUUploadHeapSupported as ReBAR.
- DXGI_FEATURE_PRESENT_ALLOW_TEARING as AllowTearing, which is what makes the Immediate present mode available; without it a swapchain skips Immediate in its priority list, as it does Mailbox (which D3D12 never offers).
- D3D12_FEATURE_DATA_HARDWARE_COPY.Supported as HardwareCopyQueue.
- ShaderModel 6.6 support as WaveSize and PAQ.
- ShaderModel 6.8 support as WaveSizeMinMax.
- ShaderModel 6.6 to 6.10 as SM6_6 to SM6_10. Like every api's shading language versions (Vulkan's SPIR-V versions), they take the bits of `featuresExt` from `GRAPHICS_FEATURES_EXT_VERSIONS` (16) up, one per version in order, apart from the api's features below them, so a newer version takes the next bit and moves nothing.

## Derived capabilities

Most capability bits map onto something an API reports. These do not: no API exposes them, so OxC3 works them out from bits that are reported. `GraphicsDeviceInfo_deriveCapabilities` fills them in for every device the instance hands out, which is what lets `GraphicsInstance_getPreferredDevice` filter on them like on any other bit.

- **RayMicromapOpacityActual** (features2): whether opacity micromaps are worth building a real micromap object for, as opposed to being accepted by the API and emulated. D3D12 ships OMM wholesale with RAYTRACING_TIER_1_2, Vulkan's VkPhysicalDeviceOpacityMicromapFeaturesKHR is a single bool, and the subdivision level properties are no help either (a GPU without the units reports the spec maximum of 12/12, the same as hardware that has them). Derivation: on one vendor's GPUs the bit requires RayReorderActual, since the SER reordering hardware and the OMM engines shipped in the same generation; every other vendor is taken at its word. Deliberately not a device ID table, so an unknown future GPU that reports reordering is treated as capable rather than falling off the end of a lookup, and it needs no vendor SDK. It is a HEURISTIC: treat a set bit as "worth it", not as a guarantee, and note that special-index-only OMM costs nothing either way so it is always fine to use.
- **RaySoftware** (features2): ray traversal runs on the shader cores rather than dedicated units. Derivation: one vendor's GPUs with a ray pipeline but no ray query, the set that vendor ships on parts without RT cores (D3D12 draws the same line at raytracing tier 1.0). A HEURISTIC too: a driver too old to expose ray query reads as a false positive.

## Disabling capabilities

A device's capability bits live in `GraphicsDeviceCapabilities.flags`, a `GraphicsDeviceCapFlags` containing `features`, `features2`, `dataTypes` and API-dependent `featuresExt`. Pass an optional `disabledCaps` mask to `GraphicsInstance_getDeviceInfos` or `GraphicsInstance_getPreferredDevice`; set bits are removed before required-capability filtering. `NULL` means no explicit exclusions. A caller can also clear bits in a queried `GraphicsDeviceInfo` before passing it to `GraphicsDeviceRef_create`, which normalizes dependencies in its own copy and gives that copy to the backend. Changing an info does not change existing devices.

`GraphicsDeviceInfo_disableCapability` clears a bit by name and normalizes its dependencies. Names are case-sensitive enum names minus the prefix (`Raytracing`, `F16`, `PerformantPushDescriptor`), listed in the bit-indexed `EGraphicsFeatures_names`, `EGraphicsFeatures2_names`, `EGraphicsDataTypes_names`, `EVkGraphicsFeatures_names` and `EDxGraphicsFeatures_names` tables, and for the version bits of `featuresExt` in `EVkGraphicsFeatures_versionNames` and `EDxGraphicsFeatures_versionNames`. It returns true for recognized names, even if already disabled, and false without mutation for invalid inputs or unknown names. Experimental sets remain subsets of enabled features. `featuresExt` is API dependent, so only the running API's names resolve against it.

Derivation runs on the hardware report before any masks. Normalization then only removes capabilities: disabling `Raytracing` clears the entire ray family, disabling `Bindless` clears `DescriptorHeap`, and other prerequisite relationships are kept consistent. Disabling `RayQuery` cannot make hardware traversal look like software traversal, and explicitly disabled derived bits stay disabled. Features whose fallback is unavailable can still cause an operation to report unsupported; exclusions do not relax OxC3's minimum physical-device requirements.

Backend prerequisites remain consistent too. On Vulkan, removing `BufferDeviceAddress` clears raytracing and `DescriptorHeap`, removing `MemoryPriority` clears `PageableMemory`, and removing `SubgroupSizeControl` narrows the wave range to the preserved `waveSizeDefault`. Removing a SPIR-V version lowers the version ceiling the same way a shader model does on D3D12, and clears what is compiled to that version or a higher one: raytracing and mesh shaders with `Spirv1_4`, the cooperative types and `DescriptorHeap` with `Spirv1_6`. On D3D12, removing a shader model lowers the reported model ceiling and clears features requiring that model or a higher one. Removing `SubgroupOperations` clears its dependent operations and zeroes the wave range; removing `Timestamps` zeroes `timestampPeriod`. Normalization never restores a disabled bit.

`OXC3_DISABLE_CAPABILITIES` is a comma-separated list of those names added to every query's explicit mask: `OXC3_DISABLE_CAPABILITIES=PerformantPushDescriptor` runs the Vulkan push descriptor emulation on a desktop GPU. Spaces and tabs around names are trimmed and empty entries are ignored. A name that resolves to nothing is logged rather than silently dropped, since a typo would otherwise test the path it was meant to disable.

## List of Metal requirements

- Metal 3 (Apple7 tier). Argument buffers tier 2 (Bindless), otherwise no such requirement.
- Phone:
  - Apple iPhone 12 (A14, Apple7).
- Laptop:
  - Apple Macbook Pro 14 (M1 Pro, Apple7).

#### Default features in Metal

- EGraphicsFeatures_DirectRendering is never set.
- EGraphicsDataTypes_ASTC is always set.
- EGraphicsDataTypes_BCn can be set as well on OS X.
- EGraphicsDataTypes_AtomicF32, EGraphicsDataTypes_AtomicI64, EGraphicsDataTypes_F16, EGraphicsDataTypes_I64 are always set.

## TODO: List of WebGPU requirements

Since WebGPU is still expiremental, no limitations will be made to OxC3 to support it yet.

## Writes/reads to/from invalid ranges/unknown resources

Due to inconsistent behavior across APIs and vendors, this will be defined as undefined behavior. Please avoid this.
