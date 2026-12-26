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

//graphics/generic/resource.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"
#include "types/math/vec2.h"
#include "types/container/list.h"
#include "types/container/texture_format.h"
#include "types/container/stream.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct RefPtr RefPtr;
typedef RefPtr GraphicsDeviceRef;
typedef RefPtr GraphicsResourceRef;            //UnifiedTexture or DeviceTexture. This isn't a RefPtr<GraphicsResource>

typedef struct GraphicsDevice GraphicsDevice;

typedef enum EGraphicsResourceFlag {

	EGraphicsResourceFlag_None                      = 0,

	EGraphicsResourceFlag_ShaderRead                = 1 << 0,        //Can be read by shaders; excluding constant buffers
	EGraphicsResourceFlag_ShaderWrite               = 1 << 1,        //Can be written by shaders
	EGraphicsResourceFlag_ExposeBindlessRead        = 1 << 2,        //Expose descriptor(s) to bindless DescriptorTable (read)
	EGraphicsResourceFlag_ExposeBindlessWrite       = 1 << 3,        //Expose descriptor(s) to bindless DescriptorTable (RW)

	EGraphicsResourceFlag_InternalWeakDeviceRef     = 1 << 4,        //Only for internal use in device

	EGraphicsResourceFlag_CPUBacked                 = 1 << 5,        //Keep a CPU side copy texture for read/write operations
	EGraphicsResourceFlag_CPUAllocatedBit           = 1 << 6,        //Keep entirely on CPU

	//CPU readable memory (D3D12 readback heap), only used internally for the pullRegion staging buffer.
	//Vulkan reuses the CPU allocated memory type, which is host visible either way.

	EGraphicsResourceFlag_CPUReadBit                = 1 << 7,

	//A Swapchain whose images this device ALLOCATED, rather than ones a presentation engine handed it.
	//
	//Set for a swapchain over a VIRTUAL window, which has no surface to acquire from and nothing to present to,
	// so its images are ordinary render targets and the frame ends in memory.
	//Everything above the backend treats it as a swapchain regardless,
	// which is what lets one renderer drive a window and a headless server unchanged.
	//Only for internal use; GraphicsDeviceRef_createSwapchain sets it from the window's type.

	EGraphicsResourceFlag_InternalOwnsImages        = 1 << 8,

	//A buffer in host memory that the device reads over the bus, never in video memory; set it through HostMemory.
	//Only for a DeviceBuffer of usage None, filled at create (createBufferData or createBufferStream), without a CPU copy.
	//CPUBacked, CPUReadBit, ShaderWrite and ExposeBindlessWrite are refused, and so are textures.

	EGraphicsResourceFlag_HostMemoryBit             = 1 << 9,

	//HostMemory with CPU cached pages, which the CPU reads and writes through DeviceBufferRef_hostMemory(Writable).
	//Set it through HostMemoryRead; createBuffer accepts it without data.
	//Not CPUReadBit, the internal staging memory pullRegion reads back into.

	EGraphicsResourceFlag_HostMemoryReadBit         = 1 << 10,

	//Video memory the OS may move to host memory before the device's other video memory when the adapter runs short (a
	// cache whose contents also live elsewhere): the resource gets memory of its own, sized to it, at a low residency
	// priority (D3D12 D3D12_RESIDENCY_PRIORITY_LOW on its committed resource; Vulkan priority 0.25 on its own allocation
	// where VK_EXT_memory_priority is enabled, a hint the driver may ignore).
	//The OS demotes a process's memory in its residency priority order, so the order between the resources is what decides
	// which of them is read over the bus while another process holds part of the adapter.
	//A DeviceBuffer or an app-created texture (DeviceTexture, RenderTexture, DepthStencil) in video memory: it refuses
	// CPUAllocatedBit and CPUReadBit (so HostMemory too). Swapchain images are not app-allocated and refuse it; a demoted
	// render target or depth stencil drops to Low, below the High a dedicated one that is not demoted gets.

	EGraphicsResourceFlag_DemoteFirst               = 1 << 11,

	EGraphicsResourceFlag_CPUAllocated              = EGraphicsResourceFlag_CPUBacked | EGraphicsResourceFlag_CPUAllocatedBit,

	EGraphicsResourceFlag_HostMemory                =
		EGraphicsResourceFlag_CPUAllocatedBit | EGraphicsResourceFlag_HostMemoryBit,

	EGraphicsResourceFlag_HostMemoryRead            =
		EGraphicsResourceFlag_CPUAllocatedBit | EGraphicsResourceFlag_HostMemoryBit |
		EGraphicsResourceFlag_HostMemoryReadBit,

	EGraphicsResourceFlag_ShaderRWBindful           =
		EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_ShaderWrite,

	EGraphicsResourceFlag_ShaderReadBindless        =
		EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_ExposeBindlessRead,

	EGraphicsResourceFlag_ExposeBindless            =
	EGraphicsResourceFlag_ExposeBindlessRead | EGraphicsResourceFlag_ExposeBindlessWrite,

	EGraphicsResourceFlag_ShaderWriteBindless       =
		EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_ExposeBindlessWrite,

	EGraphicsResourceFlag_ShaderRWBindless          =
		EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_ShaderReadBindless,

} EGraphicsResourceFlag;

typedef U16 GraphicsResourceFlag;

typedef enum EResourceType {
	EResourceType_Undefined,
	EResourceType_DeviceTexture,                    //Texture only copyable (no RTV, DSV or UAV)
	EResourceType_RenderTargetOrDepthStencil,       //Also depth stencil
	EResourceType_DeviceBuffer,                     //Any buffer type
	EResourceType_Swapchain,
	EResourceType_Count
} EResourceType;

extern const C8 *EResourceType_names[EResourceType_Count];

typedef struct BufferRange {
	U64 startRange;
	U64 endRange;
} BufferRange;

typedef struct TextureRange {
	U16 startRange[3];
	U16 endRange[3];
	U16 levelId;
	U16 planeId;        //Plane of a multi planar format: 0 = first plane (depth), 1 = stencil of a combined format
} TextureRange;

typedef struct ImageRange {
	U32 levelId;        //Set to U32_MAX to indicate all levels, otherwise indicates specific index.
	U32 layerId;        //Set to U32_MAX to indicate all layers, otherwise indicates specific index.
} ImageRange;

typedef union ResourceRange {
	BufferRange buffer;
	ImageRange image;
} ResourceRange;

U16 TextureRange_width(TextureRange r);
U16 TextureRange_height(TextureRange r);
U16 TextureRange_length(TextureRange r);

typedef union DevicePendingRange {
	BufferRange buffer;
	TextureRange texture;
} DevicePendingRange;

//Reading back from the device (pullRegion).
//The callback fires once the frame containing the read completed and the data landed in the resource's cpuData.
//resource is the RefPtr* the pull was queued on.
//The pointer parameters are void* because C++ sees the C structs inside a wrapper namespace, which changes the
// function type's identity, and -fsanitize=function checks that identity on every indirect call;
// void* names the same type in both languages, so an implementation on either side stays a true match.

typedef void (*DevicePullCallback)(void *resource, void *context);

//Same timing, but for textures without a cpuData to land in (RenderTexture, DepthStencil, Swapchain).
//data is the Buffer* holding the region in tight rows; it belongs to the runtime, so move it out to keep it,
// anything left in it is freed right after the callback returns.
//The buffer is allocated when the pull is queued, so by the time the callback fires it always holds data.

typedef void (*TexturePullCallback)(void *resource, void *data, void *context);

//A pull whose destination is a stream rather than the resource's cpuData.
//Carries whether the bytes landed, because a stream write happens after the GPU is done and can still fail
// (a full disk, an IO error) where a copy into cpuData cannot.
//Bool rather than a pointer for the same reason the others take void*: a builtin names one type in both
// languages, so the identity -fsanitize=function compares stays a match across the wrapper boundary.

typedef void (*DeviceStreamPullCallback)(void *resource, Bool ok, void *context);

typedef struct DevicePendingPull {

	RefPtr *resource;                //Strong ref, released after the callback ran

	//Which member is live follows from stream and from the resource's type: a pull with a stream uses
	// streamCallback, otherwise resources that land in their own cpuData (DeviceBuffer, DeviceTexture) use
	// callback and the rest hand their data over through textureCallback.

	union {
		DevicePullCallback callback;             //Optional
		TexturePullCallback textureCallback;
		DeviceStreamPullCallback streamCallback;
	};

	void *context;

	DevicePendingRange range;

	//Where the region goes instead of cpuData. Strong ref, released with resource; NULL for a cpuData pull.

	StreamRef *stream;
	U64 streamOffset;

	U64 stagingOffset;               //Into stagingReadback, only valid once recorded
	U64 rowPitch;                    //Row stride in readback memory for textures, byte count for buffers

	//The tight destination for pulls without a cpuData, allocated when the pull is queued so completion can't fail

	Buffer textureData;

	//Strong ref to the readback buffer the pull was recorded into, only set once in flight.
	//A grow, a shrink or reserveReadback swaps the device's ring, so completion has to read the buffer the GPU wrote.

	RefPtr *stagingReadback;

	Bool abandoned;               //Set when the frame that recorded the copies never ran
	U8 padding[7];

} DevicePendingPull;

TList(DevicePendingPull);

typedef struct DeviceResourceVersion {

	RefPtr *resource;        //SwapchainRef
	U64 version;

	I32x2 size;
	ETextureFormatId format;
	U32 padding;

} DeviceResourceVersion;

TList(DeviceResourceVersion);

//Correct usage of this "base class":
//ChildObject -> GraphicsResource -> NextResource -> ExtStruct
//Example:    DeviceTexture -> GraphicsResource -> UnifiedTexture -> XXManagedImage[N] (e.g. VkManagedImage)
//            DeviceBuffer -> GraphicsResource -> DeviceBufferExt
typedef struct GraphicsResource {

	GraphicsDeviceRef *device;

	U64 size;                               //CPU sized visible memory size

	U64 blockOffset;

	U32 blockId;

	GraphicsResourceFlag flags;
	U8 type;                                //EResourceType
	Bool allocated;

	void *mappedMemoryExt;                  //API specific memory range. Don't write/read from this address

	void *debugExt;                         //Debug information

	U64 deviceAddress;                      //Contains the memory address on the device if available (otherwise 0)

	Bool hostUncached;                      //HostMemoryRead memory the CPU can only read uncached, so hostMemory returns NULL
	U8 padding[7];                          //Padding to 16-byte to allow next element to have vectors

} GraphicsResource;

//Pass NULL for resourceRef after removing the resource from the pending list.

void GraphicsResource_free(GraphicsResource *resource, RefPtr *resourceRef);

#ifdef __cplusplus
	}
#endif
