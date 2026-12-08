# Graphics library (OxC3 id: 0x1C34)

The core pillars of the abstraction of this graphics library are the following:

- Support feature sets as close as possible to Vulkan, Direct3D12 and Metal3.
  - Limits from legacy graphics such as DirectX11 (and below), OpenGL, below Metal3, below Vulkan 1.1 and others like WebGL won't be considered for this spec. They'd add additional complexity for no gain.
- Simplify usage for these APIs, as they're too verbose.
  - But don't oversimplify them to the point of being useless.
  - This does mean features not deemed important enough might not be included in the main specification. Though a branch could maintain support if needed.
- Force modern minimum specs to avoid having to build too many diverging renderers to deal with limitations of old devices.
- Allow modern usage of these APIs such as raytracing and bindless.
- Support various systems such as Android, Apple, Windows and Linux (console should be kept in mind, though not officially supported).

## Ref counting

OxC3 graphics works in a similar way as DirectX's ref counting system; everything is ref counted. This allows you to just call `RefPtr_dec` on the RefPtr to ensure it's properly released. If the command list is still in flight, it will maintain this resource until it's out of flight. It also allows you to safely share resources between user libraries without worrying about resource deletion. When sharing a resource, you simply increment the refptr by using `RefPtr_inc` and when the library is done using it can decrement it again. This concept was added in OxC3 types, but widely used in the graphics library.

`RefPtr_inc` and `RefPtr_dec` are the only way to manage graphics object lifetimes; the underlying `X_free` functions are internal (they're only used as the ObjectFreeFunc of the object's RefPtrType) and aren't exposed in the public headers.

### Error handling

All fallible graphics functions follow the OxC3 `Bool` convention: they return `Bool s_uccess` and take a trailing `Error *e_rr` which is filled on failure (pass `NULL` to ignore the details). `gotoIfError3(clean, ...)` can be used to jump to cleanup on failure. Allocations are done with the `const Allocator*` the instance was created with; every object created from a device uses `GraphicsDevice_getAlloc`/`GraphicsDeviceRef_getAlloc` internally, so only instance creation takes an allocator explicitly.

### Obtaining the real object

RefPtr doesn't contain the object itself, but it does contain information about the type and length of the constructed type. RefPtr contains this object after the data of the RefPtr itself. RefPtr_data can be used to obtain the data pointed to by the RefPtr. This is generally also a macro from the specialized RefPtr (e.g. `GraphicsInstanceRef_ptr`). It also generally contains the extended object after the common object. For example GraphicsInstance has `GraphicsInstance_ext` which can get the API-specific data of the GraphicsInstance. This should only be used internally, as there is no public interface of this extended data that won't randomly change. Since the extended object starts right at the end of the common one, every common object is a multiple of 64 bytes (an extended object may hold a SpinLock) and every extended object a multiple of 16; both are static asserts.

In the case of multiple inheritance, the data pointed to can be linked however the creator of the object sees fit. For example: The first data could be a UnifiedTexture, then a UnifiedTextureImage * 3, then a UnifiedTextureImageExt * 3 and then a SwapchainExt.

## Graphics instance

### Summary

The graphics instance is the way you can query physical devices from D3D12, Vulkan or Metal3. First one has to be created as follows:

```c
GraphicsInstanceRef *instance = NULL;
const Allocator *alloc = Platform_instance->alloc;        //Or any allocator that outlives the instance

//Prepare the interface (queries which APIs are supported; guards against multiple inits)

gotoIfError3(clean, GraphicsInterface_create(e_rr));

//The RefPtrType must outlive the instance (and thus everything created through it)

RefPtrType instanceType = GraphicsInstance_makeType(EGraphicsApi_Count /* default api */, alloc);

const GraphicsApplicationInfo appInfo = (GraphicsApplicationInfo) {
	.name = CharString_createRefCStrConst("Rt core test"),
	.version = OXC3_MAKE_VERSION(0, 2, 0)
};

gotoIfError3(clean, GraphicsInstance_create(
	&appInfo,
	EGraphicsApi_Count,                //Default api for this platform (or e.g. EGraphicsApi_Vulkan)
	EGraphicsInstanceFlags_None,
	alloc,
	&instanceType,
	&instance,
	e_rr
));
```

Once this instance is acquired, it can be used to query devices and to detect what API the runtime supports.

On D3D12 the instance loads an Agility SDK core shipped next to the executable. The preview core in `D3D12/` is tried first: it is what brings SM6.10 (cooperative vectors and matrices, ray triangle position fetch), and it only loads with Windows Developer Mode on. Everywhere else the stable core in `D3D12_stable/` loads instead, which has every shader model up to SM6.9 (so shader execution reordering and opacity micromaps), and apiVersion reports its SDK version. A package that ships no preview core puts its stable core in `D3D12/`, which is then the only core tried. Setting the environment variable `OXC3_D3D12_STABLE_CORE=1` skips the preview, so a machine with Developer Mode on runs what every other machine runs; the graphics interface suite has a second run, `OxC3_graphics_interface_test_stable_core`, that does this on WARP. When no core loads, instance creation fails and a warning names the directory and HRESULT of the last core tried.

*Note: GraphicsInterface_create must be called before GraphicsInstance_makeType/GraphicsInstance_create; it initializes the interface (and with dynamic linking, discovers the graphics API dylibs in the app directory). GraphicsInterface_supportsApi and EGraphicsApi_resolve can be used to query what's available. For dynamic libraries it is important that GraphicsInterface_instance and Platform_instance are set to the final exe/dll's instance (GraphicsInterface_getTable handles this) to ensure the same exact settings and memory allocation is handled by the same instance. It also hands over the host's hash seed (`Platform.hashSeed`).*

### Properties

- application: The name and version of the application.
- api: Which api is ran by the runtime: Vulkan, Direct3D12, Metal3 or WebGPU.
- apiVersion: What version of the graphics api is being ran (e.g. Vulkan 1.2, DirectX SDK version, Metal 3, etc.).

### (Member) Functions

- ```c
  Bool getDeviceInfos(ListGraphicsDeviceInfo *infos, const GraphicsDeviceCapFlags *disabledCaps, Error *e_rr);
  ```

  - Queries all physical devices to detect if they're supported and what features they have.
  - disabledCaps; optional mask of capabilities to remove, including their dependent features. NULL means no explicit exclusions. See [Disabling capabilities](graphics_spec.md#disabling-capabilities).
  - OXC3_DISABLE_CAPABILITIES adds comma-separated capability names to the exclusions, for example `PerformantPushDescriptor` to force Vulkan push descriptor emulation. Names follow GraphicsDeviceInfo's disableCapability function.

- ```c
  Bool getPreferredDevice(
      const GraphicsDeviceCapabilities *requiredCapabilities,
      const GraphicsDeviceCapFlags *disabledCaps,
      U64 vendorMask,
      U64 deviceTypeMask,
      GraphicsDeviceInfo *deviceInfo,
      Error *e_rr
  );
  ```

  - Select the physical device that has all specified extensions and is a supported vendor and/or device type.
  - Applies the same disabledCaps and environment exclusions as getDeviceInfos before checking requiredCapabilities. A required capability that is also disabled cannot match.

- ```c
  U64 getValidationErrors();
  U64 getValidationWarnings();
  ```

  - How many validation errors and warnings the api's debug layers reported so far across every device of this instance (0 when validation is off). Performance and info messages aren't counted. Warnings also count every descriptor a debug device logs as leaked from its bindless table (see DescriptorLayout). The nightly Linux x64 validation job (lavapipe, `OXC3_TEST_VALIDATION=1`, Debug) hard fails on any of them; deliberate exceptions are suppressed explicitly at the source (the D3D12 info queue deny list, GPU assisted validation's settings adjustment notice on Vulkan) rather than subtracted here.

### Used functions and obtained

- Obtained through `Bool GraphicsInstance_create(const GraphicsApplicationInfo *info, EGraphicsApi api, EGraphicsInstanceFlags flags, const Allocator *alloc, const RefPtrType *type, GraphicsInstanceRef **inst, Error *e_rr);` see summary.
- Mostly used as `GraphicsInstanceRef` in `GraphicsDeviceRef_create` as well as GraphicsInstance's member functions.

## Graphics device info

### Summary

Graphics device info contains information about the underlying physical device. This is something that gets queried to figure out what hardware (or software) will be used to render and if they support the feature set that the application requires.

GraphicsInstance's getPreferredDevice can be used to query if there's any graphics device that supports the required feature set. For more complex setups such as multi GPU rendering, it is recommended to manually use `getDeviceInfos` to determine which GPUs (if any) support your use case(s). The devices that are needed can then be made into a GraphicsDevice manually.

```c
GraphicsDeviceInfo deviceInfo = (GraphicsDeviceInfo) { 0 };

gotoIfError3(clean, GraphicsInstance_getPreferredDevice(
  GraphicsInstanceRef_ptr(instance),		//See "Graphics instance"
  NULL,										//No required features or data types
  NULL,										//No explicit capability exclusions
  GraphicsInstance_vendorMaskAll,			//All vendors supported
  GraphicsInstance_deviceTypeAll,			//All device types supported
  &deviceInfo,
  e_rr
));
```

### Properties

- name; null-terminated UTF-8 string giving information about the device.
- driverInfo; might not be available (always available on D3D12, but sometimes available on Vk) or might give a UTF-8 string in arbitrary format that specifies info about the driver version. Generally this follows (x.y or x.y.z) but that is vendor specific (at least NV, AMD and INTC seem to agree on it on desktop).
- type; what type this device is (dedicated GPU, integrated GPU, simulated GPU, CPU or other (unrecognized)).
- vendor; what company designed the device (Nvidia (NV), AMD, ARM, Qualcomm (QCOM), Intel (INTC), Imagination Technologies (IMGT), Microsoft (MSFT) or unknown).
- id; number in the list of supported devices.
- luid; ID to identify this device primarily on Windows devices. This would allow sharing a resource between other APIs for interop (not supported yet). This is optional to support; check capabilities.flags.features & LUID.
- uuid; unique id to identify the device. In APIs that don't support this natively, the other identifier (luid) will be used here instead. For example Direct3D12 would use the luid here and clear the other U64.
- ext; extended physical device representation for the current API. Can be NULL if LUID is used to share this.
- capabilities; what data types, features and api dependent features are enabled. See capabilities section. This also includes dedicated and shared memory.

#### Capabilities

`GraphicsDeviceCapabilities.flags` is a `GraphicsDeviceCapFlags` containing `features`, `features2`, `dataTypes` and `featuresExt`. Limits, memory sizes and experimental subsets remain directly in `GraphicsDeviceCapabilities`.

- flags.features: DirectRendering, VariableRateShading, MultiDrawIndirectCount, MeshShader, GeometryShader, SubgroupArithmetic, SubgroupShuffle, Multiview, Raytracing, RayPipeline, RayQuery, RayMicromapOpacity, RayReorder, RayTriPosition, RayValidation, LUID, Wireframe, LogicOp, DualSrcBlend, Barycentrics, SwapchainCompute, ComputeDeriv, MeshTaskTexDeriv, WriteMSTexture, Bindless, SubgroupOperations, CoopVec, CoopMat, CoopFP8, CoopVecTraining, SubgroupQuad.

- experimentalFeatures and experimentalFeatures2: the subsets of `flags.features` and `flags.features2` that are experimental/preview on this device+build (not final; may change or be removed across SDK/driver updates). On D3D12 the SM6.10-gated features land here, the cooperative ones and RayTriPosition (enabled best-effort via the preview Agility SDK + D3D12ExperimentalShaderModels + Developer Mode; without Developer Mode the stable Agility core shipped beside it runs instead, and they aren't reported). SM6.9 is retail and in the stable core, so RayReorder, which needs it, is a regular capability. On Vulkan they're real extensions so these stay empty. Check them if you want to opt into preview features knowingly.
  - RayValidation: extra raytracing validation for NV cards; requires envar NV_ALLOW_RAYTRACING_VALIDATION=1 and reboot.
- flags.features2: RayReorderActual, DescriptorHeap, RayClusterAS, RayPartitionedTLAS, RayIndirectASBuild, RayMicromapOpacityActual, Timestamps, Predication, PipelineExecutableInfo, RaySoftware, DeviceFault, WriteBufferImmediate, ExperimentTier1, ExperimentTier2, IntegerDot4x8, ShaderClockSubgroup, ShaderClockDevice.
  - RayReorderActual: SER (RayReorder) means the shader-execution-reordering API is available (always valid to call, but may be a no-op); RayReorderActual means the device actually performs the reordering, so it's worth restructuring shaders around it.
  - RayMicromapOpacityActual: same shape one feature over. RayMicromapOpacity means the API accepts opacity micromaps; this bit means they're likely backed by dedicated hardware rather than emulated, so a real micromap object is worth building. Neither API reports it (D3D12 ships OMM wholesale with RAYTRACING_TIER_1_2, Vulkan's VkPhysicalDeviceOpacityMicromapFeaturesKHR is one bool, and a GPU without the units reports the same 12/12 subdivision maximum as hardware that has them), so OxC3 derives it: one vendor's GPUs need RayReorderActual since the reordering and OMM hardware shipped in the same generation, every other vendor is taken at its word. It is a heuristic, so treat it as "worth it" rather than as a guarantee; special-index-only OMM costs nothing either way.
  - DescriptorHeap: full bindless; shaders index the descriptor heap directly without a fixed descriptor layout. D3D12: SM6.6 dynamic resources (ResourceDescriptorHeap/SamplerDescriptorHeap) + resource binding tier 3; Vulkan: VK_EXT_descriptor_heap. Always implies Bindless on both APIs.
  - RayClusterAS + RayPartitionedTLAS: mega geometry (RTXMG), split the way Vulkan splits it: cluster acceleration structures (CLAS/cluster BLAS) and partitioned TLAS. Vulkan: VK_NV_cluster_acceleration_structure / VK_NV_partitioned_acceleration_structure; D3D12: NVAPI raytracing caps (cluster operations / partitioned TLAS).
  - Timestamps: the device can write GPU timestamps and reports a period to convert ticks to nanoseconds. Vulkan gates it on timestampComputeAndGraphics with a non-zero timestampValidBits on the submit queue; D3D12 has it on the graphics/compute queues at root-signature level, so it is effectively always present there. It drives the per-scope and manual timing commands (see the Timestamps feature below) and GraphicsDeviceRef_getTimings; the nanoseconds per tick lives in capabilities.timestampPeriod.
  - RayIndirectASBuild: GPU-driven acceleration structure builds. Vulkan: accelerationStructureIndirectBuild (vkCmdBuildAccelerationStructuresIndirectKHR for classic AS); D3D12: implied by either mega geometry bit, since those builds are indirect by design.
  - Predication: a scope can carry a predicate, a U64 in a device buffer read when the scope executes; zero skips its draws and dispatches while its barriers still run. D3D12: SetPredication (core); Vulkan: VK_EXT_conditional_rendering, which reads the low 32 bits, so write all 64. Without it a predicated scope simply runs.
  - PipelineExecutableInfo: the driver can return per-pipeline ISA disassembly and register statistics. Vulkan: VK_KHR_pipeline_executable_properties. Device and driver dependent, so not for goldens.
  - RaySoftware: ray traversal likely runs on the shader cores rather than dedicated units. A heuristic like RayMicromapOpacityActual, since neither API reports it; use it to pick between arms that are both correct (e.g. rasterized or traced primaries). D3D12 draws the line at raytracing tier 1.0.
  - DeviceFault: a lost device reports what it faulted on, addresses included (see Device loss). D3D12: DRED; Vulkan: VK_EXT_device_fault.
  - WriteBufferImmediate: the graphics queue can write a 32-bit value to a buffer address, ordered before or after the work around it (crash breadcrumbs). D3D12: WriteBufferImmediate on the direct queue; Vulkan: VK_AMD_buffer_marker.
  - IntegerDot4x8: packed 4 x 8 bit integer dot products with a 32-bit accumulate (`dot4add_i8packed`, `dot4add_u8packed`), declared with `[[oxc::extension("IntegerDot4x8")]]`; `GraphicsDeviceRef_checkShaderFeatures` refuses such a binary on a device without the bit. D3D12: every device; Vulkan: VK_KHR_shader_integer_dot_product's shaderIntegerDotProduct. A SPIR-V binary that declares it without using it isn't held to the bit, as reflection sees it unused; a DXIL binary, or one combined with DXIL, is.
  - ShaderClockSubgroup, ShaderClockDevice: the shader reads a clock at that scope. Vulkan: VK_KHR_shader_clock's shaderSubgroupClock and shaderDeviceClock, each its own bit. D3D12 on AMD: `agsDriverExtensionsDX12_CreateDevice` makes the device (plain creation stays the fallback) and its `shaderClock` support claims both bits; the shader reads `AmdExtD3DShaderIntrinsics_ShaderClock` (subgroup) and `ShaderRealtimeClock` (device), through a UAV every root signature of the device reserves as a null root descriptor at u0 of the AGS space. D3D12 on NVIDIA: only the device bit, when `NvAPI_D3D12_IsNvShaderExtnOpCodeSupported` reports the GET_SPECIAL opcode; the shader reads the global timer (high, low, high, so a carry of the low word can't tear the count), compute and graphics PSOs are created through `NvAPI_D3D12_Create*PipelineState` with the extension slot of their own space, and state objects get it from `NvAPI_D3D12_SetNvShaderExtnSlotSpace`, set on the device once at its creation (the device gives the claim up if that fails). NVIDIA PSOs made this way stay out of the pipeline library. `OXC3_NO_VENDOR_SHADER_EXTENSIONS` set leaves D3D12 unclaimed. A shader calls `oxc::ReadClockSubgroup()` or `oxc::ReadClockDevice()` from `extensions.hlsli` after declaring `[[oxc::extension("ShaderClockSubgroup")]]` or `"ShaderClockDevice"` (ESHExtension2); its binaries are SPIR-V for every vendor plus DXIL per vendor with a path, so a D3D12 device picks the one for its vendor and an entrypoint with none for it is refused by `GraphicsDeviceRef_checkShaderFeatures` (missing DXIL binary or incompatible vendor). It returns the low then the high word of a 64 bit count; the ticks have no defined rate and the two scopes share no base, so only the difference between two reads of one scope means anything. A device may carry only the low 32 bits, its high word staying zero while the count wraps every 2^32 ticks, so take that difference modulo 2^32. A SPIR-V binary that reads no clock isn't held to the scopes it declares; one that reads it is held to every scope it declares, since SPIR-V has one capability for both. The interface test runs per scope on every device that claims it (a busy loop per thread, and for the device scope a second dispatch that reads no earlier than the first one's end, both compared modulo 2^32), prints a skip with the reason otherwise, and with `OXC3_TEST_SHADER_OPS` set to the bitset of scopes (1 subgroup, 2 device) asserts that a Vulkan device claims exactly those.
  - ExperimentTier1, ExperimentTier2: experiment tiers the driver claims for itself, through the Vulkan device extensions VK_MESA_experiment_tier1 and VK_MESA_experiment_tier2 that a driver built for experiments may advertise. OxC3 enables the extension and reports the claim, nothing more: it gives the tiers no meaning and says nothing about what an experiment at one may use, which is between the driver and the application. A binary declares the tier it needs with `[[oxc::extension("ExperimentTier1")]]` (ESHExtension2), and `GraphicsDeviceRef_checkShaderFeatures` refuses it on a device whose driver doesn't claim that tier, an UnsafeExperimentExecution binary included, so first fit takes the entry's fallback there. D3D12 has no such extension, so a D3D12 device never claims one. The interface test prints what each device claims, and with `OXC3_TEST_EXPERIMENT_TIERS` set (a mask: 1 for the first tier, 2 for the second) asserts that it claims exactly that.
- flags.dataTypes: F64, I64, F16, I16, AtomicI64, AtomicF32, AtomicF64, ASTC, BCn, MSAA2x, MSAA8x, RGB32f, RGB32i, RGB32u, D24S8, S8, D32S8, LinearFilter16Norm, LinearFilter32f, WriteRGB9E5.
  - MSAA4 and MSAA1 (off) are supported by default.
- flags.featuresExt: API dependent features that aren't expected to be standardized in the same way.
  - Vulkan: PerfQuery, Maintenance4, BufferDeviceAddress, DriverProperties, MemoryBudget, PerformantPushDescriptor, NoCompactionQuery, AddressBindingReport, ExternalHostMemory, MemoryPriority, PageableMemory, SubgroupSizeControl, Spirv1_4, Spirv1_5, Spirv1_6.
    - PerformantPushDescriptor: VK_KHR_push_descriptor with at least `OXC3_MAX_PUSH_DESCRIPTORS` push descriptors, so a descriptor is pushed straight into the command buffer instead of bound from a set allocated to hold it. The threshold is what a layout may actually declare rather than the spec's 32 minimum (one descriptor per binding, since a push binding can't be an array), so a driver reporting a smaller but sufficient number still takes the native path. Named for the performance rather than the capability, because pushing descriptors always works; the flag only says the device does it natively. It lives here rather than in `features2` because Vulkan is the only API where that isn't a given; D3D12 has root descriptors and Metal has argument buffers. Without it OxC3 emulates both kinds. The device's own globals buffer gets one descriptor set per frame in flight, written once and bound unchanged afterwards, which works because that buffer is fixed for the whole frame. A caller's push descriptors (and the rotated copy's textures) change per work op, so each push instead takes a set of its own from that frame's descriptor pools, which are reset wholesale once the frame's fence proves the GPU done with them; the pools grow by appending another rather than failing. Unlike a real push, an emulated set is a live object the GPU reads from, which is what that per frame lifetime exists to guarantee. Backend finalization allocates the globals sets during device creation, after their buffers and layouts exist, and logs a one-time performance warning; allocation failure fails device creation. Android emulators are the usual case, since gfxstream drops the extension from the guest even where the host driver exposes it.
    - MemoryBudget: VK_EXT_memory_budget, so new blocks can respect the OS budget (see the device's Properties).
    - NoCompactionQuery: the driver can't be asked for a compacted size, so a BLAS built with AllowCompaction is marked compacted by its build, with no query and no copy.
    - AddressBindingReport: VK_EXT_device_address_binding_report, so a fault address can name an image too.
    - ExternalHostMemory: VK_EXT_external_memory_host; memory the process allocated can be imported as device memory.
    - MemoryPriority: VK_EXT_memory_priority; blocks carry a priority so the OS pages staging out before acceleration structures.
    - PageableMemory: VK_EXT_pageable_device_local_memory (needs MemoryPriority); device local memory pages out to host memory under pressure instead of failing, as a D3D12 heap does.
    - SubgroupSizeControl: VK_EXT_subgroup_size_control with compute among its stages, so a compute pipeline asks for the subgroup size its entry's `[WaveSize]` names and waveSizeMin to waveSizeMax is the device's whole range (see Wave size under Pipeline).
    - Spirv1_4, Spirv1_5, Spirv1_6: the SPIR-V versions the device accepts beyond 1.3, set together up to the highest. The device runs at the lower of its own Vulkan version and the instance's (up to 1.3): 1.4 at Vulkan 1.1 with VK_KHR_spirv_1_4 and VK_KHR_shader_float_controls, up to 1.5 at 1.2 and up to 1.6 at 1.3. A binary whose oiSH spirvVersion the device doesn't accept is refused, like a D3D12 shader model it doesn't have; raytracing and mesh shaders need 1.4, and cooperative vectors and matrices and descriptor heaps need 1.6.
  - Direct3D12: ReBAR (for checking if quick access path to GPU is available), HardwareCopyQueue (If the copy queue makes sense to use), BatchedAsyncCommandList (batched async command list submission, SM6.10 / Agility 1.720+), CacheCoherentUMA (UMA that snoops CPU caches; upload heaps then use WRITE_BACK instead of WRITE_COMBINE), AllowTearing (DXGI tearing support, needed for the Immediate present mode).
- maxBufferSize and maxAllocationSize: Device limit on how big a buffer or a single allocation may be.
- bufferViewAlignment: a byte address or structured buffer view on part of a buffer, in a table or pushed, starts at a multiple of this: a power of two from 4 to 256. D3D12 fixes it at 16 (D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT); Vulkan reports minStorageBufferOffsetAlignment, raised to 4. A start that is a multiple of 256 suits every device.
- waveSizeMin and waveSizeMax: the wave sizes, in lanes, a compute shader's `[WaveSize]` can name on this device: every power of two from one to the other. D3D12 reports WaveLaneCountMin and WaveLaneCountMax; Vulkan the subgroup size control range, or without SubgroupSizeControl its one subgroup size as both.
- waveSizeDefault: Vulkan's native subgroup size, retained so disabling SubgroupSizeControl narrows the queried range correctly. Zero on APIs without a fixed native size. Disabling SubgroupOperations clears waveSizeMin and waveSizeMax.
- nativeGroupThreads and nativeGroupSharedBytes: informational only. The most threads a compute group may have and the most groupshared bytes it may declare, as the device itself reports them: Vulkan's maxComputeWorkGroupInvocations and maxComputeSharedMemorySize, and on D3D12 the values it fixes for every device, D3D12_CS_THREAD_GROUP_MAX_THREADS_PER_GROUP (1024) and D3D12_CS_TGSM_REGISTER_COUNT registers of 4 bytes (32 KiB). OxC3 shaders stay within the portable limits (512 threads per group, 16 KiB groupshared; see graphics_spec.md) so every shader runs on every device, and nothing in OxC3 depends on these.

### Functions

- ```c
  Bool disableCapability(EGraphicsApi api, CharString name);
  ```

  - Removes a capability from this info, along with dependent capabilities and their experimental bits. Apply before GraphicsDeviceRef_create; existing devices are unaffected.
  - name; case-sensitive enum name without its prefix, for example `CharString_createRefCStrConst("F16")`. api determines which API-specific names are accepted.
  - Returns true for a recognized name, even if already disabled. Invalid input or an unknown name returns false without changing the info.

- ```
  print(EGraphicsApi api, Bool printCapabilities);
  ```

  - Prints all relevant information about the device. If printCapabilities is on it will also show extensions and supported data types. api can be acquired from instance.

- `supportsFormat(ETextureFormat format)`

  - Checks if the format is supported for use as a texture by the current device.

- `supportsRenderTextureFormat(ETextureFormat format)`

  - Checks if the format is supported for use as a render texture format by the current device.

- `supportsFormatVertexAttribute(ETextureFormat format)`

  - Checks if the format is supported for use as a vertex attribute.

- `supportsDepthStencilFormat(EDepthStencilFormat format)`

  - Checks if the depth stencil format is supported for use by the current device.

### Used functions and obtained

- Obtained through GraphicsInstance's getDeviceInfos and getPreferredDevice.
- Passed to `GraphicsDeviceRef_create` to turn the physical device into a logical device. It has to come from the same instance: on Vulkan its uuid looks up the version the device runs at, which enumeration stored, and a uuid the instance never enumerated is refused. The id is an enumeration index, so neither api finds the device by it.

## Graphics device

### Summary

The graphics device is the logical device that is used to create objects and execute commands to.

```c
GraphicsDeviceRef *device = NULL;
gotoIfError3(clean, GraphicsDeviceRef_create(
	instance,                       //See "Graphics instance"
	&deviceInfo,                    //See "Graphics device info"
	EGraphicsDeviceFlags_None,      //See "Device flags"
	EGraphicsBufferingMode_Default, //Frames in flight: Default, Double or Triple
	NULL,                           //Bindless DescriptorLayoutInfo; NULL is OxC3's default layout
	NULL,                           //No reserved descriptors
	&device,
	e_rr
));
```

The bindless layout is what the default descriptor table and pipeline layout are built from. Passing NULL uses OxC3's own layout, which is what the prebuilt shaders and the oiSH files OxC3 ships are compiled against. A caller that wants a different one can obtain the default through `GraphicsDevice_defaultBindlessLayout`, modify it and pass it in (it is freed with `DescriptorLayoutInfo_free`, the device copies whatever it gets). If a device doesn't support bindless then there is no default descriptor table or pipeline layout and every pipeline has to supply its own layout.

Whichever layout the device ends up with is the one every shader is held to. When a pipeline is created (or a binary is picked through `GraphicsDeviceRef_getFirstShaderEntry`), `GraphicsDeviceRef_checkShaderFeatures` walks the binary's reflected registers and refuses any bindless array that the device's layout doesn't have at the same space and binding, with an incompatible register type, or with fewer descriptors than the shader declares. A shader that wants bindless arrays on a device without a bindless layout is refused too. The offending register and what the layout has instead are logged, so an oiSH built against an older layout can be run again by recreating that layout and passing it to `GraphicsDeviceRef_create`. Only binaries the oiSH marks as needing bindless are checked; push constants, push descriptors and singular bound resources come from the pipeline layout the caller supplies and are left alone.

### Device flags

| EGraphicsDeviceFlags | Meaning |
| --- | --- |
| IsVerbose | Device creation is verbose. |
| IsDebug | Debug features: API/RT validation, debug markers and names. Turns Breadcrumbs on. |
| DisableDebug | Force disable debugging even on a debug build; NDEBUG is leading otherwise. |
| EnableDynamicSamplers | Adds the bindless `_samplers[]` array to the default layout. Opt in: on Vulkan it owns descriptor set 0 and both backends need a sampler heap; static samplers cover the ordinary case for free (see "Dynamic samplers are opt in"). |
| Breadcrumbs | Every scope records on the GPU when it began and ended, so a lost device can name its scopes (see "Breadcrumbs"). Two small writes per scope; on by default on a debug device. |
| AllowUnsafeExperimentExecution | Takes binaries marked `UnsafeExperimentExecution`, unvalidated and without feature checks, which no other device does (see "Unsafe experiment execution"). Creating the device logs a warning that says so. |
| AllowUnsafeExtensionExecution | Takes binaries marked `UnsafeExtensionExecution`, which use extensions OxC3 doesn't recognize and so can't check the device for; the ones it does recognize are still checked (see "Unsafe extension execution"). Creating the device logs a warning that says so. |

### Unsafe experiment execution

For experiments with instructions no API can report support for, such as a private extended instruction set in a patched driver. A binary is marked with `[[oxc::extension("UnsafeExperimentExecution")]]` and its author vouches for it instead of OxC3 checking it:

- **Compiling.** SPIR-V only, as there is no unvalidated path into DXIL, so the whole entry compiles no DXIL (as AtomicF32 does) and an experiment belongs in an entry of its own beside its fallback. The module is not validated, neither by DXC (`-Vd`) nor by OxC3's own SPIRV-Tools passes. A capability oiSH has no extension for still fails the compile; an experiment that needs one is marked `UnsafeExtensionExecution` as well (see "Unsafe extension execution"). An unknown instruction has to come in through a `NonSemantic.` extended instruction set (`[[vk::ext_instruction(id, "NonSemantic.Name")]]`), the only kind SPIRV-Tools reads without a grammar; it then takes every operand as an id, so constants go in as values rather than `[[vk::ext_literal]]`, and the instruction's result may be used, which the validator would refuse. Such a binary keeps its NonSemantic instructions, which every other binary has stripped in a release compile; any strip of them run later deletes the experiment's own instructions and leaves their results undefined. SPIRV-Tools also skips dead code elimination and its local variable passes on any module importing a NonSemantic set other than its own debug info, since it cannot optimize around one it doesn't know, so HLSL that leans on legalization, such as resources inside structs, can come out unlegalized: keep an experiment's kernel plain, or register the set in the SPIRV-Tools inside DXC.
- **Running.** `GraphicsDeviceRef_checkShaderFeatures` refuses such a binary by name on a device created without `EGraphicsDeviceFlags_AllowUnsafeExperimentExecution`, so it is never an entry's first fit there. On a device with the flag it skips the features, features2 and dataTypes checks for it, so it also runs where an extension it declares is unsupported; everything else stays checked: an experiment tier (see "Gating"), the SPIR-V version the device accepts, the wave size, the bindless layout, the vendor mask and a blob for the api.
- **Gating.** No API reports what such a binary needs, so whether a device can run it is the caller's to know. Besides the SPIR-V version and wave size every binary is held to, the one thing it is still checked for is an experiment tier it declares (`[[oxc::extension("UnsafeExperimentExecution", "ExperimentTier1")]]`): a device whose driver doesn't claim the tier refuses it, so it runs only where the driver says its experiment does, and first fit takes the entry's fallback elsewhere. The device logs a warning naming itself when it is created with the flag. API validation runs the same SPIR-V validator over every module, so an experiment with an instruction it doesn't know runs without validation layers.

### Unsafe extension execution

For a binary that uses an extension OxC3 doesn't recognize yet, such as a vendor extension newer than oiSH, without waiting for oiSH to name it. A binary is marked with `[[oxc::extension("UnsafeExtensionExecution")]]`, independently of `UnsafeExperimentExecution`, and a binary may carry both:

- **Compiling.** Both backends. DXC gets no `-fspv-extension` allow list, so it emits any SPIR-V extension it knows, and a SPIR-V capability or a DXIL requirement flag oiSH has no extension for passes and maps to nothing instead of failing the compile. Everything OxC3 does recognize is reflected as for any binary, and the module is validated as usual.
- **Running.** `GraphicsDeviceRef_checkShaderFeatures` refuses such a binary by name on a device created without `EGraphicsDeviceFlags_AllowUnsafeExtensionExecution`, so it is never an entry's first fit there. On a device with the flag the extensions OxC3 recognized are checked as for any binary; the ones it didn't were never reflected, so whether the device has them is the caller's to know. Creating the device with the flag logs a warning that says so.

### Properties

- instance; owning instance.
- info; physical device.
- submitId; counter of how many times submit was called (can be used as frame id).
- lastSubmit, firstSubmit; used to track when a submit was called.
- pendingResources, resourcesInFlight; used to track if resources are dirty, in flight (in use on the GPU) and if they need updates in the next submit. resourcesInFlight is a `HashSetRefPtr` per frame.
- allocator; used to allocate memory.
- lock; used to ensure flushes aren't done while a commit is busy for example.
- staging, stagingAllocations; staging allocations are used if the resources that are being updated are already in flight, if the resource is a tiled texture (non linear texture) or if the device doesn't support ReBAR/shared memory (and so the GPU memory isn't accessible).
- frameData; current frame data for this frame.
- currentLocks; which resources are currently locked while submitCommands is active.
- flushThreshold, flushThresholdPrimitives; how much copy data and how many BLAS primitives one submit may record before submitCommands splits it in multiple submits (a flush). The reason it does this is because too much data can result in the operation taking too long and the GPU will cause a device lost error. Another reason is because these copies might make temporary staging resources which take up VRAM. Surpassing too many copies at once can result in out of memory errors or the device paging the memory to disk (resulting in too slow operations, which might cause a device lost). flushThreshold can be set to control when this happens; though it is set to a default value of < 4 GIBI (20% of cpuHeapSize when on shared memory otherwise 20% of gpuHeapSize + 10% of cpuHeapSize < 33% gpuHeapSize). For example on a system with a 24GiB GPU and 128GiB of RAM (64 shared) the formula turns into 24GiB / 5 + 64GiB / 10 = 4.8 + 6.4 = 11.2GiB < 8GiB (24GiB/3) < 4 GiB (so limited to 4GiB). For more normal systems it is expected that flushThreshold is <4GiB.
  - pendingBytes, pendingPrimitives; the work queued for the next submit, in the units of the thresholds. pendingBytes counts every byte queued for upload (a buffer or texture creation, a markDirty, a host visible buffer's direct write), overlapping ranges once. pendingPrimitives counts the primitives of every BLAS that a command list no submit has taken holds a recorded build of, while that build has work (the structure is unbuilt or can update), once however many recordings hold it. A submit takes the work, so both are 0 after one. A list keeps the BLASes it recorded alive until it is cleared or freed. `GraphicsDeviceRef_submitBudget` reads them.
  - A flush (the work a submit records, recordedBytes or recordedPrimitives, reaching flushThreshold / flushThresholdPrimitives) waits for the work recorded so far but does not complete the submit it splits: completedSubmitId only counts submits that finished entirely, so for example a compaction size from a build in that submit is only available from a later submit. The split submit keeps its resources in flight until its own fence signals; only internal temporary staging buffers are released early. The recorded counters, which the device lock covers, restart from zero after each flush and each submit. A flush is a backstop for a caller that queues more than one submit should hold: it logs the SubmitFlushed performance message through `GraphicsDevice_logThrottled`, at most once a second and carrying how many flushes happened since the previous line, so a caller that submits by the budget logs nothing.
  - A resource larger than half the allocator's block size gets a memory block (D3D12 heap or Vulkan VkDeviceMemory) of its own, released as soon as the resource is. The resource is placed at its own reported alignment (tight alignment included); on D3D12 the heap's size is rounded to the heap's alignment, which is the only part that is a D3D12 constant (a heap may only be 64 KiB aligned, or 4 MiB when the resource needs more than 64 KiB), and on Vulkan the block is the memory requirement's size. Smaller resources share standard blocks: the full block size is 64, 128 or 256 MiB depending on the heap's size, and the first three blocks of a kind are 1/8, 1/4 and 1/2 of it (grown if the request needs more).
  - Shared blocks hold any alignment up to the heap's own. On D3D12 render targets, depth stencils and swapchain images keep blocks of their own, since on some drivers a buffer placed in memory one of them used earlier gave wrong results (and the other way around), even after that resource was released and its frame had completed. Small sampled textures ask for 4 KiB placement where tight alignment isn't available. On Vulkan a resource the driver says requires or prefers a dedicated allocation gets one, and the driver is told which resource it is for (`VkMemoryDedicatedAllocateInfo`); readback memory prefers HOST_CACHED, since CPU reads from write combined memory are many times slower.
  - New blocks respect the OS budget (`VK_EXT_memory_budget` or DXGI's `QueryVideoMemoryInfo`) and the device's total memory: a shared block that would go past either is halved down to what the request needs, a device local one on Vulkan that is still over the budget is then placed in host memory instead (unless `GraphicsDeviceRef_forbidOverBudgetFallback` turned that off), and what still goes over logs the OverBudget performance message once. A request that doesn't fit in the device's total memory by itself fails.
  - Blocks carry a residency priority (D3D12 `SetResidencyPriority`, Vulkan `VK_EXT_memory_priority`), so under memory pressure the OS pages out CPU side staging first and dedicated acceleration structures, render targets and depth stencils last. A shared block stays normal, since it holds whatever lands in it. With `VK_EXT_pageable_device_local_memory` Vulkan's device local memory is pageable like a D3D12 heap.
  - New device memory is committed when the resource that needed it is created, on both APIs. D3D12 does so in heap creation; Vulkan commits memory on the first submit that references it, so a buffer whose creation allocated new device local memory (ReBAR included: mapping doesn't commit it) gets a 4 byte fill submitted and waited on right there (the device lock is held for the submit only). Without it a 1.1 GB allocation cost its first frame 340 ms on a desktop GPU. Images aren't filled yet, so a new allocation made for an image still commits in its first frame on Vulkan.

### Functions

- ```c
  Bool submitCommands(
  	const ListCommandListRef *commandLists,
  	const ListSwapchainRef *swapchains,
  	F32 deltaTime,		//< 0 = auto calculate time and deltaTime
  	F32 time,
  	Error *e_rr
  );
  ```

  - Submits commands to the device and readies the swapchains to present if available. If the device doesn't have any swapchains, it can be used to just submit commands. This is useful for multi GPU rendering as well. A submit needs command lists, swapchains or a pending transfer: an upload (a resource marked dirty or created with data) or a download (pullRegion). Whatever else it carries, a submit records the pending transfers, so flushing them needs no empty command list; with none of the three it is refused with InvalidOperation. If deltaTime is set to -1 it will automatically calculate deltaTime itself, but some applications might want to bypass this by manually passing deltaTime and time (for example when rendering a movie or a photo). The time argument is also ignored if deltaTime is -1 and will be calculated automatically.

- There's a limit of 16 swapchains per device.

  - Runtime data is accessible from a CBuffer to all shaders and can be used for simple data such as resource handles. This buffer has a limit of 368 bytes.

- ```c
  Bool wait(Error *e_rr);
  ```

  - Waits for all currently queued commands on the device.

- ```c
  GraphicsSubmitBudget GraphicsDeviceRef_submitBudget(GraphicsDeviceRef *deviceRef);
  ```

  - How much is queued for the next submit against how much one submit records before the device splits it: `pendingBytes` and `pendingPrimitives` as counted by the device (see Properties), with `thresholdBytes` and `thresholdPrimitives` the current flushThreshold and flushThresholdPrimitives. All 0 for a null device. A submit splits when what it records reaches a threshold, so a caller that submits while pending plus its next piece of work stays below the threshold has no split, and a caller that ignores the budget still works, through the flush. The budget counts what was queued, not what a backend records: D3D12 pads each row of a texture upload to 256 bytes and each region to 512, so a texture with narrow rows can still split a submit while the budget shows room, and a host visible buffer's direct write counts although nothing is recorded for it. C++: `Device::submitBudget()`.

```c
const GraphicsSubmitBudget budget = GraphicsDeviceRef_submitBudget(deviceRef);

if(budget.pendingBytes + nextUploadBytes >= budget.thresholdBytes)
	gotoIfError3(clean, GraphicsDeviceRef_submitCommands(deviceRef, commandLists, NULL, -1, 0, e_rr));
```

- ```c
  Bool GraphicsDevice_logOnce(GraphicsDevice *device, EGraphicsDeviceMessage message);
  ```

  - One time runtime hints: returns true exactly once per device per message (an atomic test and set on GraphicsDevice::runtimeMessages), so the caller logs on true and stays silent forever after, preventing a per call hint from spamming. Current messages: OmmLikelyEmulated (a BLAS links a real opacity micromap on a device without RayMicromapOpacityActual, where the free special indices usually serve better), RootSignature13Dwords (a pipeline layout exceeds the 13 root signature DWORDs D3D12 drivers keep in fast memory), TooManyMemoryBlocks (a dedicated allocation fell back to shared because the device already holds >= 2000 blocks) and OverBudget (a memory block went past the OS budget: shrunk, placed in host memory, or allocated over it). SubmitFlushed and PullStreamFailed report load, not a fact about the device, so they go through `GraphicsDevice_logThrottled`: at most once per interval, carrying how many happened since the previous line.

- ```c
  Bool createSwapchain(
  	SwapchainInfo info,
  	Bool allowComputeExt,
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	SwapchainRef **swapchain,
  	Error *e_rr
  );
  ```

  - Be aware that allowWrite doesn't work for all APIs and all devices. Compute to the swapchain is optional.

  - `info.window` may be **virtual**, which is what lets one renderer drive a window and a machine with GPUs and no display without branching. Such a swapchain has no surface to acquire from and nothing to present to, so the device allocates the images itself (a ring, exactly as a presented one has, so frames in flight don't overwrite each other) and the frame ends in memory. Everything above the backend is unchanged: it is created, rendered into and submitted through the same calls, and `TextureRef_pullRegion` reads the finished frame back, which is what an encoder or an image sequence consumes. The window's `cpuVisibleBuffer` and `Window_storeCPUBufferToDisk` are the other half of that path.

    Only the acquire and the present differ, and only inside the backend: the next image is the next one in the ring, no semaphore is waited on, nothing is transitioned to a present layout, and a frame whose swapchains are all virtual presents nothing and signals nothing. Both backends implement it. Vulkan binds the N images at stride offsets into one allocation; D3D12 makes them N `CreatePlacedResource2` at the same offsets, which is what placed resources are for, and skips the committed-resource path a large render target would otherwise take since a committed resource owns its whole heap and can only ever back one image.

- ```c
  Bool createCommandList(
  	U64 commandListLen,
  	U64 estimatedCommandCount,
  	U64 estimatedResources,
  	Bool allowResize,
  	CommandListRef **commandList,
  	Error *e_rr
  );
  ```

- ```c
  Bool createPipelineCompute(
  	const SHFile *shaderBinary,
  	const CharString *name,			//Temporary name for debugging
  	U32 entryId,					//Identifier from getFirstShaderEntry
  	const CharString *entryName,	//Optional: SPIRV entrypoint to use
  	EPipelineFlags flags,
  	PipelineLayoutRef *layout,		//NULL = default bindless pipeline layout
  	PipelineRef **pipeline,
  	Error *e_rr
  );
  ```

- ```c
  Bool createPipelineGraphics(
  	const ListSHFile *shaderBinary,
  	ListPipelineStage *stages,		//Will be moved
  	const PipelineGraphicsInfo *info,
  	const CharString *name,			//Temporary name for debugging
  	EPipelineFlags flags,
  	PipelineLayoutRef *layout,		//NULL = default bindless pipeline layout
  	PipelineRef **pipelines,
  	Error *e_rr
  );
  ```

- ```C
  Bool createBuffer(
  	EDeviceBufferUsage usage,
  	EGraphicsResourceFlag resourceFlags,
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	const CharString *name,
  	U64 len,
  	DeviceBufferRef **buf,
  	Error *e_rr
  );
  ```

- ```c
    Bool createBufferData(
    	EDeviceBufferUsage usage,
    	EGraphicsResourceFlag resourceFlags,
    	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
    	const CharString *name,
    	Buffer *dat,			//Can move data to device buffer (doesn't always)
    	DeviceBufferRef **buf,
    	Error *e_rr
    );
    ```

- ```c
  Bool createSampler(
  	SamplerInfo info,
  	Bool disallowBindlessDescriptor,				//Won't allocate into a bindless table
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	const CharString *name,
  	SamplerRef **sampler,
  	Error *e_rr
  );
  ```

- ```c
  Bool createRenderTexture(
  	ETextureType type,
  	U16 width,
  	U16 height,
  	U16 length,
  	ETextureFormatId format,
  	EGraphicsResourceFlag flag,
  	EMSAASamples msaa,
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	const CharString *name,
  	RenderTextureRef **renderTexture,
  	Error *e_rr
  );
  ```

- ```c
  Bool createDepthStencil(
  	U16 width,
  	U16 height,
  	EDepthStencilFormat format,
  	Bool allowShaderRead,
  	EMSAASamples msaa,
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	const CharString *name,
  	DepthStencilRef **depthStencil,
  	Error *e_rr
  );
  ```

- ```c
  //Triangle geometry travels as a struct holding a LIST of geometries, so optional features become fields, not
  //entry points. A shader reads the geometries back as GeometryIndex(), in list order.
  //The list is REFERENCED (it only has to outlive the create call, which copies what it needs).
  typedef struct BLASCreateInfo {
  	ERTASBuildFlags buildFlags;
  	U32 padding;
  	ListBLASGeometry geometries;
  	DeviceBufferRef *scratchBuffer;   //Optional caller provided build scratch, NULL allocates one per BLAS
  } BLASCreateInfo;

  //Build a geometry with these rather than by hand: required parameters stay positional (a forgotten one is a
  //compile error) and the optional fields (flags, OMM) are left zeroed. Set BLASGeometry::flags
  //(EBLASGeometryFlag) on the result for AvoidDuplicateAnyHit / DisableAnyHit.
  BLASGeometry BLASGeometry_indexed(
  	ETextureFormatId positionFormat,
  	U16 positionOffset,
  	U16 positionBufferStride,
  	DeviceData positionBuffer,
  	ETextureFormatId indexFormat,
  	DeviceData indexBuffer
  );

  BLASGeometry BLASGeometry_unindexed(
  	ETextureFormatId positionFormat,
  	U16 positionOffset,
  	U16 positionBufferStride,
  	DeviceData positionBuffer
  );

  //Opacity micromaps (Ext): per triangle index buffer, see "Opacity micromaps (Ext)"
  BLASGeometry BLASGeometry_indexedWithOmmIndicesExt(
  	/* indexed arguments, */
  	ETextureFormatId ommIndexFormat,
  	DeviceData ommIndexBuffer
  );

  BLASGeometry BLASGeometry_indexedWithOmmExt(
  	/* indexed arguments, */
  	ETextureFormatId ommIndexFormat,
  	DeviceData ommIndexBuffer,
  	OpacityMicromapRef *ommMicromap
  );

  //One geometry (a BLAS holding a single mesh), or several (a mesh's material runs sharing one BLAS)
  BLASCreateInfo BLASCreateInfo_single(
  	ERTASBuildFlags buildFlags,
  	const BLASGeometry *geometry
  );

  BLASCreateInfo BLASCreateInfo_geometries(
  	ERTASBuildFlags buildFlags,
  	ListBLASGeometry geometries
  );

  Bool createBLASExt(
  	const BLASCreateInfo *info,
  	const CharString *name,
  	BLASRef **blas,
  	Error *e_rr
  );
  ```

- ```c
  //Record the compacting copy of a built BLAS, typically 30 to 50% smaller and denser to traverse. Every
  //rule below is checked at record time, so a rejection reaches the caller here and not inside a submit.
  //
  //Record it in a LATER submit than the build: the size it needs is what that build produced, and asking too
  //early errors rather than blocking, so never submitting the build cannot become a hang. It ALLOCATES, and
  //the structure being replaced lives until the submit holding the copy completes, so peak spans both.
  //Records nothing, reporting success, when the structure was built without ERTASBuildFlags_AllowCompaction,
  //is already compacted, or the driver reported no saving.
  //
  //Compaction MOVES the structure. Every live TLAS that resolved its address is marked, and the submit after
  //the copy is refused while any mark stands, so forgetting to update one is an error and not a wrong frame
  //(a stale TLAS traces released memory, which reads as missing geometry and a FASTER frame). Only TLASes
  //that reference it are touched. TWO CASES ARE THE CALLER'S:
  //
  //1. The mark clears when the TLAS update is RECORDED, not when it executes, since the submit carrying the
  //   fix would otherwise refuse itself. Record that update into a list you actually submit.
  //2. A TLAS built with ETLASFlag_UseDeviceMemory owns its instance buffer on the GPU, so its addresses
  //   cannot be re-resolved here and it is neither marked nor refilled. Rewrite them yourself.
  Bool CommandListRef_compactBLASExt(CommandListRef *commandList, BLASRef *blas, Error *e_rr);
  ```

  The mark is satisfied by any command list in the submit that updates the TLAS, regardless of when that
  list was recorded, so a list recorded once and submitted many times keeps working. It is cleared when the
  addresses are actually re-resolved, so recording an update into a list that is never submitted does not
  clear it.

  **One hazard stays with the caller**, because it cannot be closed from inside the API: a TLAS built with
  `ETLASFlag_UseDeviceMemory` owns its instance buffer on the GPU. Its BLAS addresses are written by the
  caller, so they cannot be re-resolved here, and whether it even references the structure being compacted
  cannot be read from the CPU. Such a TLAS is neither marked nor refilled. Rewrite its instance addresses
  yourself after compacting anything it holds.

- ```c
  Bool createBLASProceduralExt(
  	ERTASBuildFlags buildFlags,
  	EBLASGeometryFlag geometryFlags,
  	U32 aabbStride,						//Alignment: 8
  	U32 aabbOffset,						//Offset into the aabb array
  	DeviceData buffer,					//Required
  	const CharString *name,
  	BLASRef **blas,
  	Error *e_rr
  );
  ```

- ```c
  Bool createTLASExt(
  	ERTASBuildFlags buildFlags,
  	const ListTLASInstance *instances,
  	Bool disallowBindlessDescriptor,				//Won't allocate into a bindless table
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	const CharString *name,
  	TLASRef **tlas,
  	Error *e_rr
  );
  ```

- ```c
  //Refits a CPU built TLAS in place; see Refitting
  Bool TLASRef_setInstancesExt(TLASRef *tlas, const ListTLASInstance *instances, Error *e_rr);
  ```

- ```c
  Bool createTLASDeviceExt(
  	ERTASBuildFlags buildFlags,
  	const DeviceData *instancesDevice,	//Instances on the GPU, should be sized correctly
  	Bool disallowBindlessDescriptor,				//Won't allocate into a bindless table
  	DescriptorTableRef *bindlessDescriptorTable,	//NULL = device's default bindless table
  	const CharString *name,
  	TLASRef **tlas,
  	Error *e_rr
  );
  ```

- `U64 GraphicsDeviceRef_getMemoryBudget(dev, Bool isDeviceLocal)` returns the bytes in use. On a dGPU isDeviceLocal is VRAM and !isDeviceLocal the shared memory; an iGPU/CPU device reports 0 for device local. Returns U64_MAX on error (e.g. NULL) instead of Bool + e_rr.
- `U64 GraphicsDeviceRef_getMemoryLimit(dev, Bool isDeviceLocal)` returns the OS budget in bytes, the memory the process may use and getMemoryBudget's usage counts against: of video memory with isDeviceLocal, of shared memory without, and 0 for device local on an iGPU/CPU device. Returns U64_MAX on error (e.g. NULL) and where the api reports no budget. D3D12: `DXGI_QUERY_VIDEO_MEMORY_INFO::Budget`; Vulkan: the heap's budget from VK_EXT_memory_budget, else the DXGI adapter's on Windows. The budget changes with what other processes use.
- `Bool GraphicsDeviceRef_forbidOverBudgetFallback(dev, Bool forbid, Error *e_rr)` turns the allocator's over budget fallbacks off for later allocations, counted per device (true takes one, false gives one back; none by default). Vulkan: no host memory fallback for device local blocks. D3D12: new heaps and dedicated resources are created not resident and made resident with `DENY_OVERBUDGET`, so one past the budget fails with `Error_outOfMemory` instead of evicting. Memory already allocated is not protected. A non device: `Error_nullPointer`. `budgetOverride` is for tests.
- `GraphicsDeviceRef_getMemoryStats(dev, alloc, &json, e_rr)` writes the allocator's state as JSON for finding where memory goes. The top level object has `usage` (`deviceLocal` and `shared` from getMemoryBudget, `blocks` and `used` bytes over the active blocks, `resources` for the bytes attributed to resources, and `outsideBlocks` for descriptor heaps and pipelines, which the allocator doesn't hold), `summary` (an array of `category`, `count` and `bytes`, descriptor heaps and pipelines included; `pipeline` is code size the driver reported (a D3D12 PSO's cached blob, which some drivers keep to a small fixed size rather than the code, or what a Vulkan pipeline added to its pipeline cache) and `pipelineEstimate` is the IR size (DXIL or SPIR-V) where the driver doesn't say: a D3D12 ray tracing state object always, since D3D12 has no way to get its compiled form, and a Vulkan pipeline whose driver keeps nothing in a pipeline cache), `blocks` (per active block: `id`, `size`, `used`, `allocations`, `freeRanges` as a count, `largestFree`, `dedicated`, `typeExt`, `allocationTypeExt`) and `resources` (per registered buffer and texture: `name`, `category`, `bytes`, `size`, `block` (-1 if not in a block) and `offset`). `json` has to be empty; the caller frees it.
- `GraphicsDeviceRef_getPipelineCache(dev, alloc, &data, e_rr)` returns what the device compiled so far as one blob ([oiPC](file/oiPC.md); the caller frees it), and `GraphicsDeviceRef_setPipelineCache(dev, data, e_rr)` merges such a blob back in, best before creating pipelines. OxC3 never touches a file for it: the application decides where the blob lives, one per API and device, since a blob from another API, device or driver version is ignored. Each pipeline is keyed by a hash of its shaders, fixed function state and layout. On Vulkan every new pipeline is built into a pipeline cache of its own first, which is how its code size becomes known, then merged into the device's; one the device's cache already holds is built from it. On D3D12 PSOs are stored in an `ID3D12PipelineLibrary` under their key and loaded from it when it has them; the library can't merge, so a blob set after PSOs were built is ignored. A ray tracing state object can't be cached by an application on D3D12 at all.
- `GraphicsDeviceRef_getTypes(dev)` / `GraphicsDevice_getTypes(device)` return the `GraphicsObjectTypes` (the RefPtrTypes of the instance's allocator/objects); `GraphicsDeviceRef_getAlloc` returns the allocator. Valid for as long as the device lives. The instance owns the table in an allocation of its own, filled in `GraphicsInstance_create` and freed after its backend, and makes it read only under the guard allocator (`OXC3_GUARD_ALLOC`, see [platforms](platforms.md)): a write into it faults at the writer, which would otherwise hijack the free `RefPtr_dec` calls.
- `GraphicsDeviceRef_getObjectSizes(dev)` returns the `GraphicsObjectSizes` of the backend (the size of each backend object, e.g. blas, buffer, image); `GraphicsInterface_getObjectSizes(api)` does the same per API. Mostly useful to code that allocates RefPtrs itself.
- `GraphicsDeviceRef_listShaderTargets(dev, alloc, &list, e_rr)` lists the ASIC targets the driver can compile for besides the device itself (empty except on AMD's D3D12 today); the names can be passed back as an ISA target.
- `GraphicsDeviceRef_selectShaderTarget(dev, &name, e_rr)` picks which target the NEXT device created in this process compiles for (empty name = the real GPU). Process wide; the driver reads it while initializing the adapter, so it cannot apply to a device that already exists (create one to enumerate, release it, create a second to compile with). A backend that only compiles for the device refuses any other name.
- Internal, called by backends (`src/graphics/generic/device_internal.h`): `GraphicsDeviceRef_flushPendingPulls` (records the queued pullRegion reads after the frame's commands) and `GraphicsDeviceRef_resizeStagingBuffer` (resizes the staging buffer). `GraphicsDeviceRef_stagingSizeFor(dev, size, need)` is what a staging buffer grows to for `need` bytes: twice `size` plus three times `need`, capped at the largest buffer the device can create; a `need` over a third of the cap returns 0, and the upload or readback then fails with an out of bounds error. The device also shrinks staging on its own: every 64 frames, if that window's peak use stayed at or below a quarter of a region, it shrinks to three regions of 4 MiB doubled until each holds twice the peak (uploads through a temporary buffer count toward the peak). Apps use `GraphicsDeviceRef_reserveReadback` instead of touching these.
- Internal, called by backends: `GraphicsDevice_addInFlight`, `reserveInFlight`, `isInFlight`, `isInAnyFlight` and `clearInFlight` are how a backend uses `resourcesInFlight`; a frame holds one reference per resource.

### Device loss

When a submit or a wait fails because the device was lost (removed on D3D12), the device gathers what the backend and
the device can tell about why into a `GraphicsDeviceLossReport` once, logs it and keeps it ("The report"). Without it a
loss ends in "device lost" and nothing else.
`EGraphicsFeatures2_DeviceFault` says whether the device can report what it faulted on, on either API.
Apps use `GraphicsDeviceRef_isLost`, `GraphicsDeviceRef_getLossReport` and `GraphicsDeviceRef_findResourceByAddress`;
gathering, the registry, breadcrumbs and `GraphicsDeviceRef_simulateLoss` (the tests use it, see "Simulating a loss")
are internal (`src/graphics/generic/device_internal.h`), as are the backend
table entries around them.

- **D3D12:** the removal reason (the HRESULT), then DRED: whether the device **hung** (a timeout: nothing faulted, the
  work took too long for a submit) or **faulted**, and for a page fault the address and the allocations DRED found
  there, existing and recently freed. DRED's page fault reporting is always on, set on both device factories before any
  device is created; its auto breadcrumbs stay off, since they cost every command. DRED is part of the runtime, so
  every device has DeviceFault unless the runtime refused the settings.
- **Vulkan:** the reason is always `VK_ERROR_DEVICE_LOST`; with `VK_EXT_device_fault` (DeviceFault), the driver's
  description, each fault address with its kind (invalid read, write, execute, instruction pointer) and precision, and
  vendor codes.

Every address and object is named through the device's **resource registry**: each buffer and texture registers on
creation with a copy of its name, its API object (the D3D12 resource's IUnknown, the Vulkan handle) and its device
address range where it has one, and moves to a ring of the last `GRAPHICS_FREED_RESOURCES` freed ones when freed, so a
fault in freed memory is named as such. The names stay in OxC3: nothing is named for the API, a debugger or a capture
tool unless the device is a debug one, as before.

- A buffer resolves by its device address range on both APIs (on Vulkan when it has a device address).
- A D3D12 texture has no device address, but DRED reports the object itself, which resolves it.
- A Vulkan image resolves through `VK_EXT_device_address_binding_report`
  (`EVkGraphicsFeatures_AddressBindingReport`): the instance enables `VK_EXT_debug_utils` whenever it is there and
  the first device that enables the extension makes a messenger that listens only for address bindings, recording
  where each object's memory is bound. Object naming and debug labels still load only on a debug instance.
- What resolves nowhere is reported by DRED's own name and allocation type, or as an address nothing registered.

The registry is also queryable: `GraphicsDeviceRef_findResourceByAddress(dev, address, &resource, &offset)` gives the
live buffer (or Vulkan image with a reported binding) holding a device address and the offset into it. The resource
is a `WeakRefPtr`: no reference is taken and another thread can free it as soon as the call returns, so only a caller
that already keeps that resource alive may dereference it or take a reference; comparing it against references the
caller holds is always safe. Swapchain images are not registered, since a resize replaces them without freeing the resource.

A D3D12 wait also checks for removal: a removed device reports every fence as passed, so a wait that sees that value
asks whether the device was removed rather than taking it as done. A Vulkan device remembers the
`VK_ERROR_DEVICE_LOST` any queue, fence, command buffer, present or query result reported, since a driver may answer a later `vkDeviceWaitIdle` on a lost
device with `VK_SUCCESS` (some drivers do).

#### The report

`GraphicsDeviceRef_getLossReport(dev)` (`Device::lossReport()`) returns the `GraphicsDeviceLossReport` (`device_loss.h`),
or NULL while the device is not lost. It asks the backend first, so a loss no submit or wait has seen yet (a D3D12
removal) is found by it too. The device owns the report: it stays valid for as long as the device lives and never
changes once returned. `GraphicsDeviceLossReport_format` writes it as the text the device logs.

What a backend or the device could not know is **absent**, not empty or zero: each such field has a bit in `fields`
(`EGraphicsLossFields`). A present bit over an empty list is a known nothing, as a timeout faults no address.

- Always: `api`, `apiVersion` (Vulkan: the packed `VK_MAKE_API_VERSION` the instance runs at; D3D12: the Agility SDK
  version), `vendorId`, `deviceId`, `deviceName`, `time`.
- `DriverInfo`: `driverInfo`, which the device info holds; absent where the driver gives none.
- `Reason`: `reasonCode`, the API's own (HRESULT, VkResult), and `reasonName` where OxC3 knows the code. Both APIs.
- `State`: hung, fault, page fault or unknown. D3D12 only; `VK_EXT_device_fault` can't tell a timeout from a fault.
- `Description` and `VendorInfo`: the driver's own words and its vendor codes. Vulkan only.
- `Faults`: each address with its kind (read, write, execute or instruction pointer; D3D12 classifies none) and
  precision, resolved by the device. `object.resource` is the live or freed buffer or texture that holds it: the
  offset into it, its size, memory block and how long ago it was freed. An image with no device address is found
  through the binding report (`viaBinding`). Where nothing holds the address, `registered` and `bound` hold the ranges
  nearest below and above it, registered by the device or reported bound by the API.
- `Allocations`: D3D12 only: what DRED found at the page fault, existing and freed, resolved the same way and
  otherwise known by DRED's own name and type.
- `Breadcrumbs`: when the device has them, each submit's scopes as in "Breadcrumbs", newest frame first. The scopes
  that began and never ended are in the report's one `openScopes` list, each submit holding its range of it
  (`openStart`, `openCount`).

A fault, each range `bound` to it and each allocation hold a `GraphicsLossObject`: the API's object (`apiObject`, which
the backend fills) and the `resource` the device resolved it to, whose `match` is None for an object it never registered.

#### Breadcrumbs

A device created with `EGraphicsDeviceFlags_Breadcrumbs` (or any debug device) also says which **scopes** the GPU was
in, when it has `EGraphicsFeatures2_WriteBufferImmediate` (and on Vulkan `EVkGraphicsFeatures_ExternalHostMemory`). Every scope claims a slot per submit; the GPU writes 1 to it when the scope begins and 2 when it ends, so after a
loss the scopes left at 1 began and never finished. That names the scope a timeout was in, which a fault address
cannot, since a timeout faults nothing. The report lists each frame in flight, newest first: how many scopes ended,
the scope ids that began without ending, and the last scope that ended.

- The slots live in memory the process owns, so they stay readable after the device is gone:
  `Platform_allocPages` memory, opened on D3D12 with `OpenExistingHeapFromAddress` and imported on Vulkan with
  `VK_EXT_external_memory_host`.
- The writes are `WriteBufferImmediate` (`MARKER_IN` at the start, `MARKER_OUT` at the end) on D3D12 and
  `vkCmdWriteBufferMarker2AMD` (`VK_AMD_buffer_marker`; top of pipe at the start, all commands at the end) on Vulkan:
  two small writes per scope, which is why they are opt in.
- `GRAPHICS_BREADCRUMBS` scopes per frame in flight are followed; a submit with more leaves the rest out.
- Scopes are named by the id they were recorded with, since that is what an app knows them by. What a submit records
  outside any scope has a breadcrumb too: the **uploads** before the scopes (`GRAPHICS_BREADCRUMB_UPLOADS`) and the
  **readbacks** after them (`GRAPHICS_BREADCRUMB_READBACKS`).
- A driver may report a lost device's fence as signalled, so the loss can surface a few submits after the one it
  happened in, once that one's frame was reused. A frame reused before all its scopes ended is kept as it was and
  reported first, as the likely place of the loss.
- The first scope that began and never ended is the one to look at: a begin is written once the GPU front end reaches
  it, so the scopes queued right behind a stalled one can show as begun too.

#### Simulating a loss

`GraphicsDeviceRef_simulateLoss` loses a healthy device, for the tests. D3D12 calls `RemoveDevice`, which
`GraphicsDeviceRef_getLossReport` finds without a submit. No Vulkan call removes a healthy device, so the backend idles
the device and makes the next result it checks (a submit, wait, present or query) `VK_ERROR_DEVICE_LOST`: the path a
driver's own result takes, with nothing lost until a submit or wait sees it.

On Vulkan that runs the reason, identity, resolution, text, the refusal of later submits and freeing the device for
real. The driver is not asked what it faulted on, since `vkGetDeviceFaultInfoEXT` is only valid on a device that is in
the lost state, and this one is healthy. With `VK_EXT_device_fault` the report holds the nothing that is known:
`Faults` and `VendorInfo` present and empty, `Description` absent. What a driver answers (addresses, kinds, vendor
codes) is only exercised by a real fault, which no test provokes since it resets the GPU for the whole machine.

#### After a loss

`GraphicsDeviceRef_isLost` says whether a submit or wait found the device lost, and `GraphicsDeviceRef_getLossReport`
why. Every later submit is refused, so an app ends or recreates the device rather than retrying each frame. The work a
lost device had in flight is released by the next wait as if it completed, so freeing the device leaks nothing;
readbacks still pending are dropped rather than handing on what the readback memory happened to hold, a stream's
callback hearing that it failed and the others never firing.

### Obtained

- Through GraphicsDeviceRef_create; see overview.
- `GraphicsDeviceRef_getMemoryBudget` reports the memory in use and `GraphicsDeviceRef_getMemoryLimit` the budget it counts against; `GraphicsDeviceRef_forbidOverBudgetFallback` turns the allocator's over budget fallbacks off (see "Functions").

## Command list

### Summary

A command list in OxC3 is a virtual command list. The commands get recorded in a standardized format, but they don't get translated until they're submitted to the graphics device. The graphics device is then responsible for synchronization and ensuring the commands are recorded in the optimal way. Command lists themselves don't have any API specific implementation to avoid unexpected caching behavior. When submitting multiple command lists, they'll act as if they're one long command list. This would allow maintaining state from the old command list as well.

```c
CommandListRef *commandList = NULL;
gotoIfError3(clean, GraphicsDeviceRef_createCommandList(
	device,     //See "Graphics device"
	2 * KIBI,   //Max command buffer size
	64,         //Estimated command count (can auto resize)
	64,         //Estimated resource count (can auto resize)
	true,       //Allow resize of command buffer data (the 2 KIBI in this example)
	&commandList,
	e_rr
));
```

#### Recording a command list

```c
gotoIfError3(clean, CommandListRef_begin(commandList, true /* clear previous */, U64_MAX /* long timeout */, e_rr));

gotoIfError3(clean, CommandListRef_startScope(
	commandList, (ListTransition) { 0 }, 0, (ListCommandScopeDependency) { 0 }, e_rr
));

gotoIfError3(clean, CommandListRef_clearImagef(
	commandList, F32x4_create4(1, 0, 0, 1), (ImageRange){ 0 }, swapchain, e_rr
));

gotoIfError3(clean, CommandListRef_endScope(commandList, e_rr));

gotoIfError3(clean, CommandListRef_end(commandList, e_rr));
```

Every frame, this can be passed onto the submit commands call:

```c
ListCommandListRef commandLists = (ListCommandListRef) { 0 };
ListSwapchainRef swapchains = (ListSwapchainRef) { 0 };

gotoIfError3(clean, ListCommandListRef_createRefConst(&commandList, 1, &commandLists, e_rr));
gotoIfError3(clean, ListSwapchainRef_createRefConst(&swapchain, 1, &swapchains, e_rr));

gotoIfError3(clean, GraphicsDeviceRef_submitCommands(
	device, commandLists, swapchains, -1, 0, e_rr
));
```

For more info on commands check out the "Commands" section.

### Properties

- device; owning device.
- state; if the command list has been opened before and if it's open or closed right now.
- allowResize; if command list is allowed to resize if it runs out of memory.
- resources; which resources are in use by the command list (a `HashSetRefPtr`).
- data; The current recorded commands.
- commandOps; The opcodes for which commands are recorded.
- transitions; list of transitions issued in the command list. Scopes point into this to execute transitions.
- lock; held by the thread recording, from begin or a handoff to it until end, so another thread can only begin the list once it is closed.
- activeScopes; scopes that weren't collapsed (scope command id & scope id, what transitions it did and how many commands it contains & the length of the sub command buffer), keyed by scope id and never erased from while recording, so its order is the submit order.
- pipeline; currently bound pipelines.
- boundImages/boundImageCount/boundDepthFormat/boundSampleCount; currently bound images in the renderpass and/or render targets (DirectRendering). As well as the sample count that it was bound with.
- tempStateFlags; AnyScissor, AnyViewport, HasModifyOp, HasScope, InvalidState. Used for validation and optimization.
- debugRegionStack; used for validating debug regions.
- lastCommandId, next, lastTransition; locations at the start of a scope for command id, buffer location and transition offset. Used for the next scope description.
- lastScopeId, lastOffset; used for resetting to the end of last scope in case the current scope is invalidated.
- currentSize; size of the current renderpass.
- pendingTransitions; list of transitions waiting for the current scope. Get pushed into transitions if the scope is visible.
- activeSwapchains; what swapchains are used in the command list including their versionId, to ensure the command list can't be re-submitted once the swapchains were resized.
- failure; an ErrorSmall (an Error without its stack trace) holding why endScope failed, kept for the next call that refuses the invalid list and for submit; CommandList_failure fills an Error from it. Begin drops it.

### Functions

See the "Commands" section.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createCommandList, see overview.
- Used in GraphicsDeviceRef's submitCommands.
- Also used in command recording (See "Commands" section).

## GraphicsResource

A GraphicsResource is defined as any object that has allocated memory on the GraphicsDevice. This includes two types of resources: DeviceBuffer and UnifiedTexture.

By default, a GraphicsResource's data is uninitialized (of questionable state) and has to be cleared or written right away.

A graphics resource consists of the following:

- device: the owning graphics device.
- size: CPU visible buffer size.
- blockOffset/blockId/allocated: API dependent allocation information used to track the allocation.
- flags: ShaderRead, ShaderWrite, InternalWeakDeviceRef, CPUBacked, CPUAllocated(Bit), CPUReadBit, HostMemory(Bit), HostMemoryRead(Bit).
  - ShaderRead: Whether the resource has a valid resource handle and can be accessed on the GPU through the descriptors. MSAA resources are incompatible with this flag, because there's no Texture2DMS[], it needs to be resolved before reading/writing the resource.
  - ShaderWrite: ^ but for write access. DepthStencil and MSAA disallows this always.
  - InternalWeakDeviceRef: Internal only; tells the resource it belongs to the device, so the device is the only one in charge of cleaning it up.
  - CPUReadBit: Internal only; places the allocation in CPU readable memory (D3D12 readback heap) for the pullRegion staging buffer. It doesn't compose with user resources: readback heap buffers are limited to copy destination use, mappedMemoryExt isn't meant for direct access and nothing would report when the GPU's writes became visible. Use pullRegion, which handles all of that.
  - Only relevant for DeviceTexture and DeviceBuffer:
    - CPUBacked: The resource will have CPU backed memory to ensure it can continuously be pushed or pulled from the device whenever necessary. Without this flag, the upload data will only be available on first commit, after that the memory will be freed.
    - CPUAllocatedBit (Always use as CPUAllocated to force CPUBacked also): Indicates that the device memory with the resource should be CPU-sided whenever possible. This can free up more device memory if the resource is only rarely being accessed (because it's typically slower than local memory). In some cases, this flag won't do anything, because with shared memory models such as mobile or integrated GPUs the memory between CPU and GPU is shared anyways. This is generally not a useful flag, though it can be when consuming large amounts of memory.
  - Only relevant for DeviceBuffer:
    - HostMemory (HostMemoryBit with CPUAllocatedBit): the buffer lives in host memory that the device reads over the bus, never in video memory, ReBAR included. It is filled at create (`createBufferData`, or `createBufferStream` without `keepSource`), keeps no CPU copy and gets memory of its own, counted as shared memory. Usage None only; CPUBacked, CPUReadBit, ShaderWrite, ExposeBindlessWrite, `createBuffer` (unless HostMemoryRead), a later `markDirty` and textures are refused.
    - HostMemoryRead (HostMemoryReadBit on top of HostMemory): the same memory with CPU cached pages (D3D12: WRITE_BACK; Vulkan: a host cached and coherent type), which the CPU reads and writes in place through `DeviceBufferRef_hostMemory(Writable)`. `createBuffer` accepts it without data; the owner writes the bytes before the submit that reads them, never while a submitted list may still read them. Without such memory (Vulkan without that type, a D3D12 UMA adapter that isn't cache coherent) both return NULL. The bit alone is refused.
- type: DeviceTexture, RenderTargetOrDepthStencil, DeviceBuffer, Swapchain. This is the base type; useful for memory allocation. Real type info can be obtained through the RefPtr itself.
- mappedMemoryExt: API dependent location of the memory. Never write to this directly, because of unexpected caching behavior or access limations. Even if CPUAllocatedBit is active, this is not guaranteed to be writable directly on runtime. The graphics API implementation decides if it can directly access it (e.g. the resource is not in flight) and then can directly write to it. If it can't, it will use the staging buffer or create a dedicated staging resource (temporary). Always access this through the markDirty/pullRegion function of DeviceTexture or DeviceBuffer.
- deviceAddress: the address of this resource on the GPU (generally only for device buffers).
- hostUncached: HostMemoryRead memory the CPU can only read uncached, so `DeviceBufferRef_hostMemory` returns NULL.

### Resource handles

Resource handles are what is passed to the GPU to access the GraphicsResources, these are the following resource handle types:

- Sampler
- ShaderRead
- ShaderWrite

Between those types, there are also further subdivisions:

- Sampler
- ShaderRead: Texture2D, TextureCube, Texture3D, Buffer, TLAS
- ShaderWrite: RWBuffer, RWTexture(2/3)D(s/f/i/u/)

With resource handles, it is assumed that both U32_MAX and 0 indicate an invalid descriptor. The bottom 17 bits are the local id, while the 4 bits higher represent this EDescriptorType. Higher bits aren't currently used for anything to try and keep it possible to represent this resource handle as a float without losing any precision. If the EDescriptorType bits are all 1, then the top 4 bits of the localId represent the extended descriptor type (e.g. 1111 0001 would be EDescriptorTypeCount_TLASExt (16)) while 1111 0000 (15) would be sampler). Short ids are for Sampler and TLASExt descriptor types and they only allow use of 13 bit local ids; about 8192 ids. Of these, not even all are accessible (only 16 TLASes are accessible and 2048 samplers). For long ids, they have a maximum of 131072 (though the minimum used for one long id resource is 8192).

### Marking dirty (markDirty)

DeviceTexture and DeviceBuffer can be marked dirty by their respective markDirty functions. This means that at the start of the next frame (submitCommands), the changes will be submitted. Updating the resource in flight is only possible by creating a temporary copy resource to handle it and then manually calling copy commands.

### Pulling region (pullRegion)

DeviceTexture and DeviceBuffer can be pulled back from GPU by their pullRegion functions. These functions run at the end of the next frame (next submitCommands end) and will then be pulled back async to the CPU when the operation is completed on the device. On completion, the callback function can be ran (this is 3 frames later). If the result is important right now, it can be stalled by calling wait after the submitCommands, *though that fully stalls the device and should be prevented at all costs*. If it's desired to copy the current state of the resource (if it gets modified after) then a manual copy resource should be created and manual copy should be done to ensure it won't be modified in between.

A buffer can send the region to a stream instead of into its cpuData, with `DeviceBufferRef_pullRegionStream(buf, offset, len, stream, streamOffset, callback, context, e_rr)`. The timing is the one above; what changes is the destination and what the buffer has to be. A stream destination needs no CPUBacked, so nothing the size of the resource has to stay resident, which is what a readback headed for a file or a cache wants. The stream is referenced until the pull completes and has to be writable, and its callback is a `DeviceStreamPullCallback`, carrying whether the write landed: the bytes reach the host either way, so a false only ever means the stream refused them, which a copy into cpuData has no way to fail at. `DeviceTextureRef_pullRegionStream` and `TextureRef_pullRegionStream` do the same for textures, writing the region as tight rows: the first replaces the copy into cpuData, the second replaces the buffer the runtime allocates to hand a render target's region over, so a frame headed for an encoder or a file costs no destination of its own and its callback becomes optional.

The staging memory that carries pulls back to the CPU is created at the first pull and grows for a pull that needs more, as upload staging does (`GraphicsDeviceRef_stagingSizeFor`). A readback over a third of its cap fails the `submitCommands` that records it with an out of bounds error, and the device stays usable. Once 64 frames have read back less than a quarter of it, it shrinks as the upload staging buffer does, to three regions of 4 MiB doubled until they hold twice the peak. On D3D12 that first allocation can bring in a whole new CPU sided memory block mid frame, so latency sensitive applications can call GraphicsDeviceRef_reserveReadback(device, sizePerFrame, e_rr) during load time to move that cost to a predictable place; the most reserved for a frame is also the floor the buffer never shrinks below. Underestimating (or passing 0) is fine, the buffers simply grow at the next pull that needs more.

Texture pulls follow the same region semantics as markDirty: zero for an axis means the rest of that axis, and for block compressed formats the region snaps outward to whole blocks, so slightly more than asked can be refreshed. Compressed formats are supported; the pulled data lands in cpuData in the same tight block rows the upload reads from.

The completion callbacks (DevicePullCallback, TexturePullCallback) take their pointers as `void*`: `resource` is the RefPtr* the pull was queued on, and `data` is the Buffer* a texture without a cpuData hands its region over in. They are untyped so that an implementation compiled as C++ (where the wrapper namespace changes the struct types' identity) still matches the exact function type the runtime's C side calls through, which -fsanitize=function verifies on every completion.

## UnifiedTexture

A UnifiedTexture can represent the following types: DepthStencil, RenderTexture, Swapchain, DeviceTexture. It was chosen to not be only one interface because the four types are very distinct in use, so only the base functionality had to be unified like this.

A UnifiedTexture contains the following:

- resource: the base GraphicsResource.
- textureFormatId: ETextureFormatId, which can be ETextureFormatId_Undefined in the case of a DepthStencil.
- sampleCount: EMSAASamples. When this is defined as > 0, the resource can only be used as a render texture / depth stencil (not depth texture). There is no way to shader read/write MSAA textures in the current API spec, even though Texture2DMS is a type, there is no dedicated resource array for it and thus it's not supported. RWTexture2DMS has been added to later versions of HLSL, but this requires extensions that aren't properly supported yet. The only way to do this is to pass another render target / depth texture as the resolve texture.
- depthFormat: EDepthFormat, which can be EDepthFormat_None if the texture is not a DepthTexture.
- type: ETextureType; 2D, 3D or Cube.
- width, height, length: dimensions of the resource. Length needs to be 1 if the type isn't 3D. For cubes the length will be automatically set to 6. The limits are width/height of 16384 and length of 256.
- levels: how many mip levels are present.
- images: how many different images are present. This is 1 for everything but a Swapchain: a physical one requests 3 and the presentation engine may hand back up to 5, a virtual one holds exactly framesInFlight.
- currentImageId: should only ever be accessed through the graphics API implementation. This value is a lagging value that's unpredictable if it's not in the submitCommands call. However, for Swapchains during that call, this represents what image is currently being rendered to.

The unified texture can be obtained through the RefPtr as follows:

```c
DeviceResourceVersion v;
UnifiedTexture tex = TextureRef_getUnifiedTexture(texRef, &v);
```

The DeviceResourceVersion should only be used if the size, versionId or format of the image are important. Otherwise, it is safe to pass NULL as that parameter. This is only important for Swapchains, because they can be resized and so they need to be locked to ensure it is safe to access that information.

Other helpers:

- U32 **TextureRef_getReadHandle**/**getWriteHandle**(TextureRef *tex, U32 subResource, U8 imageId): get the respective GPU accessible handles. Returns 0 if uninitialized.
  - getCurr(Read/Write)Handle can be used too, but only if it's obvious that the image isn't a versioned resource (e.g. Swapchain). In that case, the image is always 0 and so it can safely be used.
- Bool **TextureRef_isRenderTargetWritable**(TextureRef *tex): if the unified texture is accessible as a color render target.
- Bool **TextureRef_isDepthStencil**(TextureRef *tex): if the unified texture is accessible as a depth stencil.
- Bool **TextureRef_isTexture**(RefPtr *tex): if the resource contains a UnifiedTexture.

### Memory layout

Besides the base data, the texture interface should always contain the image information behind the UnifiedTexture struct:

- UnifiedTextureImage[base.images]: the read and write resource handle of the individual subresource and sub image.
- UnifiedTextureImageExt[base.images] (UnifiedTextureImageExt_size): the extended data of the image, useful for keeping API dependent state, views/image information.
- Extended data: Such as SwapchainExt (VkSwapchain, DxSwapchain, etc.).

This can be safely accessed through the helpers:

- UnifiedTextureImage **TextureRef_getImage**(TextureRef *tex, U32 subResource, U8 imageId): gets the image resource handles.

Other helpers are internal use only, such as getImgExtT and getImplExtT,

## Swapchain

### Summary

A swapchain is the interface between the platform Window and the API-dependent way of handling the surface, swapchain and any synchronization methods that are required.

```c
//onCreate window callback ('w' is the Window* the callback was invoked with)

SwapchainRef *swapchain = NULL;
gotoIfError3(clean, GraphicsDeviceRef_createSwapchain(
	device,         //See "Graphics device"
	(SwapchainInfo) { .window = w },
	false,          //allowComputeExt
	NULL,           //bindlessDescriptorTable; NULL = device's default bindless table
	&swapchain,
	e_rr
));

//onResize: Window callback to make sure format + size stays the same:

if(!(w->flags & EWindowFlags_IsVirtual))
	SwapchainRef_resize(swapchain, e_rr);

//onDestroy: Window callback; the swapchain MUST be released here (or earlier), see below.

RefPtr_dec(&swapchain);
```

### Window lifetime (weak reference)

The swapchain only holds a **weak** reference to the window: it does **not** keep the window alive, and it has no way of knowing the window was destroyed other than through the window's own callbacks. This leads to a hard requirement:

- The swapchain (and every command list / pending present that targets it) **must be destroyed from within the window's onDestroy callback** (or earlier). After onDestroy returns, the window's memory is gone and the swapchain's `info.window` is a dangling pointer; any use of it after that point (resize, present, submit) is undefined behavior.
- The render loop should only touch the window (and thus the swapchain) from within the window's callbacks (onDraw/onResize/onDestroy); the window is guaranteed to be alive for the duration of those.
- Since the window doesn't own the swapchain either, dropping the last swapchain reference outside of the window's lifetime callbacks is legal, as long as no GPU work that presents to it is still pending (wait on the device first).

info.presentModePriorities are the requests for what type of swapchains are desired by the application. Keeping this empty means [ mailbox, immediate, fifo, fifoRelaxed ]. On Android mailbox is unsupported because it may introduce another swapchain image, the rest is driver dependent if it's supported and the default is changed to [ fifo, fifoRelaxed, immediate] to conserve power. Immediate is always supported, so make sure to always request immediate as well otherwise createSwapchain may fail (depending on device + driver). For more info see Swapchain/Present mode.

allowComputeExt in this case allows the swapchain to be used for compute shaders. If this is not required, please try to avoid it, since it's not always supported by all APIs and devices (Query for it through capabilities). It might reduce or remove compression for the swapchain depending on the underlying hardware and to avoid allocating a write descriptor for it.

### Present mode

The present mode is how the device handles it when an image is already being presented. Some may introduce tearing while others may drop frames. The application should be given control over these modes, as some applications may want the latency improvements at the cost of tearing.

- Mailbox: While an image is presenting, it will drop the oldest queued image and continue rendering and queuing the next frame into it. This ensures you're not bound to your refresh rate, so the performance is better but lots of frames are rendered that may be discarded. This present mode is generally ideal for games and other interactive 3D applications, though some very low latency games might not want to use this. This mode is the default on most platforms on Vulkan (if available) and unsupported on D3D12.
- Fifo: While an image is presenting, it will just wait. This means no frames are dropped, but it does mean that the performance is lower. This is ideal for low power devices or if your application doesn't need constant updates. This is the default on mobile.
- FifoRelaxed: If the vsync interval is missed, it will try to skip frame(s) to catch up. Other than that it will behave similar to Fifo (it tries to keep up with the refresh rate of the screen). Unsupported on D3D12.
- Immediate: Render over the current image anyways, this is ideal if you want the best low latency available but will introduce tearing. A good application might be shooting games or other games that require the lowest latency. This is the default on D3D12.

By default the swapchain will use triple buffering to ensure best performance. Even mobile benefits from this, so it was decided not to expose this setting to simplify the backend.

### Properties

- info.window: the Window handle created using OxC3 platforms. This is a **weak** pointer: it's only valid while the window is alive (see Swapchain/Window lifetime); destroy the swapchain in the window's onDestroy callback.
- info.requiresManualComposite: whether or not the application is requested to explicitly handle rotation from the device. For desktop this is generally false, for Android this is on to avoid the extra overhead of the compositor.
- info.presentModePriorities: what present modes were requested on create.
- device: the owning device.
- base: UnifiedTexture that represents this texture.
- versionId: the version id changes everytime a change is applied. This could be resizes or format changes.
- presentMode: What present mode is currently used (see Swapchain/Present mode).
- lock: Multi-threading. Is used to maintain versionId. On submitCommands it has to lock the swapchain(s) to see if the versionId is still the same as the one the command list(s) was/were recorded with. A CommandList is deemed stale if the Swapchain has been resized to a different size. Not re-recording will result in submitCommands erroring. This is because lots of commands can use the swapchain size such as SetViewportAndScissor.

### Functions

- ```c
  Bool SwapchainRef_resize(SwapchainRef *swapchain, Error *e_rr);
  ```

  - Updates the swapchain with the current information from OxC3 platforms. Both format and size are queried again to ensure it really needs to resize. After this, all recorded command lists that include it will be invalidated.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createSwapchain, see overview.
- Used in GraphicsDeviceRef's submitCommands as well as read & write image commands and dispatches.

## Sampler

### Summary

A sampler is a standalone object that will be used to describe how a texture is sampled. These are not combined samplers because it is possible that one texture is used as two different usages (e.g. one for anisotropy and one for linear) and logically it doesn't make sense that it's linked to the texture rather than a standalone object. This object is given space in the bindless descriptor arrays just like shader visible buffers, depth stencils, render textures, swapchains and depth stencils.

Once on the GPU, the sampler resource index can be passed to the GPU and the sampler array can be accessed. Then this sampler can be used to sample any resource that's required.

```c
SamplerInfo nearestSampler = (SamplerInfo) { .filter = ESamplerFilterMode_Nearest };
gotoIfError3(clean, GraphicsDeviceRef_createSampler(
    device, nearestSampler, false /* disallowBindlessDescriptor */, NULL, samplerName, &nearest, e_rr
));
```

If the sampler is used on the GPU, it should be passed as a transition; stage is unused so can be safely ignored. The most important part here is that the transition keeps the Sampler alive while the command list is in flight. The graphics implementation is also allowed to manage eviction behind the scenes if it is determined that the resource has not been in flight for too long and it might be hogging space.

### Properties

- device: ref to the device that owns it.
- samplerLocation: resource index into the bindless array that specifies where the sampler is located. It does contain additional info in the upper 8 bits, so only the low 13 bits store the index (samplerUniform(resourceId) and sampler(resourceId) can be used to do this automatically).
- info: used to create the sampler and stores information about the sampler.
  - filter: determining how the sampler filters the input image. A bitset of three properties: Mag, Min and Mip. If the respective bit is true it represents linear filtering rather than nearest filtering. This means there's 7 combinations ranging from nearest min/mag/mip all the way to linear min/mag/mip.
  - addressU, addressV, addressW: determining how out of bounds access for each texture is treated: Repeat, MirrorRepeat, ClampToEdge, ClampToBorder. ClampToBorder uses the borderColor to be filtered.
  - aniso: is anisotropy is applied and how much. 0 means no anisotropy and 1-16 means anistropy of that level.
  - borderColor: what border color is used if one of the address modes (uvw) is ClampToBorder. TransparentBlack (0.xxxx), OpaqueBlackFloat (0.xxx, 1.f), OpaqueWhiteFloat (1.f.xxxx). The two integer entries beside them are reserved and refused at sampler creation; see the immutable sampler section for why.
  - comparisonFunction: comparison function for SamplerComparisonState. Same type (ECompareOp) as depth stencil state. One of Gt, Geq, Eq, Neq, Leq, Lt, Always, Never.
  - enableComparison: whether or not the comparison function is used.
  - mipBias, minLod, maxLod:
    - These properties are F16s (halfs) and require conversion from F32 by using F32_castF16 or F64_castF16.
    - mipBias: mip bias that is applied before reading from the mip.
    - minLod, maxLod: min and max mip. If maxLod is 0 it is assumed that this property isn't set and 65504 (the largest finite F16) is used. If maxLod of 0 is desired it can be achieved by setting it to >5.97e-8 or just any other small number like 0.001.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createSampler.
- Used directly in shaders by passing the samplerLocation to the shader and using samplerUniform() or sampler() in the shader. Needs to be marked active by transitioning the sampler in the startScope command to ensure it is present.

## DeviceTexture

### Summary

A DeviceTexture is a texture that can be sent from the CPU to the device. It's essentially a UnifiedTexture that is allowed to be uploaded / downloaded from the device.

```c
gotoIfError3(clean, GraphicsDeviceRef_createTexture(
	twm->device,
	ETextureType_2D,
	ETextureFormatId_BGRA8,
	EGraphicsResourceFlag_ShaderRead,
	128, 128, 1,
	NULL,                       //bindlessDescriptorTable; NULL = device's default bindless table
	CharString_createRefCStrConst("Test image"),
	&imageData,                 //Is able to move the Buffer if it's not a ref
	&twm->deviceTextureRef,
	e_rr
));
```

### Properties

- A DeviceTexture is almost identical in layout to a UnifiedTexture.
- Just like a DeviceBuffer, it has the following parameters:
  - isPending(FullCopy) / pendingChanges: used to detect what data it should send.
  - cpuData: the CPU backing data that will be pushed / was previously pulled.
  - lock: for multi threading, every time markDirty is used it will need to mark the range as dirty. The accessor should lock this only if this buffer can be accessed by another thread before reading/writing (lock must be released after of course).
  - isFirstFrame: If the resource was already uploaded before.
- base: UnifiedTexture it represents.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createTexture.
- Can be copied to (markDirty(x, y, z, w, h, l)) and read back (pullRegion(x, y, z, w, h, l)).
- Can be used in shaders (if EGraphicsResourceFlag_ShaderRead is on) by passing the readLocation to the shader and using texture2DUniform() or texture2D() in the shader. Can be written (if EGraphicsResourceFlag_ShaderWrite is on) by using the respective rwTexture slot (see GraphicsResource/Resource handles). Can also be used when copying images.

## DepthStencil

### Summary

A DepthStencil is an object that holds the depth and stencil buffers as a 2D image which can be used together with a RenderTexture or by itself for 3D rendering (to avoid overdraw) and to handle shadow maps or other tricks such as portals/reflections (stencil buffer).

The depth stencil is quite straight forward; it has up to 3 stencil enabled formats (D24S8Ext, D32S8Ext, S8Ext) that can be used to provide a stencil attachment to startRenderExt and 2 non stencil enabled formats (D16, D32). D24S8Ext is optional, but is important for NV and Intel GPUs since it packs the depth and stencil into 32-bits. D24S8Ext and S8Ext support can be queried through the GraphicsDeviceInfo's capabilities. Whenever possible please use D16 or D32 since it doesn't waste any space for a stencil buffer if it isn't needed. D16 should only be used if depth precision isn't a great priority (performance and memory usage is prioritized). D16 can be used on mobile to save space and time. If allowShaderRead is on, the depth stencil can be accessed through shader logic by passing the resource handle to the GPU.

**Reverse Z:** the viewport is a plain 0..1 depth range on every backend; stored depth equals the NDC z the shader outputs. Reverse Z is therefore an application convention: fold the flip into the projection matrix (swap near/far, or z' = w - z in clip space), so nearer geometry stores the *higher* depth value, clear the "far" depth to 0 and test with ECompareOp_Gt (or Geq). Doing the flip in the projection (before the perspective divide) is also what preserves the reverse Z precision benefit, and it is applied exactly once regardless of which stage (vertex, domain or geometry) feeds the rasterizer. Inverted viewport ranges (minDepth > maxDepth) are deliberately not used: they're legal in Vulkan but violate the D3D functional spec (WARP collapses them to a constant 0).

```c
gotoIfError3(clean, GraphicsDeviceRef_createDepthStencil(
	twm->device,
	width, height, EDepthStencilFormat_D16, false /* allow shader access */,
	EMSAASamples_Off,
	NULL,                           //bindlessDescriptorTable; NULL = device's default bindless table
	CharString_createRefCStrConst("Test depth stencil"),
	&tw->depthStencil,
	e_rr
));
```

### Properties

- A DepthStencil is identical in layout to a UnifiedTexture.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createDepthStencil.
- Can be written to by passing the depth or stencil attachment in the startRenderExt command and ensuring the right pipeline state object DepthStencilState settings are active.
- Can be used in shaders (if allowShaderRead is on) by passing the readLocation to the shader and using texture2DUniform() or texture2D() in the shader.

## RenderTexture

### Summary

A RenderTexture is a texture that can be rendered to by either a startRenderExt or directly from a compute shader (if enabled). While a normal DeviceTexture would represent a texture that can only be written to by copying from the GPU or CPU. A DeviceTexture supports compression but a RenderTexture does not.

Some formats are optional such as RGB32f, RGB32i and RGB32u. These have to be queried through the GraphicsDeviceInfo, however they are always available for use as vertex attributes.

A RenderTexture itself can currently only be 2D, but will be possible to be 3D or a TextureCube in the future. Currently no mip levels are supported and 2DArray and TextureCubeArray won't be supported (since array of textures should be sufficient).

```c
gotoIfError3(clean, GraphicsDeviceRef_createRenderTexture(
	twm->device,
	ETextureType_2D,                //2D is only supported currently
	width, height, 1,               //x, y, z
	ETextureFormatId_BGRA8,         //Non compressed texture format
	EGraphicsResourceFlag_ShaderRW, //Allow both shader writes and reads
	EMSAASamples_Off,               //No MSAA
	NULL,                           //bindlessDescriptorTable; NULL = device's default bindless table
	CharString_createRefCStrConst("Virtual window backbuffer"),
	&tw->swapchain,
	e_rr
));
```

### Properties

- Identical to a UnifiedTexture.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createRenderTexture.
- Can be written to by passing as an attachment in the startRenderExt command and ensuring the right pipeline state object settings are active.
- Can be read in shaders (if usage permits it) by passing the readLocation to the shader and using texture2DUniform() or texture2D() in the shader.
- Can be written in (compute) shaders (if usage permits it) by passing the writeLocation to the shader and using rwTexture2D(format)Uniform() or rwTexture2D(format)() in the shader.
  - Where format is the type of primitive the texture uses. Such as: (none): unorm, (s): snorm, (i): int, (u): uint, (f): float. e.g. rwTexture2DfUniform(resourceId) would access the writeonly float texture at resourceId and rwTexture2DUniform would access a unorm RW texture.

## DescriptorHeap

### Summary

A DescriptorHeap is the description of many resources are available max during the application. In Vulkan this would correspond to VkDescriptorPool while in D3D12 it'd be ID3D12DescriptorHeap. This can later be allocated into by a DescriptorSet, which will place descriptors at the location (in the case of D3D12) or will consume them from the descriptor pool (in the case of Vulkan).

### Properties

- device: ref to the graphics device that owns it.
- info.flags
  - If bindless is enabled which will enable use of bindless descriptors in descriptor sets.
  - If it's owned by a graphics device or not, useful for internal use only.
- info.max[T]: Defines the limits of each type of descriptor.
  - maxAccelerationStructures
  - maxSamplers
  - maxInputAttachments
  - maxCombinedSamplers
  - maxTextures
  - maxTexturesRW
  - maxBuffersRW
  - maxConstantBuffers
- descriptorTableCount: how many descriptor tables have been created through it, useful for tracking and to enforce the limit in info.maxDescriptorTables.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createDescriptorHeap.
- A DescriptorHeapInfo (to create the heap itself) has to be defined from the app or the device generally, this is to allow it to save memory or descriptors when it needs to.
- Used when creating a DescriptorTable and can be bound together with the DescriptorTable by the command list.

## DescriptorLayout

### Summary

A DescriptorLayout is the description of how the resources are bound to the pipeline. In Vulkan this would be VkDescriptorSetLayout[4] while in D3D12 it'd be D3D12_DESCRIPTOR_RANGE1[]. This would then later be able to be turned into a VkPipelineLayout or ID3D12RootSignature.

On Vulkan a binding's register space **is** its descriptor set index: SPIR-V reflection reports the set as the space, and every bind places a set at the index its space names. That has two consequences. Only spaces 0 to 3 can be bound at all (`maxBoundDescriptorSets` is required to be at least 4), and createDescriptorLayout refuses anything higher. And a pipeline layout's set list is indexed by space across BOTH of its DescriptorLayouts, the ordinary bindings and the push descriptors, with an empty set layout filling any index neither declares; so a layout whose push descriptor lives in space 0 next to table bindings in space 1 binds exactly as the shader declared it, and a layout using spaces 0 and 2 is legal with nothing at 1. The two layouts of one pipeline layout can't share a space, which createPipelineLayout enforces. D3D12 needs none of this: its root ranges carry the register space and bind by (register, space) natively. When doing full bindless, there's only one descriptor set layout that is declared when creating a device, this descriptor layout can be used by setting the PipelineLayout's DescriptorLayout to NULL.

### Properties

- device: ref to the graphics device that owns it.
- flags
  - If bindless is enabled only on arrays or on everything in the DescriptorLayout. Enabling bindless means that the descriptors themselves might not be valid and are dynamically changed. Doing this only on an array is recommended, since an array is generally the thing that contains bindless resources. Only enable bindless if it makes sense (e.g. raytracing, complicated render pipelines) to ensure full combability and performance on all target devices. 
  - If it's owned by a graphics device or not, useful for internal use only.
- bindings: a list of descriptor bindings that specifies the count, register type, id, visibility and space of a specific resource binding. The definition of this depends on the API; in Vulkan there are other binding types than DirectX12, so the implementation will try to merge ranges together if possible. As such, try to put UAVs, SRVs and CBVs closely together and a similar recommendation for Vulkan register types (images, textures, subpass inputs, ssbo, ubo, RTAS). The implementation can determine it can't merge a range if for example visibility mismatches (Vulkan) or the two have mismatching bindless flags.

### Reserved register space

OxC3 binds its own per frame globals (frame id, time, delta time and swapchain descriptors) to a register space it keeps for itself: `OXC3_RESERVED_SPACE`, which is `0xC3` (195). createDescriptorLayout refuses any caller binding that lands there.

This concerns DXIL only. On Vulkan the globals live in their own descriptor set, and set indices are far too few to hide a reservation in. On DXIL they used to sit at `b0 space0`, which is exactly what someone writing their first constant buffer types. That was harmless while the default bindless layout was the only layout there was, and became a silent collision the moment custom layouts let anyone declare their own `b0`.

A shader that genuinely declares this space was built against a different OxC3 than the one running it: either a newer one, or one modified to lay its globals out elsewhere. Neither can be honoured, so the layout is refused rather than allowed to quietly shadow the runtime's binding or be overwritten by it. The device's own layouts are exempt, since they are what occupies the space in the first place.

Shaders spell it as `OXC3_RESERVED_SPACE` (from types.hlsli), which expands to `space195`. The C and HLSL definitions have to stay in sync, in `graphics/generic/descriptor_layout.h` and `shader_compiler/shaders/types.hlsli` respectively; a shader compiled against a different value binds somewhere the runtime doesn't look.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createDescriptorLayout.
- A created layout is immutable. Its bindings and the two bindless maps are read on every draw validation and nothing writes them, so under the guard allocator (`OXC3_GUARD_ALLOC`, see [platforms](platforms.md)) a write to them faults at the writer.
- A DescriptorLayoutInfo (to create the layout itself) can generally be obtained through the shader reflection by using `GraphicsDeviceRef_detectLayoutFromEntry` (one entrypoint) or `GraphicsDeviceRef_detectLayoutFromEntries` (several sharing one layout). The identifier they take is the packed one `GraphicsDeviceRef_getFirstShaderEntry` returns and `PipelineStage::binaryId` carries: the entrypoint in the low 16 bits, and in the high 16 bits an index into THAT entrypoint's binary list rather than into the file's binaries, so reflection reads the same variant the pipeline will be built from, though this might not be optimal if all shaders have a similar / the same DescriptorLayout (unless you manually avoid creating duplicates). Naming a register there also splits it out as push constants or push descriptors rather than an ordinary binding.
- Used when creating a PipelineLayout.
- `GraphicsDeviceRef_isRuntimeRegister(dev, &name)` says whether a reflected register name is one the RUNTIME owns (bindless set or per frame globals) rather than the caller's; names, not spaces, since spaces differ per backend. `GraphicsDeviceRef_runtimeRegisterNames(dev, &list, alloc, e_rr)` lists them (refs into the device's layouts; the list is the caller's).
- DescriptorTable by name: `DescriptorTableRef_resolveRegisterName` maps a register name to its binding (U64_MAX if invalid); `DescriptorTableRef_setDescriptorByName` / `setDescriptorsByName` / `unsetDescriptorsByName` / `allocDescriptorByName` are the allocDescriptor/setDescriptor family keyed by register name instead of binding id. `DescriptorTableRef_findBindlessRegister(table, type, strideOrLength, &bindId, &bindlessTypeId, resource, planeId, e_rr)` finds the bindless register matching the type, format and size without allocating into it; `allocDescriptorBindless` finds and allocates in one go.
- A constant buffer descriptor needs a buffer with `EDeviceBufferUsage_Uniform`, and an offset and length that are 256 byte aligned. The length is at most 64 KiB and at least the binding's `constantBufferSize`; that is the reflected size, which needn't be a multiple of 256, so the range may be larger than it.
- A byte address or structured buffer descriptor's offset is a multiple of the device's bufferViewAlignment, and a structured one's of its stride as well. Push descriptors (CommandListRef_setPushDescriptors) are held to the same offsets, the constant buffer's 256 included, when the work op that uses them is recorded.
- Freeing a DescriptorTable releases whatever descriptors it still holds, so a table can go with its bindings set, as one released right after `bindDescriptorTable` does. The device's bindless table is the exception: it lives as long as the device, so a descriptor still set there when the device is freed was never freed by its owner, and a debug device logs it as leaked and counts it in the instance's `getValidationWarnings`.

## Pipeline

### Summary

A pipeline is a combination of the states and shader binaries that are required to run the shader. This represents a VkPipeline in Vulkan, an ID3D12PipelineState or ID3D12StateObject in Direct3D12 and a `MTL<Render/Compute>PipelineState` in Metal.

### Properties

- device: ref to the graphics device that owns it.
- type: compute, graphics or raytracing pipeline type.
- flags: if it's owned by a graphics device or not, useful for internal use only.
- pipelineLayout: what kind of pipeline layout is used, can be NULL to indicate default bindless layout.
- stages: `ListPipelineStage` the binaries that are used for the shader.
  - stageType: which stage the binary is for. This is not necessarily unique, but should be unique for graphics shaders and compute. For raytracing shaders there can be multiple for the same stage.
  - Non raytracing shaders (compute / graphics):
    - binary: the format as explained in "Shader binary types" that is required by the current graphics API.
  - Raytracing shaders:
    - binaryId: the binary index in the binaries passed to createPipelineRaytracingExt (local id, not global: so if two identical pipelines are compiled at the same time, the binaryId should be the same in both). binaryId may be U32_MAX to indicate a NULL shader (but only for miss shaders). This could be useful for shadow shaders for example (they might not need a miss shader).
    - Accessible after construction for miss, callable and raygen shaders:
      - localShaderId: the id of that one specific shader type only (raygen 0,1,2, miss 0,1,2, etc.).
      - groupId: implementation specific id that is used to communicate internally about how the shader can be accessed (through a shader binding table for example).
- extraInfo: a pointer to behind the API dependent pipeline extension struct that allows extra info that's only applicable to a certain pipeline type.
  - For compute: this is NULL.
  - For graphics: this is PipelineGraphicsInfo.
  - For raytracing: this is PipelineRaytracingInfoExt.

### Used functions and obtained

- Obtained through GraphicsDeviceRef's createPipelineGraphics, createPipelineCompute and createPipelineRaytracingExt.
- `GraphicsDeviceRef_createPipelineFromSPFile(dev, spFile, pipelineId, files, shaderNames, layout, alloc, &pipeline, e_rr)` creates a pipeline described by an oiSP file: `shaderNames` is parallel to `files` and resolves a stage's shader by name; a NULL layout takes the device's default one (`SPFile_createPipelineLayout` resolves the file's own).
- `GraphicsDeviceRef_getPipelineExecutables(pipeline, alloc, &list, e_rr)` returns per executable ISA disassembly and VGPR/SGPR statistics. The pipeline needs `EPipelineFlags_CaptureISA` and the device `EGraphicsFeatures2_PipelineExecutableInfo`: Vulkan through VK_KHR_pipeline_executable_properties, D3D12 only on AMD through the driver's shader analyzer extension (`dx_amd_shader_analyzer.h`; D3D12 has no API of its own for it, so other vendors don't advertise the bit); free the list with `ListPipelineExecutable_freeUnderlying`.
- Used in CommandListRef's setComputePipeline, setGraphicsPipeline and setRaytracingPipelineExt; `CommandListRef_setPipeline(list, pipeline, EPipelineType, e_rr)` is the generic form of those three.

### Wave size

A compute entry's `[WaveSize]` names the wave sizes it runs at: `[WaveSize(N)]` (SM6.6) one it requires, `[WaveSize(min, max)]` or `[WaveSize(min, max, preferred)]` (SM6.8) a range. The oiSH entry keeps it in `SHEntry::waveSize` (see `SHEntry_waveSizeLanes`), and both backends hold it to the device's range (waveSizeMin to waveSizeMax in the capabilities): `GraphicsDeviceRef_checkShaderFeatures` refuses an entry none of whose sizes the device runs, as D3D12 would refuse its pipeline, so `GraphicsDeviceRef_getFirstShaderEntry` never takes it there.

- D3D12: the DXIL carries the size, and the driver picks one from a range. The SM6.6 form needs EDxGraphicsFeatures_WaveSize and the ranged one EDxGraphicsFeatures_WaveSizeMinMax.
- Vulkan: SPIR-V can't carry a size, so the compute pipeline asks for one (`VkPipelineShaderStageRequiredSubgroupSizeCreateInfo`): the required size, else the preferred one, else the size of the range nearest the device's own (`GraphicsDeviceCapabilities_pickWaveSize`). Without SubgroupSizeControl the only size is the device's own, which the pipeline runs at without asking. At its size the workgroup has to fit the device's maxComputeWorkgroupSubgroups, or the pipeline is refused.

### Obtaining an extended Pipeline info

Both graphics and raytracing pipelines have additional info that was used during object creation. This data can be obtained by using "Pipeline_info". E.g. Pipeline_info(pipelinePtr, PipelineRaytracingInfo) or Pipeline_info(pipelinePtr, PipelineGraphicsInfo). Make sure that this is safe by checking pipelinePtr->type.

### PipelineGraphicsInfo

Pipeline graphics info is the abstraction about the entire graphics state and roughly maps to VkGraphicsPipelineCreateInfo, D3D12_GRAPHICS_PIPELINE_STATE_DESC and Metal's descriptors. It provides a simplified usage while supporting most important features from the APIs.

The graphics pipeline has the following properties:

- vertexLayout: how to interpret vertex and instance data bound to the vertex bind points at draw call.
  - Optional if the shader generates all data itself (default to 0).
  - bufferStrides12_isInstance1[16]: buffer description and if it's an instance.
    - bufferStride is limited to 0-2048 for device limit reasons. So the other values (2048-4095) are invalid.
    - isInstance is when the buffer changes; if it's false it changes per vertex, otherwise it changes per instance.
    - The buffer id is the same as the index into the array. So [0] describes vertex buffer bound at id 0.
    - These are tightly packed to avoid having to dynamically allocate the PipelineGraphicsInfo and keeping it POD while still using limited resources. (bufferStride & 4095) | (isInstance << 12).
  - attributes[16]: the vertex attributes that use the buffers defined before.
    - inferred semanticName: for HLSL/Direct3D12, semantic name is quite important. However, it supports semantic name and value, so we just use semantic name TEXCOORD and the binding id. So TEXCOORD1 would be attribute[1]. This is done to save a lot of space in the PipelineGraphicsInfo. Our custom HLSL syntax for this is `_bind(N)`.
    - format: ETextureFormatId (8-bit) such as 'RGB32f'.
    - buffer4 (0-15): buffer id the attribute point to. Points to vertexLayout.bufferStrides12_isInstance1.
    - offset11: offset into the buffer.
      - offset is 0-2047 for device limit reasons. Since the offset is into the buffer, offset + size can't exceed the stride of the buffer.
    - attribute id is inferred from the index into the array. If attribute bindings are used [0] would refer to binding 0.
- rasterizer: how to rasterize the triangles into pixels.
  - Optional if no special rasterizer info is needed. Default to 0 will to create CCW backface-culled filled geometry with no depth clamp or bias.
  - cullMode: Back (default), None, Front
  - flags: IsCW (1), IsWireframeExt (2), EnableDepthClamp (4), EnableDepthBias (8).
    - IsWireframeExt requires the Wireframe feature.
  - depthBiasClamp, depthBiasConstantFactor, depthBiasSlopeFactor all define depthBias properties that only do something if enableDepthBias is on. depthBiasClamp needs enableDepthClamp as well.
- depthStencil: how to handle depth and stencil operations.
  - Optional if no special depth stencil is needed. Default to no depth or stencil operations.
  - flags: DepthTest (1), DepthWriteBit (2), StencilTest (4).
    - For DepthWrite (3), both DepthTest and DepthWriteBit are set.
  - depthCompare, stencilCompare: compare operations for depth and stencil.
    - Gt (default), Geq, Eq, Neq, Leq, Lt, Always, Never.
  - stencilFail, stencilPass, stencilDepthFail: operations for when a stencil event occurs (fail, pass, depthFail).
    - Keep, Zero, Replace, IncClamp, DecClamp, Invert, IncWrap, DecWrap.
  - stencilReadMask, stencilWriteMask: what value the stencil is compared to when reading or writing.
- blendState: how to handle blend operations.
  - Optional if no special blend state is needed. Default to writeMask on (see enable).
  - enable: whether or not to enable the blend state. If this is disabled then all attachments that are used for the pipeline will have the entire write mask enabled and blending disabled.
  - allowIndependentBlend: if disabled only reads from attachments[0], writeMask[0] and renderTargetMask & 1.
  - renderTargetMask: Bool[8] (U8) of which attachments have blend enabled.
  - logicOpExt (default = off): if the logicOp feature is enabled allows to define the logic op the blend will perform.
    - Off, Clear, Set, Copy, CopyInvert, None, Invert, And, Nand, Or, Nor, Xor, Equiv, AndReverse, AndInvert, OrReverse, OrInvert.
  - writeMask[16]: EWriteMask mask of which channel writes are enabled for write (R: 1, G: 2, B: 4, A: 8). Can also be RGBA, RGB, RG.
  - attachments[16]: blend information about each state.
    - srcBlend, dstBlend, srcBlendAlpha, dstBlendAlpha: what value to blend.
      - Zero, One, SrcColor, InvSrcColor, DstColor, InvDstColor, SrcAlpha, InvSrcAlpha, DstAlpha, InvDstAlpha, BlendFactor, InvBlendFactor, AlphaFactor, InvAlphaFactor, SrcAlphaSat.
      - If dualSrcBlend feature is enabled: Src1ColorExt, Src1AlphaExt, InvSrc1ColorExt, InvSrc1AlphaExt.
    - blendOp, blendOpAlpha: what operation to blend with.
      - Add, Subtract, ReverseSubtract, Min, Max.
- msaa: multi sample count.
  - Optional if no special msaa settings are needed. Defaults to 1.
  - 1 and 4 are always supported (though 4 is slower and needs special care).
  - 2 and 8 aren't always supported, so make sure to query it and/or fallback to 1 or 4 if not present. EGraphicsDataTypes of the device capabilities lists this.
  - See Features/MSAA for more info.
- topologyMode: type of mesh topology.
  - Defaults to TriangleList if not specified.
  - TriangleList, TriangleStrip, LineList, LineStrip, PointList, TriangleListAdj, TriangleStripAdj, LineListAdj, LineStripAdj.
- patchControlPoints: Defines the number of tessellation points (max 32).
- stageCount: how many shader stages are available.
- Using DirectRendering:
  - If DirectRendering is enabled, a simpler way of creating can be used to aid porting and simplify development for desktop.
  - attachmentCountExt: how many render targets should be used.
  - attachmentFormatsExt[i < attachmentCountExt]: the ETextureFormatId of the format. Needs to match the render target's exactly (BGRA8 doesn't match an RGBA8 pipeline!).
  - depthFormatExt: depth format of the depth buffer: None, D16, D32, D32S8Ext, D24S8Ext, S8Ext.
- **TODO**: Not using DirectRendering:
  - If DirectRendering is not supported or the developer doesn't want to use it; a unified mobile + desktop architecture can be used. However; generally desktop techniques don't lend themselves well for mobile techniques and vice versa. So it's still recommended to implement two separate rendering backends on mobile.
  - **TODO**: renderPass:
  - **TODO**: subPass:

#### PipelineStages

A pipeline stage is simply a Buffer and an EPipelineStage. The Buffer is in the format declared in "Shader binary types" and EPipelineStage can be Vertex, Pixel, Compute, GeometryExt, HullExt or DomainExt. GeometryExt is enabled by the GeometryShader feature.

### PipelineRaytracingInfo

The pipeline raytracing info struct contains two types of members; post init and pre init members. Pre init has to be provided before it can be constructed and post init is the data that represents the fully initialized pipeline.

- Post construction (available after createRaytracingPipelinesExt):
  - binaries: List of all the binaries that are used by the pipeline (stages can point to the same binaries, to reduce compilation time).
  - groups: List of all of the hit groups and the stages they point to.
  - entrypoints: What entrypoint in the binary represents the stage at index i.
  - shaderBindingTable: Implementation dependent shader binding table. As long as it aligns with the groupId specified in the PipelineRaytracingInfo->PipelineStages section in this document.
  - sbtOffset: Offset into the SBT (shader binding table). This is if multiple raytracing pipelines are initialized together, because only a single SBT is created per createRaytracingPipelinesExt. sbtOffset will also keep alignment in mind.
  - raygenCount, missCount, callableCount: Count per stage, useful to know what ids are valid miss/raygen or callable shaders.
- Pre construction (supply before createRaytracingPipelinesExt):
  - flags:
    - SkipTriangles/SkipAABBs: Triangle or AABB primitives are skipped for this raytracing pipeline.
    - NoNull(AnyHit/ClosestHit/Miss/Intersection): (One of) These shaders aren't allowed to be null for both validation and linking reasons.
  - maxPayloadSize: 4-byte aligned payload size (>0 and <=32). This must be the max of all payload sizes used in the raytracing pipeline.
  - maxAttributeSize: 4-byte aligned attribute size for intersection shaders (>=8 and <=32). Must be the max of all intersection attribute sizes. If intersection shaders aren't used, this should be 8.
  - maxRecursionDepth: 1 or 2. 1 indicates having no further traces in the hit/miss shader while 2 indicates having only 1 nested trace in hit/miss shader. For deeper recursions, use a for loop to handle each bounce manually.
  - stageCount/binaryCount/groupCount: How many stages from the 'stages'/'binaries'/'groups' array belong to this pipeline stage. Post init this will be equal to pipeline->stages.length, binaries.length and groups.length respectively.

#### PipelineStages

A pipeline stage is simply a binary id and an EPipelineStage. binaryId points to a valid id of the raytracing pipeline, but can be U32_MAX for miss shaders if NoNullMiss isn't set. can be RaygenExt, CallableExt, MissExt, ClosestHitExt, AnyHitExt or IntersectionExt. After construction, the pipeline stage contains a "localShaderId" and "groupId". These are used to identify miss/raygen and callable shaders and the order they are in is predictable:

- All hit groups have localId 0->groupCount in the exact order that they were registered and groupId 0 -> groupCount.
- All miss shaders have localId 0->count(stages, EPipelineStage_MissExt) and groupId of groupCount->groupCount+missShaders.
- All raygen shaders have localId 0->count(stages, EPipelineStage_RaygenExt) and groupId of groupCount+missShaders->groupCount+missShaders+raygenShaders.
- All callable shaders have localId 0->count(stages, EPipelineStage_CallableExt) and groupId of groupCount+missShaders+raygenShaders->
  groupCount+missShaders+raygenShaders+callableShaders.

The groupId is used to determine where in the shader binding table it is located. This is only used internally. Miss shader localId / callable shader localId and raygen shader localId are all useful for knowing which shader to execute.

#### Compilation / binaries

Compilation spits out a single binary with HLSL, which means that only a single compile should be sufficient if all entrypoints are in a single file. The entrypoint names of them are maintained and have to be specified if it's not "main" (otherwise it's safe to avoid the entrypoint array or a single CharString entry).

### Compute example

```c
SHFile tempShader = ...;        //SHFile: Load from virtual file or hardcode.
CharString name = CharString_createRefCStrConst("Test compute pipeline");
CharString entrypoint = CharString_createRefCStrConst("main");

U32 entryId = GraphicsDeviceRef_getFirstShaderEntry(
	device,
	&tempShader,
	&entrypoint,
	NULL,                       //Defines ([ key, value ][], NULL = none)
	NULL,                       //Uniforms ([ name, value ][], NULL = none), each value compared as the uniform's type
	ESHExtension_None,          //Extensions to disallow
	ESHExtension_None           //Extensions to require
);

gotoIfError3(clean, GraphicsDeviceRef_createPipelineCompute(
	device, &tempShader, &name, entryId, EPipelineFlags_None, NULL, &computeShaders, e_rr
));

SHFile_free(&tempShader, alloc);
```

Create pipelines will take ownership of the buffers referenced in computeBinaries and it will therefore free the list (if unmanaged). If the buffers are managed memory (e.g. created with Buffer_createCopy or Buffer_createUninitializedBytes that use the allocator) then the Pipeline object will safely delete it. This is why the tempShader is set to null after (the list is a ref, so doesn't need to be). In clean, this temp buffer gets deleted, just in case the createPipelines fails. Using virtual files for this is recommend, as they'll already be present in memory and our ref will be available for the lifetime of our app. If it's a ref that doesn't always stay active, be sure to manually copy the buffers to avoid referencing deleted memory.

It is recommended to generate all pipelines that are needed in this one call at startup, to avoid stuttering at runtime.

### Graphics example

```c
ListSHFile tempShaders = ...;       //SHFile: Load from virtual file or hardcode.

//Define the entrypoints

U32 mainVSDepth = GraphicsDeviceRef_getFirstShaderEntry(...);       //Check the compute example for more
U32 mainPS = GraphicsDeviceRef_getFirstShaderEntry(...);

PipelineStage stage[2] = {
	(PipelineStage) { .binaryId = mainVSDepth, .shFileId = 1 },     //tempShaders[1] contains mainVSDepth entrypoint
	(PipelineStage) { .binaryId = mainPS, .shFileId = 0 }           //tempShaders[0] contains mainPS entrypoint
};

ListPipelineStage stageInfos = (ListPipelineStage) { 0 };
gotoIfError3(clean, ListPipelineStage_createRefConst(stage, sizeof(stage) / sizeof(stage[0]), &stageInfos, e_rr));

//Define all pipelines.
//These pipelines require the graphics feature DirectRendering and will error otherwise!
//Otherwise .attachmentCountExt, .attachmentFormatsExt and/or .depthStencilFormat
//  need to be replaced with .renderPass = renderPass and/or .subPass = subPassId.

PipelineGraphicsInfo info = (PipelineGraphicsInfo) {
	.stageCount = 2,
	.attachmentCountExt = 1,
	.attachmentFormatsExt = { ETextureFormat_BGRA8 }
};

//Create pipelines

CharString name = CharString_createRefCStrConst("Test graphics pipeline");

gotoIfError3(clean, GraphicsDeviceRef_createPipelineGraphics(
	device, &tempShaders, &stageInfos, &info, &name, EPipelineFlags_None, NULL, &graphicsShaders, e_rr
));

...;    //Free binaries (tempShaders)
```

Create pipelines will take ownership of the buffers referenced in stages and it will therefore free the list (if unmanaged). If the buffers are managed memory (e.g. created with Buffer_createCopy or Buffer_createUninitializedBytes that use the allocator) then the Pipeline object will safely delete it. This is why the tempShader is set to null after (the list is a ref, so doesn't need to be). In clean, this temp buffer gets deleted, just in case the createPipelines fails. Using virtual files for this is recommend, as they'll already be present in memory and our ref will be available for the lifetime of our app. If it's a ref then the implementation will copy to avoid unsafe behavior.

It is recommended to generate all pipelines that are needed in this one call at startup, to avoid stuttering at runtime. This can be done from a different thread as well, though the implementation is free to delay the wait for finalization (real driver compiles) until it's first use in a command list (e.g. it starts compilation in async).

### Raytracing example

```c
ListSHFile tempShaders = ...;       //SHFile: Load from virtual file or hardcode.

//Define our entrypoints; a single compiled binary with specified entry points.

U32 mainClosestHit = GraphicsDeviceRef_getFirstShaderEntry(...);        //Check the compute example for more
U32 mainMiss = GraphicsDeviceRef_getFirstShaderEntry(...);
U32 mainRaygen = GraphicsDeviceRef_getFirstShaderEntry(...);

PipelineStage stageArr[] = {
	(PipelineStage) { .binaryId = mainClosestHit,   .shFileId = 0 },
	(PipelineStage) { .binaryId = mainMiss,         .shFileId = 0 },
	(PipelineStage) { .binaryId = mainRaygen,       .shFileId = 0 }
};

//Define a hit group

PipelineRaytracingGroup hitArr[] = {
	(PipelineRaytracingGroup) { .closestHit = 0, .anyHit = U32_MAX, .intersection = U32_MAX }
};

//Define the pipeline that links these together as one.
//We can link multiple at the same time.
//All ids (in hitArr, stageArr) are relative to the stage itself (no global binary id).

U64 entrypointCount = sizeof(stageArr) / sizeof(stageArr[0]);
U64 hitCount = sizeof(hitArr) / sizeof(hitArr[0]);

PipelineRaytracingInfo info = (PipelineRaytracingInfo) {
	.flags = (U8) EPipelineRaytracingFlags_DefaultStrict,
	.maxRecursionDepth = 1
};

//Turn into lists

ListPipelineStage stages = (ListPipelineStage) { 0 };
ListPipelineRaytracingGroup hitGroups = (ListPipelineRaytracingGroup) { 0 };

gotoIfError3(clean, ListPipelineStage_createRefConst(stageArr, entrypointCount, &stages, e_rr));
gotoIfError3(clean, ListPipelineRaytracingGroup_createRefConst(hitArr, hitCount, &hitGroups, e_rr));

//Finalize into pipeline

const CharString rtName = CharString_createRefCStrConst("Raytracing pipeline test");

gotoIfError3(clean, GraphicsDeviceRef_createPipelineRaytracingExt(
	device,
	&stages,
	&tempShaders,
	&hitGroups,
	&info,
	&rtName,
	EPipelineFlags_None,
	NULL,
	&raytracingShaders,
	e_rr
));

...;    //Free binaries (tempShaders)
```

## Shader binary types

In OxC3 graphics, either the application or the OxC3 baker (or the OxC3 compiler) is responsible for compiling and providing binaries in the right formats. According to OxC3 graphics, the shaders are just a Buffer that contain an oiSH file. This oiSH file should include one of the following compile types:

- Direct3D12: DXIL (binary).
- Vulkan: SPIR-V (binary).
  - HLSL Entrypoint needs to be remapped to main, except for raytracing shaders.
- Metal: MSL (UTF8 text).
- WebGPU: WGSL (UTF8 text).

With the following limitations:

- The resources require bindless to function, so shaders should use this as well. When using resources, resources.hlsl has to be included (the compiler automatically includes it). This file can be found in inc/shader_compiler/shaders.
  - types.hlsl also defines all HLSL types as OxC3 types, to ensure it could be cross compiled to GLSL in the future (since GLSL has some features that HLSL might not support). Using these predefined types are fully optional if HLSL is the final target (Vulkan + D3D12), though it is recommended to use them to avoid getting stuck to one shading language.

The OxC3 baker will (if used) convert HLSL to SPIR-V, DXIL, MSL or WGSL depending on which API is currently used. It can provide this as a pre-baked binary too (.oiSH Oxsomi SHader). The pre-baked binary contains all 4 formats to ensure it can be loaded on any platform. But the baker will only include the one relevant to the current API to prevent bloating.

When using the baker, the binaries can simply be loaded using the oiCS helper functions and passed to the pipeline creation, as they will only contain one binary.

**TODO: The baker currently doesn't include this functionality just yet. Currently, compile.bat and compile_debug.bat are used to compile shaders. **

## DeviceBuffer

### Summary

A DeviceBuffer is a buffer partially or fully located on the device (such as a GPU). A device buffer defines the usage for various purposes such as; a vertex buffer, index buffer, indirect arguments buffer, shader read/write and if it is allocated on the CPU and accessible by the device or fully on the device (with potential access from the CPU). It also specifies if it should allocate a CPU copy to hold temporary data for future buffer updates.

```c
VertexPosBuffer vertexPos[] = {
	(VertexPosBuffer) { { F32_castF16(-0.5f), F32_castF16(-0.5f) } },
	(VertexPosBuffer) { { F32_castF16(0.5f), F32_castF16(-0.5f) } },
	(VertexPosBuffer) { { F32_castF16(0.5f), F32_castF16(0.5f) } },
	(VertexPosBuffer) { { F32_castF16(-0.5f), F32_castF16(0.5f) } }
};

Buffer vertexData = Buffer_createRefConst(vertexPos, sizeof(vertexPos));
CharString name = CharString_createRefCStrConst("Vertex position buffer");
gotoIfError3(clean, GraphicsDeviceRef_createBufferData(
	device, EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None, NULL, &name, &vertexData, &vertexBuffers[0], e_rr
));
```

### Properties

- resource: the GraphicsResource it inherits from.
- usage:
  - Vertex (use as vertex buffer).
  - Index (use as index buffer).
  - Indirect (use for indirect draw calls).
  - Raytracing related:
    - ScratchExt (used internally for scratch buffers for raytracing).
    - ASExt (used internally for creation of acceleration structures).
    - ReadASExt (If the acceleration structure needs to be able to read the vertex/index buffer).
    - SBTExt (used internally for shader binding table creation).
- isPending(FullCopy): Information about if any data is pending for the next submit and if the entire resource is pending.
- isFirstFrame: If the resource was already uploaded before.
- length: Length of the buffer. This is exactly what was asked for: it is the length of the upload and of every region taken from the resource. The BACKEND allocation is padded up to a multiple of 4 and a ByteAddressBuffer view that reaches the end of the resource is rounded up to match, because a raw view is word addressed (a D3D12 raw view takes its first element and its count in 4 byte units) and a resource whose length stops inside a word would otherwise end in bytes no shader could read.
- cpuData: If CPUBacked stores the CPU copy for the resource or temporary data for the next submit to copy CPU data to the real resource.
- cpuStream: The upload source when it isn't cpuData; see createBufferStream below. NULL leaves cpuData as the source.
- keepStream: If the stream survives the upload that consumed it. Off (the default), it is dropped the same way cpuData is.
- pendingChanges: `[U64 startRange, U64 endRange][]` list of marked regions for copy.
- readHandle, writeHandle: Places where the resource can be accessed on the GPU side. If a shader uses the writeHandle in a shader it has to transition the resource (or the subresource) to write state before it is accessed as such (at the relevant shader stage); same with the readHandle (but read state). If you're only reading/writing from a part of a resource it is preferred to only transition part of the resource. This will signal the implementation that other parts of the resource aren't in use. Which could lead to more efficient resource updates for example. Imagine streaming in/out meshes from a single buffer; only meshes that are in use need to be updated with the staging buffer, while others could be directly copied to GPU visible memory if available (ReBAR, shared mem, cpu visible, etc.). It could also reduce decompression/compression time occurring on the GPU due to changing the entire resource to write instead of readonly (with subresources this could be eased depending on the driver).
- lock: Multi-threading helper. A buffer gets locked when it's being modified or used by the CPU while recording. For example DeviceBufferRef_markDirty will require a lock and GraphicsDeviceRef_submitCommands will too. So markDirty has to finish before or after the submitCommands is done.

### Functions

- `Bool DeviceBufferRef_markDirty(DeviceBufferRef *buffer, U64 offset, U64 count, Error *e_rr)` marks part or the entire resource dirty (count 0 = rest of the buffer starting at offset). This means that next commit the implementation will decide on how to copy to the resource in an efficient way. For example if the resource isn't in flight and ReBAR is turned on or shared memory is in use then it can directly copy to CPU accessible memory. Otherwise it might have to use a copy queue or something similar. The region is merged with any other pending region 256 bytes on either side to avoid lots of fragmented copies; a stream source whose block is larger says so through Stream_setBlock and the merge uses that instead, since a source that decodes per chunk cannot serve half a chunk. Please make sure to only call this when necessary as this might cause extra allocations or copies to a RingBuffer; a good strategy (if the buffer changes each frame) might be to make the buffer 3x as big as necessary and index based on frameId % 3 and make the buffer CPUAllocated to allow direct writes always and then copy from this buffer only when needed. The framework will try to optimize these copies as much as possible (to avoid having to do that manually), but more work might be needed from the developers using it instead. A HostMemory buffer keeps no source after its first upload, so a mark on it is refused.

- `const U8 *DeviceBufferRef_hostMemory(const DeviceBufferRef *buffer)` is the CPU's read only view of a HostMemoryRead buffer's bytes and `U8 *DeviceBufferRef_hostMemoryWritable(DeviceBufferRef *buffer)` its owner's writable one, valid while the buffer lives. Both return NULL for NULL, for any other buffer and for one marked hostUncached. C++: `DeviceBuffer::hostMemory()` and `hostMemoryWritable()`.

- `Bool GraphicsDeviceRef_createBufferStream(GraphicsDeviceRef *dev, EDeviceBufferUsage usage, EGraphicsResourceFlag flags, DescriptorTableRef *bindlessDescriptorTable, const CharString *name, StreamRef *stream, U64 size, Bool keepSource, DeviceBufferRef **buf, Error *e_rr)` creates a buffer whose upload SOURCE is a stream rather than bytes the caller already holds. Every dirty range is read out of the stream at flush, straight into mapped memory or into staging, so the bytes never exist on the host as a whole: a file backed buffer is uploaded without the file ever being resident, and an archive or encryption stream decodes into the destination rather than into a buffer that is then copied. `size` is what the resource will be, which the caller knows from the stream's own header; this does not read the stream to find out. A reference is taken on the stream and dropped with the buffer. CPUBacked is refused, since that flag means a host copy to read BACK into, which is the opposite of what a stream source is for. `keepSource` holds the stream past the upload so ranges can be updated from it later; without it the stream is released the moment the upload has consumed it, the same bargain cpuData has, since holding one holds a file descriptor or a cipher context for the life of the resource. Once it is gone, markDirty refuses a range again. A HostMemory buffer refuses `keepSource`. A range is read on the calling thread unless a queue was lent with `GraphicsDeviceRef_submitCommandsJob`, the stream declares `EStreamType_ConcurrentRead` and the read is large enough to be worth splitting; the split lands on the stream's block, since a source that decodes per chunk cannot be cut inside one.

### Used functions and obtained

- Obtained through createBuffer, createBufferData and createBufferStream from GraphicsDeviceRef.
- Used in DeviceBufferRef's markDirty, as vertex/index/indirect buffer for commands such as draw/drawIndirect/drawIndirectCountExt, shaders if the resource is readable/writable (through transitions), copy and clear buffer operations.

## Features

### MSAA

MSAA can be enabled by making sure all pipelines for MSAA targets have PipelineGraphicsInfo::msaa set to something that's not EMSAASamples_Off. This setting needs to match 1:1 with the MSAA setting passed to render target(s) and depth stencil(s). PipelineGraphicsInfo::msaaMinSampleShading can be set to a non zero value to indicate [sample shading](https://registry.khronos.org/vulkan/specs/1.3-extensions/html/vkspec.html#primsrast-sampleshading) should be turned on and to what value (an MSAA feature to make texture detail anti alias better).

If MSAA is enabled for the current target, a resolve image can be passed in the attachmentInfo.resolveImage and resolveRange passed to startRenderExt. This can directly resolve the MSAA texture to a render target, swapchain or depth stencil. attachmentInfo.resolveMode can be used to change it from averaging all samples to EMSAAResolveMode_Min/Max.

A depth stencil resolves through DepthStencilAttachmentInfo::resolveImage with depthStencilResolve set to EMSAAResolveMode_Min or EMSAAResolveMode_Max; startRenderExt refuses Average there, since averaging depth isn't something an implementation has to support. Known driver defect: one mobile Vulkan driver binds a depth stencil resolve target to the first of Min and Max it is resolved with and applies that mode to every later Min or Max resolve into it, so on an affected driver resolve the two modes into separate depth stencils. The same vendor's D3D12 driver is unaffected.

### Raytracing

Raytracing enables the creation of acceleration structures that are usable by the underlying API; either as a hardware or software layer.

Raytracing has two modes:

- Inline raytracing (RayQuery); this can be invoked from any shader and has more flexibility. This is available on some mobile devices and certain desktop GPUs, so check the RayQuery feature bit.
- Raytracing pipelines (RayPipeline); old pipeline which may or may not be more efficient because of certain features such as intersection or anyHit shaders or micromaps. Also makes porting from older raytracing implementations easier.

In both of these modes, EGraphicsFeatures_Raytracing will be set and that means that BLASes/TLASes can be created.

#### DeviceData

Device data is a subarea of a buffer; it contains the reference to the buffer resource, an offset and length (U64s).

#### RTAS

Contains the following properties:

- device: the device that the AS was created on. An AS is only compatible with other ASes that are from the same device.
- isCompleted: this is set when the BLAS has been signaled as fully built. For example when buildBLASExt has been called or when the first submitCommands has been triggered since it has been queued.
- flagsExt: TLAS specific flags (ETLASFlag, read through `TLAS_hasFlag`). A BLAS keeps its flags per geometry instead (EBLASGeometryFlag in `BLASGeometry::flags`).
- asConstructionType: the BLAS or TLAS specific construction type.
- scratchBuffer: temporary data that is only available until the AS has been created and the frame has been completed on the CPU.
- asBuffer: the buffer resource that represents this acceleration structure. Compaction REPLACES this, which is why it also changes the structure's device address.
- isCompacted: set once compaction has run, or once the driver reported no saving. A compacted structure is never copied twice. The rest of the compaction bookkeeping beside it is internal.
- flags:
  - AllowUpdate (0): refitting is allowed. This is a faster way of updating acceleration structures, but at the cost of traversal time. See Refitting below.
  - AllowCompaction (1): compaction is allowed. The flag on its own changes nothing about memory; it makes `CommandListRef_compactBLASExt` legal on the structure, and recording that copy is what reclaims the space.
  - FastTrace (2): optimize trace times over build times / memory.
  - FastBuild (3): optimize build times over trace times / memory.
  - MinimizeMemory (4): optimize memory over trace times / build times.
  - Reserved5 (5): reserved.
  - DisableAutomaticUpdate (6): next submitCommands shouldn't build this acceleration structure. This is useful when the mesh has to be initialized by the GPU using commands first (such as copies, compute or stream out).

##### Refitting

A refit (also called an update) rebuilds an acceleration structure from the one already there instead of from nothing. It is much cheaper than a full build and is what skeletal animation, moving instances and deforming geometry use, at the cost of traversal quality that degrades the further the new data drifts from what the structure was originally built for. Build with `ERTASBuildFlags_AllowUpdate` to allow it.

**A refit is in place and does not produce a new object.** The first build of an AS is a full build; every build recorded after that one refits the same structure from itself, which is what both APIs mean by an update whose source and destination are the same. So the AS, its device address and (for a TLAS) its bindless handle all survive a refit unchanged: nothing that points at it has to be re-pointed, and refitting every frame allocates nothing.

**Compaction is the opposite case.** A refit keeps the address; compaction MOVES the structure and changes it. A refit therefore needs nothing from the TLASes referencing it, while a compaction marks every TLAS that resolved the old address and refuses the submit after the copy until each has been updated. See `CommandListRef_compactBLASExt`.

To refit, change the inputs and record the update again:

- A **BLAS** reads its own position buffer, so rewriting that buffer (and marking it dirty if it is CPUBacked) is the change. Only the vertex data may move; the topology, formats and counts are fixed for the life of the structure, because an update refits an existing structure rather than sizing a new one.
- A **TLAS** takes new instances through `TLASRef_setInstancesExt`, which requires the same instance count it was built with. The upload happens at build time, so setting instances repeatedly before recording an update costs one upload rather than one per call.

A BLAS that was refitted leaves every TLAS over it stale, since an instance caches the bounds of the BLAS it points at, so record the TLAS update in the same submit right after the BLAS one.

There is no way to keep the previous generation of an AS alive while refitting, by design: that used to be the only shape available and it meant every refit both reallocated the whole structure and pinned its predecessor for as long as it lived, so a chain of refits grew memory without bound. Something that genuinely needs last frame's structure (temporal techniques) wants a deliberate copy, not a refit.

#### BLAS

A BLAS is a bottom level acceleration structure; it is the representation of a couple volumes or triangle geometry. It has an acceleration structure built over this geometry to accelerate tracing rays through it. These BLASes are used through a TLAS (top level AS) and can then be accessed in raytracing.

There are two types of BLASes:

- Regular geometry (triangles).
- Procedural geometry (AABBs).

The latter can only be used through intersection shaders, while the former has way better traversal speeds. Procedural geometry is generally super slow and it's generally faster to approximate with triangle geometry.

##### Example: Triangle geometry

```c
BLASGeometry geometry = BLASGeometry_indexed(
	ETextureFormatId_RG16f, 0,              //No pos attrib offset and format is RG16f
	(U16) sizeof(vertexPos[0]),             //Stride is F16[2]
	(DeviceData) {
		.buffer = twm->vertexBuffers[0]     //Entire buffer is accessible
	},
	ETextureFormatId_R16u,                  //Indices are 16-bit
	(DeviceData) {
		.buffer = twm->indexBuffer,
		.len = sizeof(U16) * 6              //Only use sub region
	}
);

geometry.flags = EBLASGeometryFlag_DisableAnyHit;       //No transparency needed, optimize for opaque

//Fast trace & allow compaction
const BLASCreateInfo blasInfo = BLASCreateInfo_single(ERTASBuildFlags_DefaultBLAS, &geometry);

const CharString name = CharString_createRefCStrConst("BLAS");
gotoIfError3(clean, GraphicsDeviceRef_createBLASExt(twm->device, &blasInfo, &name, &twm->blas, e_rr));
```

The example above assumes that there is an index buffer and a position buffer available. Those buffers need to have the ASReadExt buffer usage to be accessible during build time.

Unindexed geometry goes through BLASGeometry_unindexed instead, which drops the index format and buffer arguments. Several geometries (e.g. one per material run) go through BLASCreateInfo_geometries with a ListBLASGeometry.

The geometry flags (EBLASGeometryFlag, per geometry) are the following: EBLASGeometryFlag_AvoidDuplicateAnyHit and EBLASGeometryFlag_DisableAnyHit. This is only relevant for raytracing pipelines and is irrelevant if the TLAS instance itself turns off anyHit.

###### Opacity micromaps (Ext)

BLASGeometry_indexedWithOmmIndicesExt extends the indexed form with a per triangle opacity index buffer, which requires EGraphicsFeatures_RayMicromapOpacity. It is the SPECIAL INDEX form: no micromap object is attached, so every element has to be an EOMMSpecialIndex rather than an index into one. Build the values with EOMMSpecialIndex_pack, since the special indices are negative constants matched against an unsigned element and so depend on the element width (FullyTransparent is 0xFFFF with R16u and 0xFFFFFFFF with R32u).

- FullyTransparent: the triangle is ignored entirely, so the ray passes through it.
- FullyOpaque: the triangle hits without ever running anyHit.
- FullyUnknownTransparent / FullyUnknownOpaque: anyHit decides, the name being the hint for what it usually is.

The index buffer holds exactly one element per TRIANGLE (so indexBuffer length / index stride / 3). R8u, R16u and R32u are all accepted wherever opacity micromaps are.

On Vulkan, opacity micromaps are VK_KHR_opacity_micromap only (together with VK_KHR_device_address_commands and VK_KHR_index_type_uint8, which 8-bit indices need): a device that offers just VK_EXT_opacity_micromap does not get EGraphicsFeatures_RayMicromapOpacity, so neither special indices nor micromap objects are available there.

Two opt-ins outside the BLAS have to line up or the micromap is silently ignored, which looks exactly like a micromap that did nothing:

- The pipeline needs EPipelineRaytracingFlags_AllowOpacityMicromapExt. Both APIs may traverse differently when micromaps are in play, so they make you say so at pipeline creation. D3D12 ignores any micromap otherwise; on Vulkan, tracing a TLAS that holds micromap geometry with a pipeline that didn't opt in is invalid usage (VUID-vkCmdTraceRaysKHR-micromap-11640), so a pipeline that can reach such geometry has to opt in.
- The instance must NOT set ForceDisableAnyHit, and the ray must not use RAY_FLAG_FORCE_OPAQUE. Both mean FORCE_OPAQUE, which makes traversal treat every triangle as opaque and skip the micromap. Note that ETLASInstanceFlag_Default INCLUDES ForceDisableAnyHit, so an instance that wants micromaps has to spell its flags out rather than take the default.

Whether a real micromap object is worth building over special indices is what the EGraphicsFeatures2_RayMicromapOpacityActual capability bit is for; special indices cost nothing either way.

Micromap OBJECTS go through `GraphicsDeviceRef_createOpacityMicromapExt` (see opacity_micromap.h): the create takes an input buffer of packed opacity bits, an entry buffer of `OpacityMicromapEntry` records (dataOffset, subdivisionLevel, format) and the usage counts describing them, all needing EDeviceBufferUsage_ASReadExt. Input and entry buffers must sit at 128 byte aligned addresses on both APIs (on Vulkan VUID-vkCmdBuildAccelerationStructuresKHR-micromap-11552, validated at create); OxC3's own ASRead allocations satisfy that, and on D3D12 SDK versions whose debug layer wrongly enforces 256 (stable before 620, preview before 722) the allocation floor stays 256 so validation runs clean. The build is recorded with `CommandListRef_updateOmmExt`, which must precede any BLAS build that links the micromap; recording it again after it completed is a no-op, since micromaps have no update mode. A BLAS links one through `BLASGeometry_indexedWithOmmExt`, whose OMM index buffer then holds ENTRY indices (special values still allowed per triangle) instead of only special values. On both APIs an OMM array is itself an acceleration structure: D3D12 builds it with the ordinary AS build call, and Vulkan creates it with `vkCreateAccelerationStructure2KHR` (from VK_KHR_device_address_commands, which VK_KHR_opacity_micromap depends on) and builds it through `vkCmdBuildAccelerationStructuresKHR` with a single micromap geometry, so its barriers are the ordinary acceleration structure build ones.

In a shader, micromaps are traced with the ray flag RAY_FLAG_FORCE_OMM_2_STATE under the RayMicromapOpacity extension (SM6.9); a ray query also names RAYQUERY_FLAG_ALLOW_OPACITY_MICROMAPS as its second template argument, as in `RayQuery<RAY_FLAG_FORCE_OMM_2_STATE, RAYQUERY_FLAG_ALLOW_OPACITY_MICROMAPS>`. `extension.RayMicromapOpacity.hlsli` declares what DXC's SPIR-V backend leaves out; on DXIL both of its forms compile to nothing.

- `OXC_ENABLE_OPACITY_MICROMAP();` goes at the top of the body of every entry point that traces against micromap geometry through a ray query, in any stage: raygen and the other raytracing stages, compute, and graphics. VK_KHR_opacity_micromap only lets a ray query reach micromaps from an entry point that carries the OpacityMicromapIdKHR execution mode with a true operand (VUID-vkCmdDispatch-micromap-11636 and its draw and trace siblings), and without it a driver may silently ignore the micromaps instead of failing. The macro attaches that mode to the entry point whose body it is written in, and to no other, so a library holding a raygen with an inline ray query next to a miss and a closest hit marks only the raygen. It has to be named in the entry point itself, not in a helper function the entry calls: from a helper, DXC attaches the mode to whichever entry point of a library it picks rather than the caller. The ray query itself can live in a helper.
- `oxc::EnableOpacityMicromap()` only declares the RayTracingOpacityMicromapKHR and RayTracingOpacityMicromapExecutionModeKHR capabilities with SPV_KHR_opacity_micromap, which the flag needs. The macro calls it, so it is only needed by itself in a shader whose micromap traces all go through a ray pipeline's TraceRay: those need no execution mode, only the AllowOpacityMicromapExt opt in above, which in turn does nothing for a ray query. It can be called once from anywhere, a helper included.

##### Example: Procedural geometry

```c
//Make simple AABB test

F32 aabbBuffer[] = {

	-1, -1, -1,     //min 0
	0, 0, 0,        //max 0

	0, 0, 0,        //min 1
	1, 1, 1         //max 1
};

Buffer aabbData = Buffer_createRefConst(aabbBuffer, sizeof(aabbBuffer));
name = CharString_createRefCStrConst("AABB buffer");
gotoIfError3(clean, GraphicsDeviceRef_createBufferData(
	twm->device,
	EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, NULL,
	name, &aabbData, &twm->aabbs, e_rr
));

gotoIfError3(clean, GraphicsDeviceRef_createBLASProceduralExt(
	twm->device,
	ERTASBuildFlags_DefaultBLAS,
	EBLASGeometryFlag_DisableAnyHit,
	sizeof(F32) * 3 * 2,
	0,
	(DeviceData) { .buffer = twm->aabbs },
	CharString_createRefCStrConst("Test BLAS AABB"),
	&twm->blasAABB,
	e_rr
));
```

In the example above, two AABBs are created from a buffer.

##### Properties

- base: RTAS standardizes BLAS and TLAS a little bit.
- name: the debug name of the BLAS.
- Depending on base.asConstructionType: (Geometry, AABB, Serialized):
  - EBLASConstructionType_AABB:
    - aabbStride, aabbOffset (U32): the stride of the AABB buffer and the offset to encounter the first AABB. E.g. struct: F32x3 min, max at offset + stride * i. The stride has to be 8-byte aligned.
    - aabbBuffer: DeviceData pointing to the U8[aabbStride].
  - EBLASConstructionType_Serialized
    - cpuData: contains a serialized version of the BLAS. Might become invalidated because of a driver update.
  - EBLASConstructionType_Geometry: a `ListBLASGeometry geometries` (owned by the BLAS, copied from the create info); each BLASGeometry has:
    - positionFormatId: RGBA16f, RGBA32f, RGBA16s, RG16f, RG32f, RG16s. What kind of format the position itself is stored in.
    - indexFormatId: R16u, R32u or Undefined. The index format; if undefined, the mesh is unindexed.
    - positionBufferStride: >0 and <=2048. The stride between each vertex. It is more optimal to only have positions in this buffer, so building won't waste time looking at other data. This is generally the case for normal mobile rendering as well (or visibility buffer approaches). This stride needs to be a multiple of 2 (if 16-bit formats are used) or 4 (if 32-bit formats are used).
    - positionOffset: offset in the vertex to point to the position. Needs to be less than positionBufferStride (including the position itself).
    - indexBuffer, positionBuffer: DeviceData pointing to the vertex and index buffers.
- One BLAS holds at most BLAS_MAX_PRIMITIVES (16Mi - 1) triangles or AABBs, summed over all its geometries, on every device and API: the minimum OxC3 requires of a device (see graphics_spec.md), so a BLAS that creates on one device creates on all of them. A larger mesh is split into several BLASes, each its own TLAS instance; more geometries in one BLAS don't lift the limit.
- The acceleration structure and its scratch are each one buffer, so they are also capped by maxBufferSize and maxAllocationSize, and how many bytes a primitive costs differs per driver. Under BLAS_MAX_PRIMITIVES a BLAS can still be too big for the device. The sizes the driver reports are checked right after its query, so the BLAS, TLAS and opacity micromap creates and getBLASSizesExt refuse a structure or scratch past either limit (Error_outOfBounds) before anything is allocated.

##### Querying the size: getBLASSizesExt

`GraphicsDeviceRef_getBLASSizesExt(dev, &info, &asSize, &scratchSize, e_rr)` returns the size of the acceleration structure buffer and of the build scratch that createBLASExt would allocate for the same BLASCreateInfo, without allocating either. With ERTASBuildFlags_AllowUpdate the scratch is the larger of the build and refit scratch. The info is validated like create, so the geometry buffers have to exist already; their contents aren't read. The sizes are before compaction.

A caller that has to stay under maxBufferSize can query the sizes of a candidate chunk of geometry and lower it until the query stops refusing it.

##### Providing the scratch: BLASCreateInfo::scratchBuffer

`BLASCreateInfo::scratchBuffer` lets the caller provide the build scratch; NULL keeps the default of one scratch buffer per BLAS. A provided buffer must be created on the same device with usage EDeviceBufferUsage_ScratchExt, have a 256 byte aligned device address, and be at least the scratch size getBLASSizesExt reports for the same create info (with AllowUpdate that size covers refits too). The whole buffer is used from offset 0. The BLAS keeps a reference until its build has run, or for its whole lifetime with AllowUpdate since every refit reuses it, and never frees it.

Any number of BLASes may share one buffer, in one scope or across submits: their builds are serialized by a barrier on the scratch buffer. Sharing one buffer sized to the largest build turns peak scratch memory from the sum of all builds into the largest single one. The TLAS still allocates its own scratch.

##### Used functions and obtained

- Obtained through createBLASProceduralExt and createBLASExt (via a BLASCreateInfo) from GraphicsDeviceRef.
- Sized up front through getBLASSizesExt.
- `createBLASFromCacheExt` / `createTLASFromCacheExt` (serialized AS) are only commented-out TODO stubs in the headers; there is no caching of built structures yet.
- `GraphicsDeviceRef_prepareCompactBLAS` (`src/graphics/generic/device_internal.h`) is internal to `CommandListRef_compactBLASExt` (it reports whether anything needs recording); call the latter.
- Used in TLAS creation and can be copied to/from the CPU.

#### TLAS

A TLAS is a top level acceleration structure; it is the representation of a couple instances of triangle geometry or procedural geometry (a scene). It has an acceleration structure built over these instances to accelerate tracing rays through it. BLASes (Bottom level acceleration structures) are used through a TLAS (top level AS) and can be accessed in raytracing.

A TLAS can be initialized through two different methods:

- CPU-side (Might introduce a temporary staging resource or ring buffer).
- GPU side by an already initialized GPU resource.

##### Example: Static instances

```c
TLASInstance instances[1] = {
	(TLASInstance) {
		.transform = {
			{ 1, 0, 0, 0 },
			{ 0, 1, 0, 0 },
			{ 0, 0, 1, 0 }
		},
		.data = (TLASInstanceData) {
			.blasCpu = twm->blas,
			.instanceId24_mask8 = ((U32) 0xFF << 24),
			.sbtOffset24_flags8 = (ETLASInstanceFlag_Default << 24) | 0 //Hit index 0
		}
	}
};

ListTLASInstance instanceList = (ListTLASInstance) { 0 };
gotoIfError3(clean, ListTLASInstance_createRefConst(
	instances, sizeof(instances) / sizeof(instances[0]), &instanceList, e_rr
));

gotoIfError3(clean, GraphicsDeviceRef_createTLASExt(
	twm->device,
	ERTASBuildFlags_DefaultTLAS,
	NULL,
	instanceList,
	false,              //disallowBindlessDescriptor
	NULL,               //bindlessDescriptorTable; NULL = device's default bindless table
	CharString_createRefCStrConst("Test TLAS"),
	&twm->tlas,
	e_rr
));
```

For GPU construction, the same can be done and has to follow the exact struct; except blasCpu will become the address of the BLAS on the GPU.

##### Properties

- base: RTAS standardizes BLAS and TLAS a little bit. TLAS specific state lives in `base.flagsExt` as ETLASFlag, read through `TLAS_hasFlag`:
  - UseDeviceMemory: the instances came from GPU memory rather than from a temporary CPU visible buffer.
  - DisallowBindlessDescriptor: no bindless descriptor was allocated, so the TLAS cannot be reached from a shader.
  - BlasDataAccessKnown / BlasDataAccessAll: cached at create, whether every visible instance's BLAS allows ray triangle position fetch. Only knowable for CPU side instances, so Known stays unset for device built and serialized TLASes.
  - InstancesDirty: `TLASRef_setInstancesExt` has supplied new instances that the next build has yet to upload.
- handle: Descriptor index of the acceleration structure.
- Depending on UseDeviceMemory and base.asConstructionType: (Instances, Serialized):
  - ETLASConstructionType_Serialized:
    - Buffer cpuData: Indicates cpu memory that represents the TLAS. Might become invalidated because of a driver update.
  - UseDeviceMemory:
    - deviceData: Represents the resource range that holds the TLASInstance[] on the GPU.
  - else
    - cpuInstances: List of TLASInstance.

##### Instance transform

`transform` is a `TLASTransform`, a 3x4 affine transform for column vectors: `[row][column]`, with the translation in column 3, so row i is the output component i of `(point, 1)`.
`F32x4x4` is the row vector form, with the translation in row 3 (see `types/math/mat.h`), and it uploads as is.
`F32x4x4_toTLASTransform(m, result)` and `TLASTransform_toF32x4x4(t)` convert between the two, a transpose; the C++ layer exposes them as `Tlas::transformFromMatrix` and `Tlas::matrixFromTransform`.
The 3x4 has an implied last row `(0, 0, 0, 1)`, so converting to it drops the last column of the matrix; a matrix that is not affine comes back affine.

##### Instance data

Instance data contains the information that describes everything besides the transform to the acceleration structure:

- instanceId24_mask8: Low 24 bits contain the InstanceID() intrinsic while the high 8 bits are the mask, useful for masking out certain objects when tracing rays.
- sbtOffset24_flags8: Low 24 bits contain the shader binding table offset (hit shader id), while the high 8 bits contain the instance flags.
- blasCpu or blasDeviceAddress.
  - blasCpu is a BLASRef* used only when the TLAS is created from the CPU.
  - blasDeviceAddress is a U64 that is the GPU buffer address when the TLAS is created from the GPU.
  - If this parameter is NULL or 0, it indicates the instance should be hidden.

###### Instance flags

The instance flags are identical to both DXR and VkRT:

- DisableCulling (0): Don't listen to the back/front face culling flags of TraceRay.
- CCW (1): Counter clockwise winding order.
- ForceDisableAnyHit (2): Never run any hit. This is FORCE_OPAQUE on both APIs, so it also turns off opacity micromaps for the instance; it is part of ETLASInstanceFlag_Default.
- ForceEnableAnyHit (3): Always run any hit.

##### Used functions and obtained

- Obtained through createTLASExt and createTLASDeviceExt from GraphicsDeviceRef.
- Accessible from TraceRay/traceRayEXT only through the handle.

## Commands

### Summary

Command lists store the commands referenced in the next section. These are virtual commands; they approximately map to the underlying API. If the underlying API doesn't support commands, it might have to simulate the behavior with a custom shader (such as creating a mip chain of an image). It is also possible that a command might need certain extensions, without them the command will give an error to prevent it from being inserted into the command list (some unimportant ones such as debugging are safely ignored if not supported instead). These commands are then processed at runtime when they need to. If the command list remains the same, it's the same swapchain (if applicable) and the resources aren't recreated then it can safely be re-used.

Invalid API usage will be attempted to be found out when inserting the command, but this is not always possible.

*Note: A CommandList is only accessible to the thread recording it. Recording calls from another thread are refused without touching the recording, while submit and free wait for it to close, and so does begin, up to its timeout. An open recording can also be handed to another thread (see begin/end).*

### begin/end

To make sure a command list is ready for recording and submission it needs begin and end respectively. Begin has the ability to clear the command list (which is generally desired). However, it's also possible that the command list was closed by one library and then given back to another. In this case, it can safely be re-opened without the clear flag. After ending it, it can be passed to submitCommands. These "commands" are special, as they're not inserted into the command list itself, they just affect the state of the command list. Only one submit is allowed per frame, as it handles synchronization implicitly.

A command list that failed to start a scope, or never closed one, keeps that scope's state until `CommandListRef_clear` or `CommandListRef_begin` with the clear flag drops it; otherwise a later scope is hidden at endScope and its work lost with no error. An invalid list is closed out with end, which refuses it, and begun again with the clear flag. Begin without the flag is refused on an invalid list, since its recording may hold a scope that never closed. When endScope fails the list becomes invalid and keeps the reason: while the thread still holds the list, the calls that refuse it report that error instead of a generic one, and so does submit, until begin drops it. That is how the failure of a C++ `CommandScope` destructor becomes visible, since a destructor can't return it. The destructors of the render and region sub scopes still swallow theirs, so call their `end` when it matters.

`CommandListRef_handOff(commandList, threadId, e_rr)` hands the recording the calling thread holds to the thread `threadId`, which records into it and has to end it, since submit and free wait until it does; `CommandListRef_isRecordingForThread` tells a thread whether it holds it. A handoff is refused while a scope is open, for a thread id of 0 or the caller's own, and from a thread that doesn't hold the recording. The receiver has to learn of the handoff through its own synchronization (started or signalled after it), and then sees everything recorded before it. In C++, `CommandList::record` begins a `CommandRecording` that ends the recording when it goes out of scope; its destructor swallows the error, so call `end` when it matters. A successful `CommandRecording::handOff` empties it, and the receiving thread takes the recording up with `CommandList::adoptRecording`.

### setViewport/(And)Scissor

setViewport and setScissor are used to set viewport and scissor rects respectively. However, since in a lot of cases they are set at the same time, there's also a command that does both at once "setViewportAndScissor".

```c
gotoIfError3(clean, CommandListRef_setViewportAndScissor(
	commandList,
	I32x2_create2(0, 0),    //Offset
	I32x2_create2(0, 0)     //Size
));
```

This has to be called during a render call. Size can also be 0 to indicate full size of render target.

Since this is relative to a render target, it has to be called after binding one. If the next render target bound doesn't change in resolution then this is still valid. The offset + size needs to be inside of the framebuffer's resolution (if size is 0 then it will be stretched to fill the rest of the render target).

### Immediate state: setStencil, setBlendConstants

The stencil reference can be set using the setStencil command.

```c
gotoIfError3(clean, CommandListRef_setStencil(commandList, 0xFF, e_rr));
```

And the blend constants can be set like so:

```c
gotoIfError3(clean, CommandListRef_setBlendConstants(
	commandList, F32x4_create4(1, 0, 0, 1), e_rr
));
```

### clearImage(f/u/i)/clearImages

clearImagef/clearImageu/clearImagei and clearImages are actually the same command. They allow clearing one or multiple images. clearImages should be used whenever possible because it can batch clear commands in a better way. However, it is possible that only one image needs to be cleared and in that case clearImage(f/u/i) are perfectly fine. The f, u and i suffix are to allow clearing uint, int and float targets. In clearImages these are handled manually. The format should match the format of the underlying images. The images passed here are automatically transitioned to the correct state.

```c
gotoIfError3(clean, CommandListRef_clearImagef(
	commandList,                //See "Command list"
	F32x4_create4(1, 0, 0, 1),  //Clear red
	(ImageRange){ 0 },          //Clear layer and level 0
	swapchain,                  //See "Swapchain" or "RenderTexture"
	e_rr
));
```

To clear multiple at once, call clearImages with a `ListClearImageCmd`. ClearImageCmd takes a color, a range and the image ref ptr. It's the same as a single clear image but it allows multiple.

Clear image is only allowed on images which aren't currently bound as a render target. The image is leading in determining the format which will be read out. If you use clearImagef but it's a uint texture then it will bitcast the float color to a uint for you.

Clear image can currently only be called on a Swapchain or RenderTexture object.

### copyImage/copyImageRegions

copyImage and copyImageRegions are actually the same command. They allow copying either one or multiple regions from the same image to another, as long as the two have the same format.

```c
gotoIfError3(clean, CommandListRef_copyImage(
	commandList,
	tw->swapchain,              //src (Swapchain, DepthStencil, RenderTexture)
	tw->renderTextureBackup,    //dst (^)
	(CopyImageRegion) { 0 },    //Copy everything
	e_rr
));
```

Clearing multiple ranges at once can be done by calling copyImageRegions with a ListCopyImageRegion. The src and dst must both be able to contain the pixels copied.

If depth, width or height isn't defined, they are automatically set to res[i] - offset[i].

#### outputRotation

A region can ask for the copied pixels to land rotated, with `outputRotation` set to 0, 1, 2 or 3 for 0, 90, 180 and 270 degrees. Anything above 3 is refused.

Neither API's image copy can express a rotation, so a rotated region is replayed as a dispatch of the device's own copy shader rather than as a transfer. That changes what the command needs:

- A descriptor heap with `maxPushDescriptors >= 2` has to be bound in the scope (`CommandListRef_bindDescriptorHeap`): the replay's two transient descriptors come from that heap's push ring, and the runtime deliberately never binds a heap of its own choosing, because a hidden `SetDescriptorHeaps` is heavy (it can drain the GPU on some drivers). Vulkan needs no heap, but recording is refused on both backends so a command list that records on one records on the other. A bindless app does not need a heap of its own for this: the device's heap reserves a ring (`OXC3_MAX_PUSH_DESCRIPTORS * 64` per frame in flight, also when the device was created from a user supplied bindless layout), so binding `Device::defaultHeap()` explicitly serves the copy, and a scope already running bindless work has that heap current anyway, making the bind free.

The same heap can also hold **bindful descriptor tables**: `GraphicsDeviceRef_create` takes an optional `reservedDescriptors` (a `DescriptorHeapInfo`), extra capacity added on top of what the bindless set consumes, `maxDescriptorTables` included since the default table takes the one the heap starts with. A bindful table created from `Device::defaultHeap()` then lives beside the bindless set, so interleaving bindful and bindless work never switches heaps at all.

- `src` is read through a sampled descriptor and so requires `EGraphicsResourceFlag_ShaderRead`.
- `dst` is written through a storage descriptor and so requires `EGraphicsResourceFlag_ShaderWrite`.

Both are checked when the command is recorded, because neither backend fails usefully afterwards: D3D12 would build a UAV over a resource that never allowed one, and Vulkan cannot create the view at all.

One rotated region puts the *whole* command on that path, so every region in it, rotated or not, is copied by the shader and both images transition to shader read/write instead of transfer. A scope that also uses either image as a transfer or render target therefore needs to be split, the same as for any other conflicting usage.

An unrotated copy is unaffected and stays a plain transfer, needing neither flag.

DepthStencil is only compatible with depth stencil and the formats have to be compatible.

Copy image is only allowed on images which aren't currently bound as a render target or for a different use in this scope.

Copy image (ranges) can currently only be called on a Swapchain, DepthStencil or RenderTexture object.

### copyBuffer/copyBufferRegions

Copies byte ranges from one DeviceBuffer into another, one region or up to 128 at once. A `CopyBufferRegion` is `srcOffset`, `dstOffset` and `length`, all multiples of 4 (WebGPU requires it, so every backend does), every region inside both buffers, and no two regions overlapping in dst.

```c
gotoIfError3(clean, CommandListRef_copyBuffer(
	commandList,
	staging,                                        //src
	pool,                                           //dst
	(CopyBufferRegion) { .srcOffset = 0, .dstOffset = at, .length = bytes },
	e_rr
));
```

src and dst must be different buffers of the command list's device: the command transitions the whole of src for a copy read and the whole of dst for a copy write, and a scope holds one transition per resource, so neither can be used for anything else in that scope (copy within one buffer by way of a second). Acceleration structure buffers are refused; they are compacted or rebuilt, not copied. Like every copy it is refused in a predicated scope.

### setComputePipeline/setGraphicsPipeline/setRaytracingPipeline

The set pipeline command does one of the following; bind a graphics pipeline, raytracing pipeline or a compute pipeline. These pipelines are the only bind points and they're maintained separately. So a bind pipeline of a graphics shader and one of a compute shader don't interfere. This is used before a draw, dispatch or dispatchRaysExt to ensure the shader is used.

```c
gotoIfError3(clean, CommandListRef_setComputePipeline(commandList, compPipeline, e_rr));
gotoIfError3(clean, CommandListRef_setGraphicsPipeline(commandList, gfxPipeline, e_rr));
gotoIfError3(clean, CommandListRef_setRaytracingPipeline(commandList, rtPipeline, e_rr));
```

### draw

The draw command will simply draw the currently bound primitive buffer (optional) with the currently bound graphics pipeline (required). If the primitive buffer is not present, the pipeline is expected to generate the vertices dynamically. It requires a render call to be started (see DirectRendering). It handles both indexed and non indexed draw calls:

```c
//Non indexed draw call
//Can also specify instanceOffset and vertexOffset if drawUnindexedAdv is used

gotoIfError3(clean, CommandListRef_drawUnindexed(commandList, 3, 1, e_rr));

//Indexed draw call
//Can also specify instanceOffset, indexOffset and vertexOffset
//if drawIndexedAdv is used

gotoIfError3(clean, CommandListRef_drawIndexed(commandList, 3, 1, e_rr));
```

When issuing the draw, the state needs to be valid: a render has to be started (render pass or direct rendering), a primitive buffer needs to be bound if relevant, graphics pipeline has to be bound, viewport & scissor has to be set and all relevant transitions need to be done.

- Graphics pipeline needs to be compatible with currently bound render targets; this means the formats specified in graphics pipeline creation need to match the same formats of the render targets.
- States of currently used resources need to be correct. If you write to a resource it needs to be transitioned to write using the transition command and it needs to specify the first shader which *might* read from/write to it. Same is also true when reading from it. The state of these resources stays as it was when transitioned unless the same resource was used in a different explicit or implicit transition. Implicit transitions can be: binding it as a render target, clearing it, copying it or any other command that is specified in this document as transitioning the resource. So this command should only be used if the state of the resource has already changed. So when the same resources are already transitioned to read then they stay that until they're modified by something else. *For writes however, it is **essential** to transition them even if they're in write already. This is to ensure the command that modified the resource is finished before writing again.*
- If the state uses a stencil then it needs to set a stencil ref using CommandListRef_setStencil.
- If the state uses a blend type that uses the blend constants then it has to set the blend constants using CommandListRef_setBlendConstants.

#### Example of a legacy draw call system (Pseudocode)

```c
//Transition all drawn materials to read in scope
//Bind render target(s)
//Bind viewport/scissor
//Bind primitive buffers (allocate all meshes into one buffer for less rebinds)
//Foreach shader:
//  Bind pipeline
//  All draw calls of relevant objects
```

The example above should be fine as long as the draw calls don't need extra synchronization because they write and read from a shared resource. In that case, it would need a transition before drawing the next (and might need to end the scope). However, this transition should only be done for the resources that can be modified from the draw call(s), as long as they're not the currently bound textures. These currently bound textures can't be used in a transition or the shader as a read/write input as well.

To find a more modern way of rendering, check out the multi draw indirect section.

This command is generalized with the `draw` command which takes the `Draw` struct which can issue both indexed an unindexed draw calls (with or without advanced usage).

Primitive buffers should only deviate when necessary. Please try to combine multiple meshes into a single mesh as a suballocation. Example could be counting the vertices and indices, making sure the index type and vertex formats/bindings/attributes are the same and allocating only once. Then when issuing draw calls, the index and vertex offset can be used in the draw command.

#### drawIndirect

Same as draw except the device reads the parameters of the draw from a DeviceBuffer.

- buffer: a buffer with the DrawCallUnindexed or DrawCallIndexed struct(s) depending on the 'indexed' boolean. Buffer needs to enable Indirect usage to be usable by indirect draws.
- bufferOffset: offset into the draw call buffer. Align to 16-byte (unaligned is disallowed).
- (implied) bufferStride: 16 or 32 byte depending on if it's indexed or not.
- drawCalls: how many draw calls are expected to be filled in this buffer. A draw can also set the draw parameters to zero to disable it (instanceCount / index / vertexCount), though for that purpose drawIndirectCountExt is recommended. Make sure the buffer has `U8[bufferStride][maxDrawCalls]` allocated at bufferOffset.
- indexed: if the draw calls are indexed or not. The device can't combine non indexed and indexed draw calls, so if you want to combine them you need to do this as two separate steps.
  - If not indexed; the buffer takes a DrawCallUnindexed struct: U32 vertexCount, instanceCount, vertexOffset, instanceOffset.
  - Otherwise; the buffer takes a DrawCallIndexed struct: U32 indexCount, instanceCount, indexOffset, I32 vertexOffset, U32 instanceOffset, U32 padding[3].

drawIndirect transitions the input buffer to IndirectDraw. This means that the buffer can't also be bound as a Vertex/Index buffer or be used in the shader as a read/write buffer in the same scope. Buffer needs to enable Indirect usage to be usable by indirect draws.

#### drawIndirectCountExt

Same as drawIndirect, except it adds a DeviceBuffer counter which specifies how many active draw calls there are. This is very useful as it allows culling to be done entirely by compute.

- drawCalls now represents 'maxDrawCalls' which limits how many draw calls might be issued by the device.
- countBuffer now represents a U32 in the DeviceBuffer at the offset. Make sure to align 4-byte to satisfy alignment requirements.
- Requires MultiDrawIndirectCount extension.

drawIndirect transitions the input buffer to IndirectDraw. This means that the buffer can't also be bound as a Vertex/Index buffer or be used in the shader as a read/write buffer in the same scope. Buffer needs to enable Indirect usage to be usable by indirect draws.

### setPrimitiveBuffers

Sets the primitive buffers (vertex + index buffer(s)) for use by draw commands such as draw, drawIndirect and drawIndirectCountExt. The buffers need the Vertex and/or Index usage set if they're used for that purpose. In the same scope of the setPrimitiveBuffers it is illegal to transition the subresource(s) back to a different state or to write/read from other sources that use it (check the Scope section of this document). The vertex buffer(s) need to have the same layout as specified in the pipeline and the ranges specified by the draw calls (such as count and offset) need to match up as well.

`vertexOffsets` and `indexOffset` bind each buffer from a byte offset, so several streams or meshes can live in one buffer (a vertex stream per offset, the indices at another). An offset has to be a multiple of 4, the floor WebGPU and Metal hold vertex and index offsets to, and inside its buffer; a slot without a buffer keeps offset 0. All 16 vertex slots are validated and transitioned.

```c
SetPrimitiveBuffersCmd primitiveBuffers = (SetPrimitiveBuffersCmd) {
	.vertexBuffers = { vertexBuffers[0], vertexBuffers[1] },
	.indexBuffer = indexBuffer,
	.vertexOffsets = { 0, 256 },
	.isIndex32Bit = false
};

gotoIfError3(clean, CommandListRef_setPrimitiveBuffers(commandList, primitiveBuffers, e_rr));
```

### dispatch

Dispatch has some of the same requirements as draw calls as it needs a correct state of the resources and needs a compute pipeline bound as well. However, it doesn't need to be in an active render (render pass or direct rendering) and it also doesn't use the viewport/scissor. This makes compute one of the easiest to handle, though transitions are just as important as with graphics shaders (resources need to be transitioned through a scope).

```c
gotoIfError3(clean, CommandListRef_dispatch2D(commandList, tilesX, tilesY, e_rr));
```

dispatch2D, dispatch1D and dispatch3D are the easiest implementations. You dispatch in groups, so it has to be aligned to the thread count of the compute shader. This command is also generalized with the dispatch command which takes in a `Dispatch` struct.

#### dispatchIndirect

Same thing as dispatch, except the device reads from a U32x3 into the DeviceBuffer at the offset and dispatches the groups stored there. Has to be aligned to 16-byte. For 2D dispatches please set z to 1, for 1D set y to 1 as well.

dispatchIndirect transitions the input buffer to IndirectDraw. This means that the buffer can't also be bound as a Vertex/Index buffer or be used in the shader as a read/write buffer in the same scope. Buffer needs to enable Indirect usage to be usable by indirect draws.

### Debug markers

The commands addMarkerDebugExt, startRegionDebugExt and endRegionDebugExt provide debugging information to tools such as RenderDoc, NSight and Pix. They are recorded without a public `DebugMarkers` capability bit; backend emission depends on the available debugging support. A debug region or debug marker has a color and a name. A debug region is like a stack; you can only end the current region and push another region. Every region you start has to be ended in the same scope that is submitted.

```c
gotoIfError3(clean, CommandListRef_startRegionDebugExt(
	commandList,                            //See "Command list"
	F32x4_create4(1, 0, 0, 1),              //Marker color
	CharString_createConstRefCStr("Test")   //Marker name
));

//Insert operation that needs to be in the debug region

gotoIfError3(clean, CommandListRef_endRegionDebugExt(commandList, e_rr));
```

The same syntax as startRegionDebugExt can be used for addMarkerDebugExt. Except a marker doesn't need any end, it's just 1 event on the timeline. Every end region needs to correspond with a start region and vice versa.

### Timestamps feature

The Timestamps feature measures GPU time. It is a device capability (EGraphicsFeatures2_Timestamps): when it is absent the timing commands are still recorded but resolve to nothing and GraphicsDeviceRef_getTimings returns empty, so a caller need not branch on it. capabilities.timestampPeriod is the nanoseconds per tick used to convert results.

There are two ways to time. AUTO times every scope: call CommandListRef_setScopeTimingExt(commandList, true) before recording, and from then on each scope gets a begin and end timestamp keyed by its scopeId, with no per-command markup. A scope that does little, or that the caller times itself, opts out by passing ECommandScopeFlags_DisableTimestamp to startScope, so it spends no query slots and reports nothing.

A scope can also carry a debug name, passed to startScope (the C++ scope() overloads take it too). When the scope is timed, its GraphicsTiming carries that name alongside its id. The same name drives CommandListRef_setScopeDebugExt(commandList, true), the debug twin of setScopeTimingExt: with it on, every NAMED scope emits a begin and end debug region labelled by the name, so a scope shows up in a GPU debugger as well as in getTimings, and opts out of that region with ECommandScopeFlags_DisableDebug. The two toggles are independent, so a scope can be timed, debug-labelled, both or neither.

MANUAL times a named span or a point. startTimingRegionExt and endTimingRegionExt bracket a span, nestable like a debug region and balanced within one scope; insertTimingExt records a single point in time that the caller diffs against another. Each takes a U32 id and an optional name: the id is a hot-path key read back without comparing strings, the name is a convenience. The name is copied at record time, so its storage need not outlive the call.

```c
gotoIfError3(clean, CommandListRef_setScopeTimingExt(commandList, true, e_rr));   //Time every scope of this list

//... record scopes as usual; each is timed by its scopeId ...

//Or a manual region inside a scope:

gotoIfError3(clean, CommandListRef_startTimingRegionExt(
	commandList,                            //See "Command list"
	1,                                      //id, a hot-path key
	CharString_createConstRefCStr("Shadows")    //optional name
));

//... work to time ...

gotoIfError3(clean, CommandListRef_endTimingRegionExt(commandList, e_rr));
```

The query pool grows to fit any frame that records more timestamps than it currently holds, so a scope-heavy frame is never silently dropped; only a frame past a runaway ceiling loses its timing.

Results are read back with GraphicsDeviceRef_getTimings, one GraphicsTiming per timed scope, region or insert, keyed by its id, with the name reported alongside when the scope or region was named. gpuNs is a span's delta or a point's absolute tick time. Results are LATENT by framesInFlight submits, since a timestamp is only readable once its frame's fence has signalled, so what comes back describes a frame a few submits ago. The caller owns the returned list, names and all, and frees it with ListGraphicsTiming_freeUnderlying; a list a previous call filled may be handed back, whose contents are released first.

### Predicated scopes feature

A scope can carry a PREDICATE (`EGraphicsFeatures2_Predication`): pass a `DeviceBufferRef` with `EDeviceBufferUsage_Predicate` and an 8-byte-aligned offset to `CommandListRef_startScope`. When the scope executes, the GPU reads a `U64` at that offset; zero skips the scope's draws and dispatches while its barriers still run, so a pass whose input count a shader computed can cost almost nothing on the frames it has no work. Writers fill all 64 bits: Vulkan (`VK_EXT_conditional_rendering`) reads the low word, D3D12 (`SetPredication`, core) reads the whole thing with `EQUAL_ZERO`, and the shared convention is NONZERO RUNS. The buffer is transitioned and kept alive by the scope itself and must not also appear in the scope's transitions. Without the capability, requesting a predicate is refused at record time, and `EDeviceBufferUsage_Predicate` is refused at buffer creation, matching how `startRenderExt` treats DirectRendering: silently running a scope the caller asked to be conditional would be correct only for the skip-empty-work use and silently wrong for any predicate that guards correctness. A caller that wants the run-anyway behavior branches on the capability and passes no predicate. Only Vulkan devices can lack it (D3D12's SetPredication is core). A predicated scope only takes draws and dispatches, enforced at record time: copies, clears, acceleration structure updates and ray dispatches are refused with an error. D3D12 predication suppresses copies, clears, resolves, ray dispatches and acceleration structure builds (its documented operation list predates DXR; the D3D12 team confirms RT work predicates), where Vulkan's conditional rendering is limited to draws, compute dispatches and attachment clears: the spec defines ray work as unaffected, so it executes regardless of the predicate (measured on one driver), an omission likely unintended given that D3D12 supports predicating it. The refusal is therefore a portability rule, not an API limit; should Vulkan ever add the interaction, the record gate can admit ray work behind that capability. Draws and dispatches are the subset both APIs suppress identically; everything outside it skips on D3D12 and executes on Vulkan, so allowing it would give one command list two meanings.

### DirectRendering feature

DirectRendering allows rendering without render passes (default behavior in DirectX). This makes development for desktop a lot easier since MSFT (Warp), AMD, Intel and NVIDIA aren't using tiled based deferred rendering (TBDR). However, all other vendors (such as Qualcomm, ARM, Imgtec) do use TBDR (mostly mobile architectures). The user is allowed to decide that this is a limitation they accept and can use this feature to greatly simplify the difficulty of the graphics layer (especially porting from existing apps). The user can also set up two different render engines; one that can deal with direct rendering and one that can't. The latter is targeted at mobile (lower hardware tier) and the former is for desktop/console. The two commands that are related to this feature are: startRenderExt and endRenderExt. They require the feature to be present and will return an error (and won't be inserted into the command list) otherwise.

Even if mobile chips do support this feature, it is automatically disabled to prevent the developer from accidentally enabling it causing performance issues.

Just like *most* commands, this will automatically transition the resources (render targets only) into the correct states for you. Color attachments can always be read, but the user is in charge of specifying if the contents should be cleared or kept. Color attachments can also be marked as discardable, this means the final result won't necessarily be output into a buffer for use after the render. If it's marked as readonly, the shader won't be able to write to it.

```c
//In command list recording

AttachmentInfo attachmentInfo = (AttachmentInfo) {
	.range = (ImageRange) { 0 },                    //Layer 0, level 0
	.image = swapchain,                             //See "Swapchain" or "RenderTexture"
	.unusedAfterRender = false,                     //Don't discard after endRender
	.readOnly = false,                              //Allow draw calls to write
	.load = ELoadAttachmentType_Clear,              //Clear image
	.color = (ClearColor) { .colorf = {  1, 0, 0, 1 } }
};

ListAttachmentInfo colors = (ListAttachmentInfo) { 0 };
gotoIfError3(clean, ListAttachmentInfo_createRefConst(attachmentInfo, 1, &colors, e_rr));

gotoIfError3(clean, CommandListRef_startRenderExt(
	commandList,                            //See "Command list"
	I32x2_zero(),                           //No offset
	I32x2_zero(),                           //Use attachment's size
	colors,
	(DepthStencilAttachmentInfo) { 0 },     //No depth stencil attachment
	e_rr
));

//Draw calls here

gotoIfError3(clean, CommandListRef_endRenderExt(commandList, e_rr));
```

*Keep in mind that during the scope, you can't transition the resources passed into the attachments of the active render call. They're not allowed to be used as a read (SRV) or write textures (UAV); they're only allowed to be output attachments (RTV). Doing otherwise will cause the command list to give an error and remove the current scope.*

Every startRender needs to match an endRender. During the render it's not allowed to access the render textures as a write or read texture. Other operations that change state (implicit transitions) such as clears and copies are also not allowed. If this is required, the developer can end the render and restart it after this operation.

A graphics pipeline for use with DirectRendering needs to set the attachment count (and format(s)) or the depth stencil format. One that doesn't use direct rendering can't be used.

### Bindful descriptors

#### bindDescriptorHeap

Binds a descriptor heap: any descriptor table bound after this has to belong to it, which the work ops validate. Explicit on purpose: switching heaps can stall the GPU (notably on D3D12), so the cost must be a visible command rather than implied by whichever table was bound. On Vulkan there is nothing to emit today (a heap is a descriptor pool), but the state is recorded so VK_EXT_descriptor_heap can map the explicit bind directly later. The default (bindless) heap, root signature and table are no longer bound eagerly per command buffer either: they bind lazily at the first work op that runs a default layout pipeline, so a purely bindful frame never pays for them, and after a mid submit flush the next work op re-emits whatever was last bound.

#### bindDescriptorTable

Bindful: binds the descriptor table that pipelines with a CUSTOM pipeline layout read from. This only sets state; the work ops (draw/dispatch/dispatchRays) are the validators, so bind order never matters: at work time the bound pipeline's layout must reference the exact DescriptorLayout the table was created from, push descriptor layouts are refused until their writes exist, and a pipeline whose layout does not reference the table's DescriptorLayout ignores the bound table entirely rather than emitting it. That covers the device's default (bindless) layout and any custom layout built from the runtime bindless set, which is what lets a bindful dispatch and a bindless one interleave inside one scope. To be precise about what "stays bound" means there: the RECORDER keeps boundDescriptorTable across the pipeline switch, so the caller does not rebind it; the GPU-side state does not survive. The bindful table lives in the user's heap and the bindless set in the device's own, two different heaps, and each work op that crosses between the two classes lazily re-emits everything for its side, a SetDescriptorHeaps included (D3D12 allows one CBV/SRV/UAV heap bound at a time, so every crossing swaps it). The layout check is what keeps the held table from being emitted against the bindless pipeline in between: doing so would bind sets Vulkan rejects and write root parameters D3D12's signature does not have, so a table whose layout the pipeline does not reference is simply not emitted. Interleaving therefore works, but each direction change costs a heap switch, so batching by pipeline class is still worth it. Backends emit the actual binds lazily right before the work, which also re-emits the default bindings after a custom root signature dropped them on D3D12. Custom layout pipelines are opted out of the globals/frame data unless their layout declares that slot. There is no table index: a pipeline layout references exactly ONE bindings DescriptorLayout (which itself spans up to 4 spaces on Vulkan, each bound at the set index its space names, and up to 2 root tables on D3D12), so set indices and root parameters are baked into the layout/table pair; a slot index gets added if pipeline layouts ever grow multiple table slots. The table is kept alive by the command list from the bind on, not only from `end()`, so a table made for one dispatch can be released by the caller right after binding it; per resource scope transitions remain the caller's job until auto transitions land. Scope end resets the bind like it does bound pipelines.

#### setPushConstants

Writes the pipeline layout's push constants: a small block of bytes that rides in the command stream rather than in a descriptor heap (root constants on D3D12, `vkCmdPushConstants` on Vulkan). A write is 4 to 128 bytes and a multiple of 4. 128 is what both APIs guarantee: it is Vulkan's minimum `maxPushConstantsSize` and 32 of the 64 DWORDs a D3D12 root signature has.

Like the binds this only sets state, and the work op is the validator. At draw/dispatch/dispatchRays time the written size has to match exactly the `constantBufferSize` the bound pipeline layout declares. Writing constants a layout never declared is refused, since it can only mean the wrong pipeline is bound; a layout that declares them with nothing written is refused too, rather than reading back whatever the previous pipeline happened to leave in the range. That check sits ahead of the bind state cache, because unlike the pipeline/table/heap triple the cache keys on, the written size is mutable state that a later setPushConstants can change without rebinding anything.

The payload is copied into the command itself rather than referenced, so a replay never depends on the caller's buffer still being alive. Backends emit it lazily at the work op, which is what makes a root signature switch between two work ops harmless: D3D12 drops every root argument on such a switch, so an eager emit at the write would silently lose the values. Two dispatches with different constants and no rebinding in between therefore each see their own. Scope end resets the written size like every other bind state.

#### setPushDescriptors

Writes every push descriptor the bound pipeline's layout declares, in that layout's own binding order (the order `detectLayoutFromEntry`/`detectLayoutFromEntries` produced into `pushDescriptorInfo`, whose `bindingNames` name them). Buffer descriptors use root CBV/SRV/UAV bindings on D3D12 and `vkCmdPushDescriptorSetKHR` or emulated descriptor sets on Vulkan. The caller records descriptors directly rather than creating a DescriptorTable. Buffer pushes need no bound heap; texture pushes have the heap requirement described below.

All of them are written at once rather than one at a time, because a partial set would leave the rest pointing at whatever the previous pipeline bound, and both backends emit the whole set anyway. The work op validates the written count against the layout, refuses a count that doesn't match it, and refuses writes against a layout that declares none: the same three rules push constants follow, and for the same reason they sit ahead of the bind state cache. Scope end resets the write.

**Buffer class** push descriptors (a constant buffer, a byte address or structured buffer, or an acceleration structure) are root descriptors on D3D12: one raw GPU virtual address, costing 2 of a root signature's 64 DWORDs each, which is why at most `OXC3_MAX_PUSH_DESCRIPTORS` can be recorded. Vulkan writes buffer or acceleration-structure descriptors through its native or emulated path. On D3D12 a pipeline layout's root parameters come in the order push constants, push descriptors, then the binding tables, so what changes per draw or dispatch lands in the first 13 DWORDs, the ones drivers keep in fast memory. A push binding is a single descriptor, so an array binding is refused when the layout is created: a root descriptor can't be one, and the work op writes exactly one descriptor per binding.

**Textures** can be pushed too, but not as a root descriptor, because an address has nowhere to carry a format, a mip range or a swizzle. D3D12 gives the binding a single entry descriptor table instead and fills it at the work op; Vulkan writes an image descriptor through its native or emulated push path. That table needs a shader visible slot, and it has to come from a heap the CALLER put in play: a heap the runtime picked itself would need a `SetDescriptorHeaps` behind the caller's back, and that switch is heavy (it can drain the GPU on some drivers), which is the entire reason heap binds are explicit. So a heap carries a ring of its own for them, sized by `DescriptorHeapInfo::maxPushDescriptors`:

- The slot comes from the bound DescriptorHeap (`bindDescriptorHeap`), or, only when the pipeline layout uses the runtime bindless set, from the device's own heap, since that pipeline binds the device heap for itself either way and the push adds no switch. Anything else is refused at the work op; there is no silent fallback.
- `maxPushDescriptors` is **per frame in flight**, and every emission takes fresh slots rather than reusing them, because the earlier ones stay live until that frame retires. Size it for a frame's worth of texture pushes, not for a single bind. The device's own heap reserves `OXC3_MAX_PUSH_DESCRIPTORS * 64`. Exhausting it mid frame logs an error and wraps.
- The texture needs `EGraphicsResourceFlag_ShaderRead`, or `EGraphicsResourceFlag_ShaderWrite` when the binding writes, since that is what makes the backend give it `ALLOW_UNORDERED_ACCESS` / `VK_IMAGE_USAGE_STORAGE_BIT` at creation. Checked when the work op records.
- The requirement is enforced on both Vulkan push paths too, so a layout that records on one backend records on both.

**Samplers** cannot be in a push descriptor layout at all, immutable or not: D3D12 has no root sampler, and a baked one becomes a root signature static sampler whichever layout declared it, so the push descriptor set it sits in would mean something on Vulkan and nothing on D3D12. Declare a sampler in the regular layout, as an ordinary binding or as an **immutable** one. `DescriptorLayoutInfo::immutableSamplers` holds `SamplerRef`s and a sampler binding names one through `immutableSamplerId` (1 based, 0 meaning none), added with `DescriptorLayoutInfo_addImmutableSampler`.

An immutable sampler is baked into the layout rather than bound:

- **D3D12** puts it in the root signature as a `D3D12_STATIC_SAMPLER_DESC`, which costs none of the 64 DWORDs and needs no descriptor range.
- **Vulkan** puts it in the set layout as `pImmutableSamplers`.
- It takes a binding but **no descriptor**, so nothing is written for it. Writing one through `DescriptorTableRef_setDescriptors` is refused rather than dropped, since the binding owns no slot in the table for the write to land in. The binding does still count toward the heap's `maxSamplers` on both backends: Vulkan allocates the descriptor its set layout declares, and D3D12 reserves one it never writes. That is per table, so a heap needs one per static sampler binding for every table of the layout that can be alive at once. Short of that, D3D12 refuses the table with an error naming `maxSamplers`, while a Vulkan driver may refuse it or quietly allocate past the pool (validation reports it either way).
- Given either by ref, with `DescriptorLayoutInfo_addImmutableSampler`, so several layouts naming the same sampler share one `VkSampler`; or by value, with `DescriptorLayoutInfo_addStaticSampler`, which takes a `SamplerInfo` and has the layout create the sampler itself, owning it like a ref. By value is the only form the bindless layout `GraphicsDeviceRef_create` is given can carry, since that layout exists before any sampler does. D3D12 never makes an object of either and only reads the `SamplerInfo`.
- It cannot be an array. A dynamically indexed sampler array needs real descriptors.

`ESamplerBorderColor` is the enumerated set a static sampler allows, so every sampler OxC3 can express is expressible as an immutable one. Its two integer entries are **reserved**, named `ESamplerBorderColor_ReservedOpaqueBlackInt` and `_ReservedOpaqueWhiteInt`. Neither D3D12 path can describe one at the floor OxC3 builds against: a heap sampler's `D3D12_SAMPLER_DESC` holds the border as `FLOAT[4]` and the integer form needs `D3D12_SAMPLER_DESC2` through `ID3D12Device11::CreateSampler2`, while a root signature static sampler needs version 1.2 and `D3D12_STATIC_SAMPLER_DESC1`. Vulkan has both, so honouring them would mean one thing on one backend and another on the other. `GraphicsDeviceRef_createSampler` refuses them instead, and they keep their numbering because oiPL and oiSP store the value as it stands.

#### Dynamic samplers are opt in

The bindless `_samplers[]` array is **not** in the default layout unless the device was created with `EGraphicsDeviceFlags_EnableDynamicSamplers`. It is the one bindless array that owns a descriptor set to itself on Vulkan (set 0, while every resource array shares set 1, out of the four sets `maxBoundDescriptorSets` guarantees), and declaring it forces a sampler heap on both backends and a sampler root table on D3D12.

Without the flag:

- The default layout carries no sampler binding, so `heapForLayout` derives `maxSamplers = 0` and no sampler heap is created.
- Nothing renumbers: the resource arrays keep their own set and binding numbers, since only set 0 held the sampler.
- `_samplers`, `sampler(i)` and `samplerUniform(i)` are not declared in `resources.hlsli`. A shader wanting them annotates `[[oxc::extension("DynamicSamplers")]]`, which sets `__OXC_EXT_DYNAMICSAMPLERS` exactly like every other extension define and is what makes the reference compile at all.

`ESHExtension_DynamicSamplers` is set by the annotation, and reflection also infers it for any binary declaring a sampler **array** of its own, the same way `ESHExtension_Bindless` is derived. `GraphicsDeviceRef_checkShaderFeatures` refuses such a binary on a device whose layout has no sampler array, naming the flag, instead of letting it resolve against a binding that was never declared. A singular sampler is unaffected: it is a plain binding, or better, an immutable one.

Prefer immutable samplers. Dynamic samplers only pay for themselves when the sampler is genuinely selected by an index the shader computes.

A bindless device gets its static samplers by starting from `GraphicsDevice_defaultBindlessLayout`, adding one sampler binding per sampler, each naming a by-value sampler added with `DescriptorLayoutInfo_addStaticSampler` and each carrying its own name in `bindingNames`, and passing the result as `bindlessLayout` to `GraphicsDeviceRef_create`. There is a binding per sampler rather than one array, so an aniso, a trilinear, a nearest and a border sampler are four bindings in the one layout every pipeline on the device shares, raytracing included, and they cost no root DWORD on D3D12. On Vulkan each is a binding in whichever set its register space names, so a space nothing else uses spends one of the four `OXC3_VK_MAX_BOUND_SETS` allows however many samplers sit in it. Number them on SPIR-V from set 0 binding 1 up, beside the slot the dynamic array would take, and on DXIL from `s0` in `space0` up, so the numbering holds whether or not the device also enables dynamic samplers. That leaves set 1 for the resource arrays and set 2 for the globals, one spare, and it costs the same set either way since the dynamic array already owns set 0 when it is enabled. The shaders declare plain `SamplerState`s at those bindings and carry no `DynamicSamplers` extension.

The resources are kept alive by the command list, like a bound table's are, and per resource scope transitions remain the caller's job until auto transitions land.

Vulkan emulates pushes when `PerformantPushDescriptor` is unavailable or disabled, including devices whose `VK_KHR_push_descriptor` limit is too small. The device's own globals layout uses one descriptor set per frame in flight, written once and bound unchanged, which works because that buffer is fixed for the whole frame. Backend finalization creates these sets before device creation returns, after the globals buffers and layouts exist; allocation failure fails device creation. Custom pipeline layouts can therefore use runtime globals on their first submission. A caller's push descriptors change per work op, so each emission instead allocates a set from that frame's descriptor pools, writes it and binds it at the same set index the push would have used; a push layout spanning several spaces takes one set per space, the same split the native path pushes with. The rotated copy's two textures ride the same mechanism. A set is allocated per `setPushDescriptors` that work actually consumes, not per draw, so a thousand draws sharing one binding cost one set. The pools are reset wholesale when the frame's fence proves the GPU done with them, and grow by appending another when one fills, so they settle at the worst frame's high water mark. Unlike a native push, which lives in the command stream, an emulated set is a live object the GPU reads from for the whole submit, which is what that per frame lifetime exists to guarantee. `OXC3_DISABLE_CAPABILITIES=PerformantPushDescriptor` exercises this path on desktop Vulkan; Android emulators also use it when gfxstream drops the extension from the guest.

### Raytracing feature

#### updateTLASExt/updateBLASExt

Are used to force update TLAS and BLAS respectively. This is useful when the TLAS/BLAS is entirely GPU generated with compute and thus, it needs to be issued on the GPU (not CPU). The CPU generated one only works if GPU buffers were filled previous frame or if the CPU does. For more complex scenarios, auto update should be turned off when BLAS/TLAS is generated and manual updates should be done.

The command list keeps a BLAS alive from the moment its build is recorded, and the build counts in the submit budget (see `GraphicsDeviceRef_submitBudget`) until a submit runs it or the list is cleared or freed.

### RayPipeline feature

#### dispatchRaysExt

dispatchRays has some of the same requirements as dispatch as it needs a correct state of the resources and needs a raytracing pipeline bound as well. It is similar to compute as it doesn't need to be in an active render (render pass or direct rendering) and it also doesn't use the viewport/scissor. Though transitions are just as important as with compute shaders (resources need to be transitioned through a scope).

```c
gotoIfError3(clean, CommandListRef_dispatch2DRaysExt(commandList, rtId, width, height, e_rr));
```

dispatch2DRaysExt, dispatch1DRaysExt and dispatch3DRaysExt are the easiest implementations. This command is also generalized with the dispatchRaysExt command which takes in a `DispatchRaysExt` struct. rtId is the raygen shader id, this is relevant since multiple raygen shaders can be linked into a single raygen pipeline. Each raygen shader has an id that can be passed here to execute it.

One dispatch launches at most 64 Mi rays (width * height * depth), on every device and API: the minimum OxC3 requires of a device (see graphics_spec.md), rather than each device's own limit, so a dispatch that validates on one device runs on all of them. A larger launch is split into several dispatches.

### Scope (startScope/endScope)

A scope is the replacement of the "transition" command. The scope makes sure all resources are in the right state for the commands that follow and it collects transitions from any other commands in the scope. It also makes sure to signal the api that the resources referenced are still in flight and shouldn't be deleted. When a scope is exited, it will undo the sets of temporary command states (though under the hood the api's command list is allowed to maintain these states to reduce api overhead). Scopes allow the implementation to figure out more clearly what areas of the command list are important together, and as such it can use them to determine dependencies between them and/or optimize unnecessary calls. It also allows the recorder to optimally record them in separate threads (if supported) since each scope doesn't maintain a global state. There can only be one scope active at a time: nesting scopes is unsupported.

```C
startScope      //Transitions resources

	addMarkerDebugExt
	startRegionDebugExt (starts deb region, push)
		endRegionDebugExt (end deb region, pop: req for each startRegionDebugExt)

	clearImages                             //Keeps scope alive
	copyImageRegions                        //Keeps scope alive
	copyBufferRegions                       //Keeps scope alive
	setGraphicsPipeline
	setComputePipeline
		dispatch(Indirect)                  //Keeps scope alive

	//Update RTASes not allowed within startRenderExt
	updateBLASExt                           //Keeps scope alive
	updateTLASExt                           //Keeps scope alive

	setRaytracingPipelineExt
		dispatchRaysExt                     //Keeps scope alive

	startRenderExt                          //Keeps scope alive if any attachment uses a Clear load
		setPrimitiveBuffers
		setViewport/Scissor
		setBlendConstants
		setStencil
		draw(Indirect(Count))               //Keeps scope alive
			requires:
				setGraphicsPipeline
				setViewport/Scissor
				probably setPrimitiveBuffers
				optional setBlendConstants & setStencil
		endRenderExt (required for each startRender)

	endScope
```

Because a scope hoists the transitions of operations such as clearImages, copyImages, copyBuffers, drawIndirect(Count), setPrimitiveBuffers it is impossible to use the same (sub)resource in the same scope for different usages (be it copy/shader write/read). If this is the case then a separate scope is needed.

A scope's barriers all run at its start, and none between the work inside it: its dispatches, draws and ray dispatches may run concurrently and in any order, on both APIs. Putting work in one scope is how a caller says it belongs together, so it is also how a caller lets it overlap. Anything that has to see another command's writes, or has to finish before another command writes what it reads, goes in a later scope. OxC3 can't check this: shaders reach resources through bindless handles, so it never sees which bytes a dispatch reads or writes. Two dispatches in one scope may write the same resource only where their writes can't collide (disjoint elements, or atomics where order doesn't matter).

All startRenderExts in a scope should be ended and all startRegionDebugExts as well. Since a scope should be self contained.

A scope that never records one of the "keeps scope alive" operations is rewound at endScope as if it never happened: its commands, transitions and scope id are all discarded and it won't appear in activeScopes or execute at submit. State setters (pipelines, viewport, primitive buffers, debug markers) never keep a scope alive on their own. A render pass counts as alive when any of its attachments uses a Clear load, since the clear is a side effect all by itself; a pass that only loads/preserves and never draws is dead weight and gets rewound with the rest.


#### dispatchRaysIndirectExt

Ray dispatch whose width/height/depth come from a buffer the GPU wrote, so a ray count computed on the device by a GPU driven pass never has to be read back to size the launch. The same 64 Mi ray limit as the direct form applies, but the CPU cannot see the dimensions, so keeping within it is the writer's job. The buffer holds three `U32`s (width, height, depth) at `offset`, needs `EDeviceBufferUsage_Indirect`, and is aligned to 4 (`vkCmdTraceRaysIndirectKHR`'s address requirement). The shader binding table for the bound raytracing pipeline is supplied by the runtime as with the direct form; only the dimensions come from the buffer.

**Both backends.** Vulkan reads the caller's buffer directly through `vkCmdTraceRaysIndirectKHR`. D3D12's `ExecuteIndirect` for `DISPATCH_RAYS` instead wants the whole `D3D12_DISPATCH_RAYS_DESC` in the argument buffer, the SBT GPU addresses as well as the dimensions, while the caller writes only the three dimensions. The D3D12 backend bridges that with a per-frame intermediate: it writes the pipeline's CPU-known SBT addresses into a slot with `WriteBufferImmediate`, copies the caller's three dimensions in beside them, then runs `ExecuteIndirect` over the slot (`D3D12DispatchRaysIndirect` and its command signature). Because the caller's buffer is a copy source on D3D12 but a direct indirect read on Vulkan, its transition to copy-source is a D3D12-runtime step rather than a recorded scope transition, so both backends stay spec-conformant.

#### Transitions

Because the API requires bindless to function, it has certain limits. One of these limits/benefits is that a shader is now able to access all write buffers/textures and read buffers/textures. This would mean that everything is accessible by all shaders; making automatic transitions impossible. To fix this; the user will only have to manually do transitions for draw/dispatch(rays) calls. For other usages the current scope will handle the transition for you (though this disallows usages of the same subresource for different purposes in one scope). Here you specify the (sub)resource and in which shader stage it is first used and if it's a write (or if any subsequent shaders could write to it). Then the runtime will automatically transition only when it's needed.

Even though Metal doesn't need transitions, they're still required to allow DirectX and Vulkan support. More importantly; transitions allow OxC3 to know which resources are required for the command list to be executed. It uses this to keep the resources alive until the command list was executed on the device.

The command list references every resource its transitions named from `CommandListRef_end` until it is begun again with a clear, or freed; executing it gives nothing back, so a resource dropped to give its memory back stays allocated until then.

For some types such as a Sampler, these transitions are required, even though the underlying API might not support the transitions for these types. In this case it signifies that the scope needs this resource to be active, to ensure it doesn't get deleted while in flight. It also ensures that the graphics API implementation doesn't evict it in an attempt to save memory (irrelevant to samplers though).

For raytracing shaders, EPipelineStage_RtStart can safely be used, as all RT shader stages are seen as a single stage. TLAS also needs to be transitioned to keep them active while rendering (BLAS also too if TLAS build is done from the GPU, since then the TLAS transition doesn't know what resource to transition).

*It is important to limit how many transitions are called, since this requires extra data and processing. Batching them and making sure you need them as less as possible is good practice.*

```c
//Example to transition swapchain for use in a compute shader as the output.

Transition transitions[] = {
	(Transition) {
		.resource = swapchain,              //See "Swapchain" or "RenderTexture"
		.range = (ImageRange) { 0 },
		.stage = EPipelineStage_Compute,
		.isWrite = true
	}
};

ListTransition transitionArr = (ListTransition) { 0 };
gotoIfError3(clean, ListTransition_createRefConst(transitions, 1, &transitionArr, e_rr));

gotoIfError3(clean, CommandListRef_startScope(
	commandList, transitionArr, 0 /* id */, (ListCommandScopeDependency) { 0 } /* deps */, e_rr
));

//TODO: Bind compute shader(s) and dispatch
gotoIfError3(clean, CommandListRef_endScope(commandList, e_rr));
```

Transitions can currently only be called on a Swapchain, DeviceTexture, RenderTexture, DepthStencil, Sampler or DeviceBuffer object.

It's recommended to use enums to define the ids of scopes to avoid mistakes with hardcoding numbers for each scope.

##### Validation

Unfortunately, validation is only possible in DirectX and Vulkan using their respective validation layers. It is very hard to tell which resources were accessed in a certain frame (without running our own GPU-based validation layer). This makes it impossible to know if it was in the correct state. Make sure to validate on Vulkan since it's the strictest with transitions. Only bindless shader access depends on the layers: commands that name their resources (clears, copies, render targets) transition them themselves. A missing transition can also show up as a resource freed too early while still in flight, since transitions are also how a command list keeps its resources alive. GPU-assisted validation has gaps today: Vulkan GPU-AV only fully instruments SPIR-V 1.4 or newer, and D3D12 GPU-based validation fails on DXIL library state objects (ray tracing pipelines); after a lost device either reports noise. Vulkan and DirectX's debug layers are automatically turned on on Debug mode.

#### Dependencies

The final parameter of startScope is the dependencies; this is a ListCommandScopeDependency which references the scopes by id it has a dependency on. It contains the dependency type (unconditional, conditional) and a scope id of the dependency. A conditional dependency means that the dependency needs to be available, otherwise the scope is invalid and it should be an error to insert it if the dependency isn't available. An unconditional dependency is one where the execution will happen always even if the scope is not present; but it does mean that the scope needs to be executed before it. Consider the following:

```
startScope (0)					//Render visibility buffer
	startRenderExt
		setGraphicsPipeline
		setViewportAndScissor
		X draw calls			//Generates vertices dynamically
		endRenderExt
	endScope

startScope (1)
	setComputePipeline
	dispatch					//Unpack V-Buffer into G-Buffer
	endScope
```

Scope 1 is dependent on scope 0 since it uses the V-Buffer generated by it. The type of dependency in this case is conditional, since if scope 0 doesn't issue any draw calls it won't have to execute the dispatch to unpack the G-Buffer.

Working in this way allows the implementation to thread scopes that are independent. Which results in better performance in cases where lots of GPU commands have to be issued.

**Today this is design intent, not behavior:** scope recording is thread independent (each scope carries its own state), but encoding and execution are single threaded. The thread id is hardcoded to 0 and every command list is encoded into one API command buffer per submit (`//TODO: Multi thread command recording` in dx_device.c and vk_device.c). The parallel version: walk the scopes and their barriers first to resolve resource state, then encode the scopes whose dependencies are met as jobs. Tracked in roadmap.md.
