# oiSH (Oxsomi SHader)

*The oiSH format is an [oiXX format](oiXX.md), as such it inherits the properties from that such as compression, encryption and endianness (though enc/comp is not supported, since oiSH is most often packaged inside of an oiCA/oiDL file).*

**NOTE: oiSH (1.2) is the successor of the original oiSH (0.1) from OxC1. This isn't the same format anymore. oiSH (0.1) lacked a lot of important features and is deprecated.**

oSH is a single shader represented in a single or multiple binary/text format(s). The only definition is that the shader type must match one (or multiple) of the following:

- SPIRV
- DXIL
- (**unsupported for now**): AIR (Apple IR)
- (**unsupported**): WGSL
- (**unsupported forever**): GLSL, HLSL, DXBC

It includes the shader binary/text along with the extensions it uses, so it can easily be validated if the shader binary can be loaded by the runtime.

Just like any oiXX file it's made with the following things in mind:

- Ease of read + write.
- An easy spec.
- Good security for parsing + writing.
- Support for various graphics APIs without transpiling.
  - Though it can also target 1 single graphics API to avoid extra storage (at OxC3 package time).

Finally, this would become a part of an oiSC file (Oxsomi Shader Cache). Which includes a list of all binaries and the pipeline info to create it. A pipeline can also be marked as dynamic, which means that certain properties are possible to determine at runtime (e.g. the pipeline will have multiple instances). This can be handy if the same pipeline might be used with different types of render texture formats, depth formats and other things that might only be possible to determine at runtime. The base pipeline can be made with the defaults that were filled in and new instances can be created more efficiently from this base pipeline in some cases.

## File format spec

```c
typedef struct SHHeader {       //4-byte aligned

	U32 magicNumber;            //oiSH (0x4853696F); optional if it's part of an oiSC.

	U32 compilerVersion;

	U32 hash;                   //CRC32C of contents starting at uniqueDefines

	U32 sourceHash;             //CRC32C of source(s), for determining if it's dirty. See CRC32C section.

	U16 uniqueDefines;
	U8 version;                 //major.minor (%10 = minor, /10 = major (+1 to get real major)) at least 1
	U8 sizeTypes;               //Every 2 bits size type of the blob sizes of spirv, dxil

	U16 binaryCount;            //How many unique binaries are stored
	U16 stageCount;             //How many stages reference into the binaries

	U16 includeFileCount;       //Number of (recursive) include files
	U16 semanticCount;

	U16 arrayDimCount;
	U16 registerNameCount;

	U16 uniformNameCount;
	U16 flags;                  //Persisted ESHSettingsFlags (see below); HideMagicNumber is derived, not persisted

	U16 extensionCount;         //ESHExtension_Count of the writer, so newer readers can fix up dormant extensions
	U16 vendorCount;            //ESHVendor_Count of the writer, so newer readers can widen an all-vendors mask

	U16 extension2Count;        //ESHExtension2_Count of the writer, as extensionCount is for ESHExtension

	U16 blobCount[2];           //Distinct payloads stored per binary type: spirv, dxil
	U16 padding;

} SHHeader;

//Settings that are persisted in SHHeader::flags (the low 16 bits are stored; the rest must be 0)

typedef enum ESHSettingsFlags {
	ESHSettingsFlags_None               = 0,
	ESHSettingsFlags_HideMagicNumber    = 1 << 0,   //Derived on read from whether we're a subfile; never written into flags
	ESHSettingsFlags_ReflectionOnly     = 1 << 1,   //Carries reflection but no compiled binaries (SHFile_isComplete is false)
	ESHSettingsFlags_Invalid            = 0xFFFFFFFF << 2
} ESHSettingsFlags;

//Loosely maps to EPipelineStage in OxC3 graphics

typedef enum EGfxPipelineStage {

	EGfxPipelineStage_Vertex,
	EGfxPipelineStage_Pixel,
	EGfxPipelineStage_Compute,
	EGfxPipelineStage_GeometryExt,      //GeometryShader extension is required
	EGfxPipelineStage_Hull,
	EGfxPipelineStage_Domain,

	//RayPipeline extension is required

	EGfxPipelineStage_RaygenExt,
	EGfxPipelineStage_CallableExt,
	EGfxPipelineStage_MissExt,
	EGfxPipelineStage_ClosestHitExt,
	EGfxPipelineStage_AnyHitExt,
	EGfxPipelineStage_IntersectionExt,

	//MeshShader extension is required

	EGfxPipelineStage_MeshExt,
	EGfxPipelineStage_TaskExt,

	EGfxPipelineStage_Reserved

} EGfxPipelineStage;

typedef struct EntryInfoFixedSize {
	U8 pipelineStage;           //EGfxPipelineStage
	U8 binaryCount;             //How many binaries this entrypoint references
} EntryInfoFixedSize;

typedef enum ESHBinaryFlags {

	ESHBinaryFlags_None                     = 0,

	//What type of binaries it includes
	//Must be one at least

	ESHBinaryFlags_HasSPIRV                 = 1 << 0,
	ESHBinaryFlags_HasDXIL                  = 1 << 1,

	//Reserved
	//ESHBinaryFlags_HasAIR                 = 1 << 2,
	//ESHBinaryFlags_HasWGSL                = 1 << 3

	ESHBinaryFlags_HasShaderAnnotation      = 1 << 4,

	ESHBinaryFlags_HasBinary                = ESHBinaryFlags_HasSPIRV | ESHBinaryFlags_HasDXIL,     //| ESHBinaryFlags_HasAIR
	//ESHBinaryFlags_HasText                = ESHBinaryFlags_HasWGSL,
	ESHBinaryFlags_HasSource                = ESHBinaryFlags_HasBinary // | ESHBinaryFlags_HasText

} ESHBinaryFlags;

typedef enum ESHExtension {

	ESHExtension_None                       = 0,

	//These losely map to EGraphicsDataTypes in OxC3 graphics

	ESHExtension_F64                        = 1 << 0,
	ESHExtension_I64                        = 1 << 1,
	ESHExtension_16BitTypes                 = 1 << 2,       //I16, F16

	ESHExtension_AtomicI64                  = 1 << 3,
	ESHExtension_AtomicF32                  = 1 << 4,
	ESHExtension_AtomicF64                  = 1 << 5,

	//Some of them are present in EGraphicsFeatures in OxC3 graphics

	ESHExtension_SubgroupArithmetic         = 1 << 6,
	ESHExtension_SubgroupShuffle            = 1 << 7,

	ESHExtension_RayQuery                   = 1 << 8,
	ESHExtension_RayMicromapOpacity         = 1 << 9,
	ESHExtension_RayTriPosition             = 1 << 10,      //SM6.10 tri vertex position fetch (RayQuery + ray-pipeline)
	ESHExtension_Barycentrics               = 1 << 11,      //SV_Barycentrics (fragment); BaryCoordKHR in SPIRV
	ESHExtension_RayReorder                 = 1 << 12,

	ESHExtension_Multiview                  = 1 << 13,
	ESHExtension_ComputeDeriv               = 1 << 14,

	ESHExtension_PAQ                        = 1 << 15,      //Payload access qualifiers

	ESHExtension_MeshTaskTexDeriv           = 1 << 16,

	ESHExtension_WriteMSTexture             = 1 << 17,

	ESHExtension_Bindless                   = 1 << 18,
	ESHExtension_UnboundArraySize           = 1 << 19,
	
	ESHExtension_SubgroupOperations         = 1 << 20,

	ESHExtension_CoopVec                    = 1 << 21,      //SM6.10 cooperative vectors (matvec, SPV_NV_cooperative_vector)
	ESHExtension_CoopMat                    = 1 << 22,      //SM6.10 cooperative matrix (GEMM, SPV_KHR_cooperative_matrix)
	ESHExtension_CoopFP8                    = 1 << 23,      //FP8 (e4m3/e5m2) cooperative tier, beyond the FP16 and INT8 base
	ESHExtension_CoopVecTraining            = 1 << 24,      //Cooperative vector training (outer product, reduce sum; Tier 1.1)
	ESHExtension_DescriptorHeap             = 1 << 25,      //Full bindless: SM6.6 dynamic resources / SPV_EXT_descriptor_heap
	ESHExtension_SubgroupQuad               = 1 << 26,      //QuadReadAcrossX/Y/Diagonal, QuadReadLaneAt
	ESHExtension_DynamicSamplers            = 1 << 27,      //An array of samplers, served by the bindless _samplers[]
	ESHExtension_UnsafeExperimentExecution  = 1 << 28,      //Unvalidated SPIR-V an author vouches for (graphics_api.md)
	ESHExtension_UnsafeExtensionExecution   = 1 << 29       //Extensions oiSH doesn't recognize pass unchecked (graphics_api.md)

} ESHExtension;

//The extensions past ESHExtension, which is full: 1 << ESHExtension_Count has to stay an int.
//SPIR-V reflection detects every extension past the tiers, so those can be dormant there; DXIL reflection detects none.
//ShaderClock only has vendor DXIL (AMD both scopes, NVIDIA the device scope).
//An entry declaring it has a DXIL binary per vendor with a path, each with its vendorMask, and no DXIL binary for any vendor.

typedef enum ESHExtension2 {
	ESHExtension2_None                      = 0,
	ESHExtension2_ExperimentTier1           = 1 << 0,       //An experiment tier the driver claims; OxC3 gives it no meaning
	ESHExtension2_ExperimentTier2           = 1 << 1,       //(graphics_api.md, EGraphicsFeatures2_ExperimentTier1)

	//Packed 4 x 8 bit integer dot products (dot4add_i8packed); needs EGraphicsFeatures2_IntegerDot4x8
	ESHExtension2_IntegerDot4x8             = 1 << 2,

	//Reading the shader clock at subgroup or device scope (oxc::ReadClockSubgroup, oxc::ReadClockDevice).
	//Each needs the EGraphicsFeatures2 bit of the same name.
	ESHExtension2_ShaderClockSubgroup       = 1 << 3,
	ESHExtension2_ShaderClockDevice         = 1 << 4
} ESHExtension2;

//Maps to EGraphicsVendorId
typedef enum ESHVendor {
	ESHVendor_NV,
	ESHVendor_AMD,
	ESHVendor_ARM,
	ESHVendor_QCOM,
	ESHVendor_INTC,
	ESHVendor_IMGT,
	ESHVendor_MSFT,
	ESHVendor_APPL,
	ESHVendor_SMSG,
	ESHVendor_HWEI,
	ESHVendor_GOGL,
	ESHVendor_MESA,
	ESHVendor_Count
} ESHVendor;

typedef struct BinaryInfoFixedSize {

	U8 shaderModel;             //U4 major, minor
	U8 entrypointType;          //See entrypointType section
	U16 entrypoint;             //U16_MAX if library, otherwise index into stageNames

	//Bitset of ESHVendor; all bits below SHHeader::vendorCount means any vendor.
	//One identifier can have a binary per vendorMask.
	U16 vendorMask;
	U8 defineCount;
	U8 binaryFlags;             //ESHBinaryFlags

	ESHExtension extensions;    //&~ dormantExt = used extensions, this is what the shader was compiled with

	ESHExtension dormantExt;    //Dormant extensions (not detected in final executable)

	ESHExtension2 extensions2;  //The same pair for ESHExtension2
	ESHExtension2 dormantExt2;

	U16 registerCount;
	U8 uniformCount;
	U8 spirvVersion;            //U4 major, minor: the SPIR-V binary's own version, 0 without a SPIR-V binary

} BinaryInfoFixedSize;

typedef enum EGfxRegisterType {

	EGfxRegisterType_Sampler,
	EGfxRegisterType_SamplerComparisonState,

	EGfxRegisterType_ConstantBuffer,                    //UBO or CBuffer
	EGfxRegisterType_PushConstants,                 //Push constants or CBuffer (DXIL)
	EGfxRegisterType_ByteAddressBuffer,
	EGfxRegisterType_StructuredBuffer,
	EGfxRegisterType_StructuredBufferAtomic,            //SBuffer + atomic counter
	EGfxRegisterType_StorageBuffer,
	EGfxRegisterType_StorageBufferAtomic,
	EGfxRegisterType_AccelerationStructure,

	EGfxRegisterType_Texture1D,
	EGfxRegisterType_Texture2D,
	EGfxRegisterType_Texture3D,
	EGfxRegisterType_TextureCube,
	EGfxRegisterType_Texture2DMS,
	EGfxRegisterType_SubpassInput,

	EGfxRegisterType_Count,

	EGfxRegisterType_TypeMask           = 0xF,
	EGfxRegisterType_IsArray                = 1 << 4,   //Only valid on textures
	EGfxRegisterType_IsCombinedSampler  = 1 << 5,   //Only valid on textures

	//Invalid on samplers, AS and CBuffer
	//Required on append/consume buffer
	//Valid on everything else (textures and various buffers)
	EGfxRegisterType_IsWrite                = 1 << 6

} EGfxRegisterType;

//Consists of primitive type (lower 4-bit) and component count (higher 2-bit)
typedef enum EGfxTexturePrimitive {

	EGfxTexturePrimitive_UInt,
	EGfxTexturePrimitive_SInt,
	EGfxTexturePrimitive_UNorm,
	EGfxTexturePrimitive_SNorm,
	EGfxTexturePrimitive_Float,
	EGfxTexturePrimitive_Double,
	EGfxTexturePrimitive_Count,

	EGfxTexturePrimitive_TypeMask   = 0x0F,

	EGfxTexturePrimitive_Component1 = 0x00,     //R
	EGfxTexturePrimitive_Component2 = 0x10,     //RG
	EGfxTexturePrimitive_Component3 = 0x20,     //RGB
	EGfxTexturePrimitive_Component4 = 0x30,     //RGBA

	EGfxTexturePrimitive_Unused     = 0xC0

} EGfxTexturePrimitive;

typedef struct GfxBinding {
	U32 space, binding;
} GfxBinding;

//U32_MAX for both space and binding indicates 'not present'
typedef union GfxBindings {
	U64 arrU64[EGfxBinaryType_Count];
	GfxBinding arr[EGfxBinaryType_Count];
} GfxBindings;

typedef struct GfxTextureFormat {   //Primitive is set for DXIL always and formatId can be set only for SPIRV (only when RW)
	U8 primitive;                   //Optional for readonly registers: EGfxTexturePrimitive must match format approximately
	U8 formatId;                    //Optional for write registers: ETextureFormatId Must match formatPrimitive and uncompressed
} GfxTextureFormat;

typedef struct SHRegister {

	GfxBindings bindings;

	U8 registerType;                //EGfxRegisterType
	U8 isUsedFlag;                  //Per EGfxBinaryType if the register is used

	union {
		U16 padding;                //Used for samplers, (RW)BAB or AS (should be 0)
		U16 shaderBufferId;         //Used only at serialization (Buffer registers only, ex )
		U16 inputAttachmentId;      //U16_MAX indicates "nothing", otherwise <7, only valid for SubpassInput
		GfxTextureFormat texture;   //Read/write textures
	};

	//Used at serialization time only, can't be used on subpass inputs
	//0 if no array, <=32767 if 1D array, >=32768 for ND arrays or 32Ki+ 1D arrays
	//An unbound array ([0], count 0) is not a 1D array of 0 elements here, since 0 means 'no array': it is always an id.
	//The id is 15 bits, so a file holds at most 32768 distinct array tables (the writer refuses more).
	U16 arrayDimOrId;
	
	U16 nameId;

} SHRegister;

typedef struct SHUniform {
	U16 bufferOffset;
	U8 typeIdShort;                 //ETypeId_arr[typeIdShort] = TypeId
	U8 nameId;
} SHUniform;

//Final file format; please manually parse the members.
//Verify if everything's in bounds.
//Verify if SHFile includes any invalid data.

SHFile {        //Must be 16-byte aligned

	SHHeader header;
	
	U8[N] pad;  //Padding to align to 16-byte

	//No magic number, no encryption/compression (see oiDL.md).
	//strings[len - semanticCount,  len] contains semantics for inputs/outputs.
	//strings[^ - stageCount,       ^ - semanticCount] contains entrypoint names.
	//strings[^ - includeFileCount, ^ - stageCount] contains (relative) include names.
	//strings[^ - stageCount,       ^ - includeFileCount] contains unique register names.
	//strings[^ - registerNameCount, ^ - stageCount] contains register names
	//strings[^ - uniformNameCount, ^ - registerNameCount] contains uniform names
	//strings[0,                    ^ - uniformNameCount] contains define values & names.
	DLFile strings;
	
	U8[N] pad;  //Padding to align to 16-byte

	//No magic number, no encryption/compression (see oiDL.md).
	//Each entry includes a oiSB file (see oiSB.md) that describes the shader buffer.
	//Each shader buffer has to be referenced by a register.
	//Each oiSB is a subfile, so doesn't preserve oiSB magic number.
	DLFile shaderBuffers;

	BinaryInfoFixedSize binaryInfos[binaryCount];
	EntryInfoFixedSize pipelineStages[stageCount];
	U32 includeFileHashes[includeFileCount];
	U8 arrayDims[arrayDimCount];        //Max of 32 per array dim

	for i < arrayDimCount:
		U32 arraySizes[arrayDims[i]];

	//Per binary and per type it has (spirv, dxil): the index of its payload in that type's blob table.
	U16 blobIds[for i < binaryCount, for each type in binaryInfos[i].binaryFlags];

	//Each distinct payload is stored once, however many binaries use it.
	EXXDataSizeType<spirvType> spirvBlobSizes[blobCount[0]];
	EXXDataSizeType<dxilType> dxilBlobSizes[blobCount[1]];
	U8 spirvBlobs[blobCount[0]][size];          //Non empty
	U8 dxilBlobs[blobCount[1]][size];

	for i < binaryCount:

		U16 defineNames[binaryInfos[i].defineCount];        //offset to strings[0]
		U16 defineValues[binaryInfos[i].defineCount];       //^ [defineCount]
	
		SHUniform uniforms[binaryInfo[i].uniformCount];

		//Name starts after all define values & define/uniform names
		SHRegister registers[binaryInfos[i].registerCount];
	
		U8 uniformData[
			max(uniforms[i].bufferOffset + ETypeId_getBytes(ETypeId_arr[uniforms[i].typeId]))
		];

	for pipelineStages[i]   //Entrypoint name is stored at [strings.len - stageCount]

		if is graphics:

			U8 inputsAvailAndHasSemantics;      //Upper bit: has semantics
			U8 outputsAvail;

			//Each element: [ ESBStride as U2, ESBPrimitive as U2, ESBVector as U2 ]
			//inputsAvail / outputsAvail run up to the last used slot; an unused slot in between is stored as 0.
			U8 inputs[inputsAvail];
			U8 outputs[outputsAvail];

			//If shader source supports it, stores the index of the semantic in strings[].
			//One byte per available slot, 0 for an unused (gap) slot.
			//U4 semanticId, U4 semanticName.
			//semanticName of 0 is reserved as TEXCOORD or SV_TARGET (pixel shader output only).
			//This leaves up to 15 unique semantics (input has a unique one and output too).
			if(hasSemantics)
				U8 semanticCounts;                      //U4 input, output: Unique semantic counts
				U8 inputSemantics[inputsAvail];         //Starting at: semantics[0]
				U8 outputSemantics[outputsAvail];       //Starting at: semantics[uniqueInputSemantics]

		if compute, mesh or task:
			U16x4 groups;
				groups.w = waveSize: U4[4] required, min, max, preferred
					Where the U4: 0 = None, 3-8 = 4-128 lanes (log2 + 1), else invalid
					Either required alone ([WaveSize(N)]) or min and max, with preferred inside them if set
					groups.w should be 0 for mesh or task shader

		if closestHit, anyHit or intersection:
			U8 intersectionSize;

		if miss,callable,closestHit,anyHit or intersection
			U8 payloadSize;

		U16 binaryIds[pipelineStages[i].binaryCount];
}
```

The types are Oxsomi types; `U<X>`: x-bit unsigned integer, `I<X>` x-bit signed integer.

The magic number in the header can only be absent if embedded in another file. An example is when embedded in an oiSC file.

## Header flags

`SHHeader::flags` persists an `ESHSettingsFlags` value. Only the low 16 bits are stored; the `ESHSettingsFlags_Invalid` range must be zero, and a reader rejects the file if any invalid bit is set.

`ESHSettingsFlags_HideMagicNumber` is never persisted here. It is a serialization detail derived on read from whether the file is embedded as a subfile (and thus has no leading magic number), so the writer masks it out of the stored value.

`ESHSettingsFlags_ReflectionOnly` marks an oiSH that carries reflection metadata (entrypoints, registers, includes and feature information) while every binary's compiled code is empty. `SHFile_isComplete` returns false for such a file, so it cannot be used to create a pipeline; it can only be inspected (entrypoints, includes, feature set). This is what `OxC3 shader reflect` emits: it compiles the HLSL for reflection, then strips the binary blobs and sets this flag. Because the flag lives inside the header, and `SHHeader::hash` covers everything from `uniqueDefines` to the end of the file, the reflection-only state is integrity-checked like the rest of the contents.

## CRC32C

CRC32C hashes are used for the source and include directories to see if they're dirty. CRC32C first checks for \r and removes it. This is because Windows uses \r\n and Unix/OSX use \n. Windows can allow either, but will sometimes pick \r\n and sometimes \n. To mitigate this triggering random recompiles, even though the real source isn't dirty. CRC32C is a variation of CRC32 optimized for performance, since there is integrated hardware support for it.

## entrypointType

Entrypoint type clarifies what type of entrypoint was compiled as (EGfxPipelineStage). If compiled as a library (e.g. raytracing, etc.), this value should only be looked at from the user perspective if there are duplicates. This is because the entrypointType only has meaning if binary was compiled for a specific target (using [stage("")] for example).

If this is not the case, then the compiler can decide how to combine entrypoints. It will be allowed for raygen, miss and hit shaders to be compiled in a single go, and for the stage type to be raygen for all of them. But if the stage is determined to need a specialized compile, then it can be combined with only the stages it is compatible with (for example; if pixel and vertex shaders have different internal defines or compiler settings, then they can still be separated if need be).

## Includes

All includes must have reproducible hashes (regardless of OS) as noted in the CRC32C section. Timestamps aren't included, as this would not make binaries reproducible. Which might generate issues with source control if someone decided to check these files in. The includes should also be reproducible even from other PCs. This means that the include names include relative paths (relative to the source file) rather than absolute. This way, recompiling the same binary will always give the same result, even with different check out directories and different time. For consistency, the include paths should also be sorted (ascending); this will ensure reproducibility.

## Language spec

The following define the requirements of binaries embedded in oiSH files.

- All capabilities have to match the extensions known by oiSH, otherwise it is considered to be an incompatible binary and undefined behavior is imminent if produced by a non standard oiSH writer. As an example; if RayReorder is used in a SPIRV shader, it must be present as an extension for that binary too.
- Graphics shaders and compute shader must only contain 1 entrypoint (in spirv with the name main). You can use the linker to satisfy this behavior.
  - This is to minify the runtime to avoid it from having to include DXC or SPIRV-Tools for further processing of shaders.
- Payload + intersection size must stay within <=128 and <=32 bytes respectively.

### SPIRV spec

- Main entrypoint should be called "main" unless it's compiled as a lib file (raytracing, etc.).
- SPV1.3 is used by default. SPV1.4 is used for raytracing (an RT stage or RayQuery) and mesh/task shaders, and SPV1.6
  for cooperative vectors and matrices and descriptor heaps. A library compiled for one entry that needs a newer version
  holds its other entries at that version too.
- A SPIR-V binary has to start with its module header (magic 0x07230203, version 1.0 to 1.6), and `spirvVersion` in
  BinaryInfoFixedSize has to equal that header's version (word 1). A file storing 0 for a SPIR-V binary, or a nonzero
  version on a binary without SPIR-V (which includes every binary of a reflection-only file), is refused. A Vulkan
  device only runs a binary whose version it accepts (EVkGraphicsFeatures_Spirv1_4 to 1_6), as D3D12 only runs shader
  models it has.
- Capabilities:
  - Always supported:
    - Shader
    - Matrix
    - AtomicStorage
    - UniformTexelBufferArrayDynamicIndexing
    - StorageTexelBufferArrayDynamicIndexing
    - UniformBufferArrayNonUniformIndexing
    - SampledImageArrayNonUniformIndexing
    - StorageBufferArrayNonUniformIndexing
    - StorageImageArrayNonUniformIndexing
    - UniformTexelBufferArrayNonUniformIndexing
    - StorageTexelBufferArrayNonUniformIndexing
    - UniformBufferArrayDynamicIndexing
    - SampledImageArrayDynamicIndexing
    - StorageBufferArrayDynamicIndexing
    - StorageImageArrayDynamicIndexing
    - InputAttachment
    - MinLod
    - ShaderNonUniform
    - RuntimeDescriptorArray
    - StorageImageExtendedFormats
    - ImageQuery
    - DerivativeControl
    - SampledCubeArray
    - Sampled1D
    - Image1D
    - ImageCubeArray
    - StorageImage(Read/Write)WithoutFormat
  - Anything to do with kernels (OpenCL) is unsupported.
  - Int64Atomics as I64 | AtomicI64.
  - Int64 as I64.
  - Float64 as F64.
  - Float16 and Int16 as 16BitTypes.
    - Also:
    - StorageBuffer16BitAccess
    - StorageUniform16
    - StoragePushConstant16
    - StorageInputOutput16
  - Multiview: MultiView
  - SubgroupOperations: 
    - GroupNonUniform
    - GroupNonUniformVote or SubgroupVoteKHR
    - GroupNonUniformBallot or SubgroupBallotKHR
  - ShaderInvocationReorderEXT as RayReorder.
  - FragmentBarycentricKHR as Barycentrics.
  - RayQueryKHR as RayQuery.
  - RayTracingOpacityMicromapEXT as RayMicromapOpacity.
  - RayTracingPositionFetchKHR or RayQueryPositionFetchKHR as RayTriPosition.
  - CooperativeVectorNV or CooperativeVectorTrainingNV as CoopVec.
  - CooperativeMatrixKHR as CoopMat.
  - Float8CooperativeMatrixEXT as CoopFP8 (cooperative-vector FP8 is an interpretation, not a capability, so it's annotation-driven).
  - AtomicFloat32AddEXT or AtomicFloat32MinMaxEXT as AtomicF32.
  - AtomicFloat64AddEXT or AtomicFloat64MinMaxEXT as AtomicF64.
  - ComputeDerivativeGroupLinearNV / ComputeDerivativeGroupQuadsNV as ComputeDeriv (DXC emits the Quads variant for ddx/ddy in even 2D compute groups).
  - GroupNonUniformArithmetic as SubgroupArithmetic.
  - GroupNonUniformShuffle as SubgroupShuffle.
  - ShaderClockKHR as ShaderClockSubgroup or ShaderClockDevice (ESHExtension2), by the scope of each OpReadClockKHR.
  - ImageMSArray as WriteMSTexture.
  - RayTracingKHR required if Raytracing shader stage.
  - Tessellation required if Hull or Domain shader stage.
  - Geometry required if Geometry shader stage.
  - Registers of type STORAGE_TEXEL_BUFFER, UNIFORM_TEXEL_BUFFER, UNIFORM_BUFFER_DYNAMIC or STORAGE_BUFFER_DYNAMIC *are unsupported*.
  - Other capabilities *are unsupported*.

### DXIL spec

- HLSL Semantics should use TEXCOORD[N] rather than for example NORMAL, TANGENT, etc. Though of course SV_TARGET and other SVs are accepted. However, it is supported to just use semantics and let auto binding handle things, though this is generally less desirable.
- Extensions available by default:
  - D3D_SHADER_REQUIRES_TYPED_UAV_LOAD_ADDITIONAL_FORMATS
  - D3D_SHADER_REQUIRES_STENCIL_REF
  - D3D_SHADER_REQUIRES_EARLY_DEPTH_STENCIL
  - D3D_SHADER_REQUIRES_UAVS_AT_EVERY_STAGE
  - D3D_SHADER_REQUIRES_64_UAVS
  - D3D_SHADER_REQUIRES_LEVEL_9_COMPARISON_FILTERING
- Extensions:
  - D3D_SHADER_REQUIRES_RAYTRACING_TIER_1_1 as RayQuery.
  - D3D_SHADER_REQUIRES_NATIVE_16BIT_OPS as 16BitTypes.
  - D3D_SHADER_REQUIRES_INT64_OPS as I64.
  - D3D_SHADER_REQUIRES_VIEW_ID as Multiview.
  - D3D_SHADER_REQUIRES_DOUBLES or D3D_SHADER_REQUIRES_11_1_DOUBLE_EXTENSIONS as F64.
  - D3D_SHADER_REQUIRES_ATOMIC_INT64_ON_TYPED_RESOURCE or D3D_SHADER_REQUIRES_ATOMIC_INT64_ON_GROUP_SHARED as AtomicI64.
  - D3D_SHADER_REQUIRES_DERIVATIVES_IN_MESH_AND_AMPLIFICATION_SHADERS as MeshTaskTexDeriv.
  - D3D_SHADER_REQUIRES_WAVE_OPS as SubgroupOperations.
  - D3D_SHADER_REQUIRES_WRITEABLE_MSAA_TEXTURES or D3D_SHADER_REQUIRES_ADVANCED_TEXTURE_OPS as WriteMSTexture. An RWTexture2DMS write reports both flags; OxC3 has no dedicated bit for the parent AdvancedTextureOps feature, so it is folded into WriteMSTexture (the use case that trips it).
  - D3D_SHADER_REQUIRES_LINEAR_ALGEBRA (0x200000000, DXC's flag for dx::linalg, which d3d12shader.h doesn't name yet) as CoopVec or CoopMat, whichever the binary declares. Both raise it, so declaring either one covers it, and a binary that declares neither is refused.
- SER (dx::HitObject) and OMM (RayQuery opacity-micromap flags) are native (DXR 1.2 / SM6.9).
- CoopFP8 and RayTriPosition (ray tri vertex position fetch) are SM6.10 features that can't be detected from DXIL flags; they must be marked with annotations (they only bump the target shader model), or the oiSH is illegal - the OxC3 validator can't verify this. CoopVec and CoopMat are only detected together, as above, so a binary declaring both can't be checked for which one it uses.

## ESHExtension_Bindless / ESHExtension_UnboundArraySize

"Bindless" extension is present when more than the maximum bindful registers are detected. This extension is generally well supported across modern hardware (basically everywhere on PC) but not always properly supported on mobile / web. For that reason, this has become a dedicated extension. This extension is just a hint based on reasonable device limits in the wild right now.

These extensions are special in that the user doesn't have to enable them, they are automatically enabled if the bindful limit is exceeded. This is to simplify the shader creation process.

This can be coupled with `ESHExtension_UnboundArraySize` which indicates that the register size can be determined by the engine/framework running it (such as allowing more registers based on the binding limits). This has syntax such as `Texture2D textures[]` in HLSL.

### Binding limits (tier 0)

Tier 0 (without bindless) has the following limits:

- maxBoundDescriptorSets of 4.
- maxPerStageDescriptorSamplers of 16.
- maxPerStageDescriptorUniformBuffers/CBVs of 12.
- maxPerStageDescriptorStorageBuffers of 8.
- maxPerStageDescriptorSampledImages of 16.
- maxPerStageDescriptorStorageImages of 4.
- maxPerStageResources of 44.
- maximum UAVs of 64.
- maximum SRVs of 128.
- Acceleration structures: 16 per binary if RT is supported. Due to some devices not supporting more.

### Binding limits (tier 1)

Tier 1 (with bindless) has the following limits:

- maxBoundDescriptorSets of 4.
- maxPerStageDescriptorSamplers of 2048.
- maxPerStageDescriptorUniformBuffers of 12.
- maxPerStageDescriptorStorageBuffers of 500k.
- maxPerStageDescriptorSampledImages of 250k.
- maxPerStageDescriptorStorageImages of 250k.
- maxPerStageResources of 1M.
- maximum UAV+SRV+CBV of 1M.
- Acceleration structures: 16 per binary if RT is supported. Due to some devices not supporting more.

## Rules the writer enforces

The writer refuses what the reader refuses, so a file it produces always reads back:

- An entrypoint can only reference binaries that belong to it: a binary compiled for a named entrypoint (not `[[oxc::stage()]]` annotated) can only be referenced by the entry of that name. `SHFile_addEntrypoint` checks this; annotated binaries can be shared by any entry.
- Graphics inputs and outputs are stored up to their last used slot, with unused slots in between stored as 0, so a gap round-trips. `SHFile_addEntrypoint` computes the stored count the same way.
- Register arrays: `[0]` (unbound) is stored through the array table. More than 32768 distinct array tables are refused, because the id has 15 bits.
- Payloads are shared by content: the writer finds candidates with a hash and then compares the bytes, so a collision never merges different payloads. A blob size of 0 or an index past `blobCount` is refused. `SHFile_read` keeps the sharing: `SHFile::payloads` holds each payload once, and every binary that uses it is a const ref into it.
- Array-table deduplication and lookup use an index while retaining first-appearance order in the serialized table.
- Register array counts (the product of all dimensions) and their sums saturate when checked against the binding limits, so a product that would overflow 64 bits is over every limit.
- Uniform names are looked up among the uniform names only: a uniform spelled like a define name or value is a separate string.
- `spirvVersion` is written from the SPIR-V binary's own header rather than from `SHBinaryInfo::spirvVersion`, so a
  binary changed or dropped after `SHFile_addBinary` still writes a file that reads back. A SPIR-V binary without a
  module header of version 1.0 to 1.6 is refused.
- The string table must fit `DLFile_read`'s automatic loading policy.
  The reader rejects a table with any deferred string, and the writer checks `DLFile_canReadFullyLoaded` before writing.
  oiDL owns the per-entry and aggregate allocation limits.
- The CRC32C starts at `SHHeader::uniqueDefines`, so it does not cover `compilerVersion`, `hash` or `sourceHash` (the fields before it). Covering them would change the format.
- The reader and writer compute that CRC32C incrementally using 16 KiB of scratch storage. The checksum pass rereads the serialized range without allocating a second copy of the whole file.

## Vendor merge

`SHFile_mergeVendorBinaries` (run by the shader compiler before it writes) merges binaries that match in everything but `vendorMask`: identifier, extensions, dormant extensions, payloads and reflection. The first one takes the OR of the masks and the entries that named any of them name it once. A pair stays apart while another binary of an equal identifier has a mask overlapping the merged one, as the lookup for those vendors would turn ambiguous.

## Quirks between DXIL and SPIRV

When combining DXIL and SPIRV binaries and/or switching binary type, there are a few quirks that are important to know:

- In DXIL, registers and elements in buffers all get flattened to a 1D array, even if they were from a 2D array. The array is effectively flattened. Combining a SPIRV input with a DXIL input will unflatten this array (since SPIRV maintains this info).
- In DXIL, samplers and textures are always separated, there exist no combined samplers. As such, they will be presented as two separate registers. When SPIRV is combined or used, it will merge the texture by name into a combined sampler. In this case, the separate sampler itself will not exist for SPIRV (only the texture ala combined sampler) but will for DXIL. In a DXIL+SPIRV merged binary, the texture is marked as combined sampler: EGfxRegisterType_IsCombinedSampler and the separate sampler will only be available with DXIL bindings.
- Registers are matched by name when combining, and a match has to be the same resource: texture dimension, SRV vs UAV (`IsWrite`), array flag and buffer kind all have to be equal, or the combine fails. Only the promotions in this list are allowed, and none of them depends on which file is first: sampler + sampler comparison state is a sampler comparison state, a constant buffer (DXIL) + push constants (SPIRV) is push constants, and the combined sampler flag is the union of both.
- SPIRV has the concept of subpass inputs, but DXIL doesn't. This means the bindings of input attachments should only be valid for SPIRV.
- DXIL has the concept of sampler comparison states, but SPIRV just sees them as samplers. If DXIL and SPIRV binaries are merged it will promote sampler register type to sampler comparison register type.
- DXIL has more info about the texture primitive than SPIRV, though SPIRV can have a format (which DXIL doesn't have). This means that formatId will always come from SPIRV and texture primitive from DXIL. SPIRV's texture primitive is unreliable for use for DXIL.
- When stripping SPIRV info from one that has both DXIL and SPIRV, it will keep the reflection data it gained from merging the two. This is intentional, as this would allow you to re-gain some reflection info that is missing from DXIL and keeps the reflection data consistent across two different splits. This is what `SHFile_split` (`OxC3 file split`) does; only the things that are genuinely per binary type are removed:
  - Binaries with no compiled code for the requested type, along with the entrypoints that are left pointing at nothing. An entrypoint annotated `[[oxc::binary()]]` with only the other type disappears this way.
  - Registers the other type had on its own. That is what puts the standalone DXIL sampler, the SPIRV subpass input and the `$Globals` / push constant pair (which combine never matched, since their names differ) back in the half they came from. A register belongs to a binary type when it has a binding for it, except a SPIRV push constant, which is in no descriptor set and so is recognized by its used flag instead.
  - Everything else, including the other type's bindings on a register that survives, is carried over untouched. A combined sampler stays flagged as one on the DXIL half and a promoted sampler comparison state stays promoted on the SPIRV half, so both halves keep answering the same way.
  - Extensions are not recomputed either, so a half can still claim Bindless that it no longer needs on its own. `SHBinaryIdentifier_equals` already ignores Bindless, UnboundArraySize and DynamicSamplers for exactly this reason.
  - A reflection-only oiSH is split per register alone. Which binary type a binary was for is expressed by which of its buffers carry code (ESHBinaryFlags is derived from that when writing), so stripping a file to reflection takes that with it and every binary and entrypoint has to be kept. The registers still carry their per binary type bindings, so each half is still the reflection that backend would have had.
- Combining DXIL and SPIRV underestimates dormant extensions, it could be possible a certain extension isn't present in DXIL or SPIRV, however if it can't be queried by the underlying format then it's impossible to tell. In this case, it will assume the extension the shader was compiled with is leading and so remove it from being dormant.
  - Dormant extensions include all extensions that are supported by the shader mode (DXIL or SPIRV) but that weren't detected. This allows easy merging of dormant extensions by just bitwise ANDing them and getting an underestimated version of dormant extensions.

## Changelog

0.1: Old ocore1 specification. Represented multiple shaders and had too much reflection information that is now irrelevant.

1.2: Basic format specification. Added support for various extensions, stages and binary types. Maps closer to real binary formats.

1.2(.1): No major bump, because no oiSH files exist in the wild yet. Made extensions per stage, made file format more efficient, now allowing multiple binaries to exist allowing 1 compile for all entries even for non lib formats. Added defines. Also swapped binaries and stages. Added include files (relative paths) and CRC32Cs for dirty checking. Also added a better language spec about what is legal to be contained in a oiSH file (SPIRV and DXIL subsets). Various extensions and abilities to use HLSL or GLSL specific features for all backends.

1.2(.2): No major bump, because no oiSH files exist in the wild yet. Added 'dormant' extension, which is an extension enabled by the shader compiler but isn't used by the final executable. If for example SPIRV and DXIL are merged, then only extensions present by both can be marked as dormant, because for example SER (Shader Execution Reordering) can be present in DXIL but is undetectable without writing custom code processing DXIL due to how a vendor extension encodes it. Due to this it could be possible that for example SER is enabled but isn't present in DXIL or SPIRV but since both are merged it (DXIL can't detect) it can't be certain that this extension is dormant. Same is true for SPIRV only extensions that DXIL doesn't have or vice versa.

1.2(.3): No major bump, no oiSH files exist in the wild yet. Added uniforms, which are like defines except they're not strings; they're a type, name and value. These are a replacement for defines and will allow the linker to take care of the shader variants rather than the defines. They're comparable to specialization constants (Vulkan) or linking library functions (DirectX). They will still store duplicate shader binaries, but will be quicker to compile.

1.2(.4): No major bump, no oiSH files exist in the wild yet. Optimized allocations when reading, fixed bug with callable shaders and added binary de-duplication.

1.2(.5): No major bump, no oiSH files exist in the wild yet. Added SHHeader::extensionCount (the writer's ESHExtension_Count), so readers that know about newer native extensions can automatically mark them dormant for files written before those extensions existed. Added the DescriptorHeap extension (full bindless: SM6.6 dynamic resources on DXIL, SPV_EXT_descriptor_heap on SPIRV), natively detected on both backends.

1.2(.5): No major bump, no oiSH files exist in the wild yet. Added the `[[oxc::binary("spv", "dxil")]]` entrypoint annotation for per-entrypoint backend selection (see OxC3_tool.md); absent = all supported backends, and it AND's with the backends the stage + extensions can be expressed on (e.g. ComputeDeriv/AtomicF32 are SPIRV-only). No format change: which backends an entrypoint targets is already expressed by which binaries its referenced SHBinaryInfo carry (ESHBinaryFlags). Also fixed DXIL reflection of opaque non-struct structured-buffer elements (RWStructuredBuffer&lt;float4&gt; whose $Element DXC leaves as D3D_SVT_VOID) and folded D3D_SHADER_REQUIRES_ADVANCED_TEXTURE_OPS into WriteMSTexture.

1.2(.6): No major bump, no oiSH files exist in the wild yet. Repurposed the trailing `SHHeader::padding` U16 as `flags`, persisting `ESHSettingsFlags` (see Header flags section). This adds `ESHSettingsFlags_ReflectionOnly`, marking an oiSH that carries reflection but no compiled binaries; it is what `OxC3 shader reflect` emits and what lets such a file load even though `SHFile_isComplete` is false. Backwards compatible: existing files wrote the padding as zero, which reads back as `ESHSettingsFlags_None`. The field is inside the hashed range, so the reflection-only state is integrity-checked.

1.2(.7): No major bump, no oiSH files exist in the wild yet. Added ESHExtension2, the extensions past ESHExtension's 32 bits, with ExperimentTier1 and ExperimentTier2: `BinaryInfoFixedSize` gains `extensions2` and `dormantExt2`, and `SHHeader` gains `extension2Count` (the writer's ESHExtension2_Count, held to 1 through 32 like extensionCount) and a padding U16. Not backwards compatible: both structs grew, so files written before read as invalid and are recompiled.

1.2(.8): No major bump, no oiSH files exist in the wild yet. A uniform's data is stored at its type's width, as `uniformData`'s size above always said: `ETypeId_getBytes` had taken an element's size from its data type instead of its stride, one byte for every unsigned type, two for every signed one and eight for every float. Not backwards compatible for files with uniforms: their data was laid out at those sizes, which the reader either refuses as out of bounds or reads at the wrong offsets, so they are recompiled. Files without uniforms are unchanged.

1.2(.9): No major bump, no oiSH files exist in the wild yet. Added ESHExtension2_IntegerDot4x8, which SPIR-V reflection detects; `SHHeader::extension2Count` is 3 from now on. Backwards compatible: a file with a count of 2 reads with it dormant, and a reader that doesn't know it refuses a binary that declares it.

1.2(.10): No major bump, no oiSH files exist in the wild yet. `BinaryInfoFixedSize::padding` is now `spirvVersion` (U4 major, minor of the SPIR-V binary's module header; 0 without SPIR-V), and a SPIR-V binary has to start with a module header (magic, version 1.0 to 1.6). Not backwards compatible for files with a SPIR-V binary: they stored 0 there, so they read as invalid and are recompiled. Files without SPIR-V are unchanged.

1.2(.11): No major bump, no oiSH files exist in the wild yet. Added ESHExtension2_ShaderClockSubgroup and ESHExtension2_ShaderClockDevice, which SPIR-V reflection detects per scope and whose DXIL exists per vendor; `SHHeader::extension2Count` is 5 from now on. A binary is identified by its identifier and its vendorMask, so one identifier holds a SPIR-V binary for every vendor and a DXIL binary per vendor. Backwards compatible: a file with a count of 4 reads the device scope dormant and one with a count of 3 both scopes, and a reader that doesn't know them refuses a binary that declares them.

1.2(.12): No major bump, no oiSH files exist in the wild yet. Binaries refer to their payload by index into a table of distinct payloads per binary type, so identical payloads of different identifiers are stored once: `SHHeader` gains `blobCount` (in the padding), `sizeTypes` now sizes the blobs and the per binary size and data fields are gone. Not backwards compatible: files written before read as invalid and are recompiled.
