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

//graphics/test/interface/test_graphics_host_memory.cpp
//
//GraphicsDevice/hostMemory: DeviceBuffers with EGraphicsResourceFlag_HostMemory, host memory the device reads over the
// bus without a CPU copy.
//A small one (below the dedicated threshold of 64 MiB) and a large one are filled through createBufferData with a
// pattern; after the next submit neither keeps cpuData, and test_read_bindless.hlsl reads 64 KiB windows of them (at the
// start, the middle and the end) through their bindless read handles into CPUBacked outputs, which must hold the
// pattern word for word.
//On a dedicated device the large buffer's bytes land in the process's shared memory usage and not in its video memory
// usage (GraphicsDeviceRef_getMemoryBudget), which is what keeps it out of video memory where ReBAR would map it there.
//HostMemoryRead (HostMemory with HostMemoryReadBit) is the same memory with CPU cached pages that
// DeviceBufferRef_hostMemory hands to the CPU: a 4 MiB one is read by the CPU word for word and by the device through
// its window, and one created without data is filled through DeviceBufferRef_hostMemoryWritable and read by both.
//Both kinds are also filled from a stream through createBufferStream, which releases the stream after the upload; the
// device reads the bytes the stream held.
//Refused: the bit without CPUAllocatedBit, with CPUBacked, CPUReadBit, ShaderWrite or ExposeBindlessWrite, with a usage,
// on a DeviceTexture and through createBuffer (no data to fill it), keepSource of a stream source; and markDirty after
// the upload, since it keeps no CPU copy and no source.
//GraphicsDevice/hostPlacement: where the memory of a HostMemory and a HostMemoryRead buffer lives.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/container/buffer.h"
	#include "types/container/memory_stream.h"
	#include "types/container/ref_ptr.h"
	#include "graphics/generic/device_allocator.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_texture.h"
}}

using namespace oxc::gfx;
using namespace oxc::c;
using namespace oxc::gfxtest;

namespace {

	constexpr U64 hostSmallBytes = (U64) 256 << 10;
	constexpr U64 hostLargeBytes = (U64) 80 << 20;
	constexpr U64 hostWindowBytes = (U64) 64 << 10;
	constexpr U64 hostReadBytes = (U64) 4 << 20;
	constexpr U32 hostSmallSeed = 0x13572468, hostLargeSeed = 0x2468ACE0, hostReadSeed = 0x0BADF00D;
	constexpr U32 hostWrittenSeed = 0x5EED1234;
	constexpr U32 hostStreamSeed = 0x7A11FACE, hostStreamReadSeed = 0x0DDBA11;

	//Word i of the buffer with this seed

	U32 hostWord(U32 seed, U64 i) noexcept {
		return (U32) (i * 2654435761u) ^ seed;
	}

	//The text of the error holds needle

	Bool hostErrorHas(const Error &err, const C8 *needle) noexcept {

		if(!err.errorStr)
			return false;

		for (U64 i = 0; err.errorStr[i]; ++i) {

			U64 j = 0;

			while(needle[j] && err.errorStr[i + j] == needle[j])
				++j;

			if(!needle[j])
				return true;
		}

		return false;
	}

	//A buffer with these flags and usage and its data is refused, naming HostMemoryBit

	void hostRefused(
		Test *t, Device &dev, const C8 *name, EDeviceBufferUsage usage, EGraphicsResourceFlag flags
	) {

		static const U32 words[64] = {};
		Buffer data = Buffer_createRefConst(words, sizeof(words));
		oxc::gfx::DeviceBuffer refused;
		Error err = Error_none();
		const Bool created = dev.createBufferData(usage, flags, name, &data, refused, nullptr, &err);

		Test_assert(t, name, !created && hostErrorHas(err, "HostMemoryBit"));
	}

	//A HostMemory buffer of bytes filled with the pattern of seed, its data moved in

	Bool hostCreate(
		Test *t, Device &dev, U64 bytes, U32 seed, const C8 *name, oxc::gfx::DeviceBuffer &out,
		EGraphicsResourceFlag memory = EGraphicsResourceFlag_HostMemory
	) {

		Buffer data = Buffer_createNull();

		if(!Test_assert(t, "hostData", Buffer_createUninitializedBytes(bytes, dev.alloc(), &data, &t->err)))
			return false;

		U32 *words = (U32*) data.ptrNonConst;

		for(U64 i = 0; i < bytes / 4; ++i)
			words[i] = hostWord(seed, i);

		//Bindful on a device without a bindless table, which doesn't change where the memory lives

		const EGraphicsResourceFlag shaderRead =
			dev.hasBindlessTable() ? EGraphicsResourceFlag_ShaderReadBindless : EGraphicsResourceFlag_ShaderRead;

		const Bool created = dev.createBufferData(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (memory | shaderRead),
			name, &data, out, nullptr, &t->err
		);

		Buffer_free(&data, dev.alloc());
		return Test_assert(t, name, created);
	}

	//A memory stream of bytes filled with the pattern of seed, which owns them. The caller drops its reference once a
	// buffer has taken its own; the type has to outlive the stream.

	Bool hostStream(
		Test *t, Device &dev, U64 bytes, U32 seed, const RefPtrType *type, StreamRef *&stream
	) {

		Buffer data = Buffer_createNull();

		if(!Test_assert(t, "hostStreamData", Buffer_createUninitializedBytes(bytes, dev.alloc(), &data, &t->err)))
			return false;

		U32 *words = (U32*) data.ptrNonConst;

		for(U64 i = 0; i < bytes / 4; ++i)
			words[i] = hostWord(seed, i);

		MemoryStreamRef *memory = nullptr;
		const Bool created = MemoryStream_createFromBuffer(&data, EMemoryStreamFlags_None, type, &memory, &t->err);

		if(created)
			stream = (StreamRef*) memory;

		else Buffer_free(&data, dev.alloc());

		return Test_assert(t, "hostStream", created);
	}

	//A 64 KiB window of a buffer the read shader copies out, and the seed of the buffer's pattern

	struct HostWindow {
		const oxc::gfx::DeviceBuffer *buffer;
		U32 seed;
		U64 offset;
	};

	//The block a buffer's memory lives in

	const DeviceMemoryBlock &hostBlock(Device &dev, const oxc::gfx::DeviceBuffer &buffer) {
		return deviceOf(dev.handle())->allocator.blocks.ptr[buffer.data()->resource.blockId];
	}
}

extern "C" void Test_graphicsHostMemory(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/hostMemory");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	//The refusals, which need no bindless table.
	//Without one, exposing a buffer to it is refused before the host memory rules are checked, so these are bindful there.

	const Bool bindless = dev.hasBindlessTable();

	const EGraphicsResourceFlag shaderRead =
		bindless ? EGraphicsResourceFlag_ShaderReadBindless : EGraphicsResourceFlag_ShaderRead;

	const EGraphicsResourceFlag host =
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemory | shaderRead);

	hostRefused(
		t, dev, "hostBitAlone", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemoryBit | shaderRead)
	);

	//The CPU read bit alone names HostMemoryBit as what it needs

	hostRefused(
		t, dev, "hostReadBitAlone", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemoryReadBit | shaderRead)
	);

	hostRefused(
		t, dev, "hostCPUBacked", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (host | EGraphicsResourceFlag_CPUBacked)
	);

	hostRefused(
		t, dev, "hostCPURead", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (host | EGraphicsResourceFlag_CPUReadBit)
	);

	hostRefused(
		t, dev, "hostShaderWrite", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemory | EGraphicsResourceFlag_ShaderRWBindful)
	);

	if(bindless)
		hostRefused(
			t, dev, "hostBindlessWrite", EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (host | EGraphicsResourceFlag_ExposeBindlessWrite)
		);

	else Test_print(t, "Device has no bindless descriptor table, skipping the ExposeBindlessWrite refusal");

	hostRefused(t, dev, "hostUsage", EDeviceBufferUsage_Vertex, host);

	//Without its data nothing could fill it

	{
		oxc::gfx::DeviceBuffer noData;
		Error err = Error_none();
		const Bool created =
			dev.createBuffer(EDeviceBufferUsage_None, host, "hostNoData", hostSmallBytes, noData, nullptr, &err);
		Test_assert(t, "hostNoData", !created && hostErrorHas(err, "createBufferData"));
	}

	{
		U32 texels[16] = {};
		Buffer texelRef = Buffer_createRefConst(texels, sizeof(texels));
		oxc::gfx::DeviceTexture texture;
		Error err = Error_none();

		const Bool created = dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemory | EGraphicsResourceFlag_ShaderRead),
			4, 4, 1, "hostTexture", &texelRef, texture, nullptr, &err
		);

		Test_assert(t, "hostTexture", !created && hostErrorHas(err, "HostMemoryBit"));
	}

	//A stream source is filled in at the first upload and then released, so keepSource, which would hold it for later
	// ranges, is refused for either kind and takes no reference on the stream

	const RefPtrType streamType = MemoryStream_makeType(dev.alloc());

	{
		StreamRef *source = nullptr;

		if(hostStream(t, dev, hostSmallBytes, hostStreamSeed, &streamType, source)) {

			const EGraphicsResourceFlag kinds[2] = {
				host, (EGraphicsResourceFlag) (host | EGraphicsResourceFlag_HostMemoryRead)
			};

			for(const EGraphicsResourceFlag kind : kinds) {

				oxc::gfx::DeviceBuffer kept;
				Error err = Error_none();
				const I64 sourceRefs = AtomicI64_load(&source->refCount);

				const Bool created = dev.createBufferStream(
					EDeviceBufferUsage_None, kind, "hostKeepSource", source, hostSmallBytes, kept, true, nullptr, &err
				);

				Test_assert(t, "hostKeepSourceRefused", !created && hostErrorHas(err, "keepSource"));
				Test_assert(t, "hostKeepSourceNoReference", AtomicI64_load(&source->refCount) == sourceRefs);
			}

			RefPtr_dec((RefPtr**) &source);
		}
	}

	//A refused create gives back what it took: the device is referenced once per buffer that exists

	{
		const I64 before = AtomicI64_load(&deviceRef->refCount);
		hostRefused(t, dev, "hostRefusedReference", EDeviceBufferUsage_None, EGraphicsResourceFlag_HostMemoryBit);
		Test_assert(t, "hostRefusedReferenceKept", AtomicI64_load(&deviceRef->refCount) == before);
	}

	if (!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping the host memory reads");
		return;
	}

	OwnedSHFile file(dev.alloc());

	if (!loadFile(t, "//OxC3_gtest/test_shaders/test_read_bindless.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping the host memory reads");
		return;
	}

	oxc::gfx::Pipeline pipeline;
	oxc::gfx::PipelineLayout layout;

	if(!computePipelinePush(t, dev, file.list, pipeline, layout))
		return;

	oxc::gfx::CommandList commandList, emptyList;

	if (
		!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)) ||
		!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)) ||
		!Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr)) ||
		!Test_assert(t, "endEmpty", emptyList.end(e_rr))
	)
		return;

	//Both buffers, and what the process uses of either memory before and after the large one landed

	const Bool dedicated = dev.info().type == EGraphicsDeviceType_Dedicated;
	const U64 localBefore = dev.getMemoryBudget(true), sharedBefore = dev.getMemoryBudget(false);

	oxc::gfx::DeviceBuffer small, large, readable, streamed, streamedRead;

	//Two buffers filled from a stream, the way a model's weights come from a file: the stream is read into the host
	// memory at the upload and released, so each holds no source after it

	{
		StreamRef *plain = nullptr, *cached = nullptr;

		const Bool madeStreams =
			hostStream(t, dev, hostSmallBytes, hostStreamSeed, &streamType, plain) &&
			hostStream(t, dev, hostSmallBytes, hostStreamReadSeed, &streamType, cached);

		const Bool madeBuffers = madeStreams && Test_assert(t, "hostStreamedCreate", dev.createBufferStream(
			EDeviceBufferUsage_None, host, "hostStreamed", plain, hostSmallBytes, streamed, false, nullptr, e_rr
		)) && Test_assert(t, "hostStreamedReadCreate", dev.createBufferStream(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (host | EGraphicsResourceFlag_HostMemoryRead),
			"hostStreamedRead", cached, hostSmallBytes, streamedRead, false, nullptr, e_rr
		));

		if(plain)
			RefPtr_dec((RefPtr**) &plain);

		if(cached)
			RefPtr_dec((RefPtr**) &cached);

		if(!madeBuffers)
			return;
	}

	if (
		!hostCreate(t, dev, hostSmallBytes, hostSmallSeed, "hostSmall", small) ||
		!hostCreate(
			t, dev, hostReadBytes, hostReadSeed, "hostReadable", readable, EGraphicsResourceFlag_HostMemoryRead
		) ||
		!hostCreate(t, dev, hostLargeBytes, hostLargeSeed, "hostLarge", large) ||
		!submitAndWait(t, dev, emptyList)
	)
		return;

	//A HostMemoryRead buffer created without data, whose owner writes it through the writable view: the CPU reads its writes
	// back and a shader reads them (below); a plain HostMemory buffer is still refused without data and has no
	// writable view

	oxc::gfx::DeviceBuffer written;

	if(!Test_assert(t, "hostWrittenCreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemoryRead | EGraphicsResourceFlag_ShaderReadBindless),
		"hostWritten", hostReadBytes, written, nullptr, e_rr
	)))
		return;

	//Memory the CPU can only read uncached (Vulkan without a host cached type) has no view for the CPU

	const Bool cachedRead = !readable.data()->resource.hostUncached;

	//A dedicated adapter has host cached and coherent system memory on both backends, so its buffer has the view

	if(dedicated)
		Test_assert(t, "hostReadViewOnDedicated", cachedRead && readable.hostMemory());

	Test_assert(t, "hostWrittenUncachedMatches", !written.data()->resource.hostUncached == cachedRead);

	if (cachedRead) {

		U32 *words = (U32*) written.hostMemoryWritable();
		Bool equal = !!words;

		for(U64 i = 0; words && i < hostReadBytes / 4; ++i)
			words[i] = hostWord(hostWrittenSeed, i);

		const U32 *back = (const U32*) written.hostMemory();
		equal &= !!back;

		for(U64 i = 0; back && i < hostReadBytes / 4; ++i)
			equal &= back[i] == hostWord(hostWrittenSeed, i);

		Test_assert(t, "hostWrittenCpuRead", equal);
	}

	else {
		Test_assert(t, "hostUncachedNoView", !written.hostMemory() && !written.hostMemoryWritable());
		Test_print(t, "No host cached memory type: the CPU views are absent, skipping the CPU reads");
	}

	{
		Test_assert(t, "hostWrittenNoCopy", !written.data()->cpuData.ptr);

		oxc::gfx::DeviceBuffer refused;

		Test_assert(t, "hostPlainWithoutDataRefused", !dev.createBuffer(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_HostMemory | EGraphicsResourceFlag_ShaderReadBindless),
			"hostPlain", hostReadBytes, refused, nullptr, nullptr
		));

		Test_assert(t, "hostPlainNoWritable", !small.hostMemoryWritable());
		Test_assert(t, "hostNullNoWritable", !DeviceBufferRef_hostMemoryWritable(nullptr));
	}

	const U64 localAfter = dev.getMemoryBudget(true), sharedAfter = dev.getMemoryBudget(false);

	Test_assert(t, "hostSmallNoCopy", !small.data()->cpuData.ptr);
	Test_assert(t, "hostLargeNoCopy", !large.data()->cpuData.ptr);

	const Bool budgets =
		localBefore != U64_MAX && localAfter != U64_MAX && sharedBefore != U64_MAX && sharedAfter != U64_MAX;

	if (dedicated && budgets) {
		Test_assert(t, "hostLargeInSharedMemory", sharedAfter >= sharedBefore + hostLargeBytes);
		Test_assert(t, "hostLargeNotInVideoMemory", localAfter < localBefore + hostLargeBytes / 4);
	}

	else Test_print(t, "Not a dedicated device or no memory budget: the placement checks are skipped");

	//HostMemoryRead: the CPU reads the bytes through the accessor, which a plain host buffer does not give

	if (cachedRead) {

		const U32 *words = (const U32*) readable.hostMemory();
		Bool equal = !!words;

		for(U64 i = 0; words && i < hostReadBytes / 4; ++i)
			equal &= words[i] == hostWord(hostReadSeed, i);

		Test_assert(t, "hostReadableCpuRead", equal);
	}

	Test_assert(t, "hostReadableNoCopy", !readable.data()->cpuData.ptr);
	Test_assert(t, "hostPlainNoAccessor", !small.hostMemory());
	Test_assert(t, "hostNullNoAccessor", !DeviceBufferRef_hostMemory(nullptr));

	//It keeps no CPU copy, so nothing can mark it dirty after the upload

	Test_assert(t, "hostMarkDirtyRefused", !small.markDirty(0, 0, nullptr));
	Test_assert(t, "hostMarkDirtyRangeRefused", !small.markDirty(256, 256, nullptr));
	Test_assert(t, "hostReadMarkDirtyRefused", !readable.markDirty(0, 0, nullptr));

	//A stream source is gone after the upload as well, so a mark on a streamed one is refused the same way

	Test_assert(t, "hostStreamedNoSource", !streamed.data()->cpuStream && !streamedRead.data()->cpuStream);
	Test_assert(t, "hostStreamedNoCopy", !streamed.data()->cpuData.ptr && !streamedRead.data()->cpuData.ptr);
	Test_assert(t, "hostStreamedMarkDirtyRefused", !streamed.markDirty(0, 0, nullptr));
	Test_assert(t, "hostStreamedRangeRefused", !streamed.markDirty(256, 256, nullptr));
	Test_assert(t, "hostStreamedReadMarkDirtyRefused", !streamedRead.markDirty(0, 0, nullptr));

	//The windows: the small buffer's start and end, the large one's start, middle and end

	const HostWindow windows[9] = {
		{ &small, hostSmallSeed, 0 },
		{ &small, hostSmallSeed, hostSmallBytes - hostWindowBytes },
		{ &large, hostLargeSeed, 0 },
		{ &large, hostLargeSeed, hostLargeBytes / 2 + 4 },
		{ &large, hostLargeSeed, hostLargeBytes - hostWindowBytes },
		{ &readable, hostReadSeed, hostReadBytes / 2 },
		{ &streamed, hostStreamSeed, hostSmallBytes - hostWindowBytes },
		{ &streamedRead, hostStreamReadSeed, 0 },
		{ &written, hostWrittenSeed, hostReadBytes / 2 }
	};

	//The refilled buffer holds its pattern only where the CPU could write it

	const U32 windowCount = cachedRead ? 9 : 8;

	oxc::gfx::DeviceBuffer outputs[9];

	for(U32 i = 0; i < windowCount; ++i)
		if(!Test_assert(t, "hostOutput", dev.createBuffer(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
			"hostOutput", hostWindowBytes, outputs[i], nullptr, e_rr
		)))
			return;

	if(!Test_assert(t, "begin", commandList.begin(true, e_rr)))
		return;

	for (U32 i = 0; i < windowCount; ++i) {

		const U32 push[4] = { windows[i].buffer->readHandle(), outputs[i].writeHandle(), (U32) windows[i].offset, 0 };

		oxc::gfx::CommandScope scope = commandList.scope(
			{
				Transition{ .resource = windows[i].buffer->handle(), .stage = EPipelineStage_Compute },
				Transition{ .resource = outputs[i].handle(), .stage = EPipelineStage_Compute, .isWrite = true }
			},
			i + 1, {}, e_rr
		);

		Test_assert(t, "scope", (Bool) scope);
		Test_assert(t, "pipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "push", scope.setPushConstants(push, e_rr));
		Test_assert(t, "dispatch", scope.dispatch1D((U32) (hostWindowBytes / 4 / 64), e_rr));
		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	if(!Test_assert(t, "end", commandList.end(e_rr)) || !submitAndWait(t, dev, commandList))
		return;

	for (U32 i = 0; i < windowCount; ++i) {

		if(!pullBuffer(t, dev, emptyList, outputs[i]))
			return;

		const U32 *words = (const U32*) outputs[i].data()->cpuData.ptr;
		Bool equal = true;

		for(U64 j = 0; j < hostWindowBytes / 4; ++j)
			equal &= words[j] == hostWord(windows[i].seed, windows[i].offset / 4 + j);

		Test_assert(
			t,
			i < 2 ? "hostSmallRead" : (
				i < 5 ? "hostLargeRead" : (i == 5 ? "hostReadableRead" : (i < 8 ? "hostStreamedRead" : "hostWrittenRead"))
			),
			equal
		);
	}
}

//Where the memory of a HostMemory and a HostMemoryRead buffer lives, from the block each one got.
//Its allocationTypeExt tells video memory (bit 0, both backends) from shared memory, and on Vulkan the memory type's
// host cached bit (bit 3).
//Each one has a block of its own whatever its size, since shared blocks hold neither; at 4 bytes (below the driver's
// alignment, 64 on lavapipe) that block holds one allocation at offset 0, so it asks for no alignment.
//A HostMemoryRead buffer on a dedicated adapter has its CPU view, which is what its CPU cached pages are for (D3D12: a
// custom heap in L0 with WRITE_BACK pages; Vulkan: a host cached and coherent memory type), a plain one has none.

extern "C" void Test_graphicsHostPlacement(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/hostPlacement");

	Device dev = Device::share(deviceRef);

	const U64 sizes[3] = { 4, (U64) 64 << 10, hostReadBytes };
	const Bool dedicated = dev.info().type == EGraphicsDeviceType_Dedicated;

	for(U32 i = 0; i < 3; ++i) {

		oxc::gfx::DeviceBuffer read, plain;

		if (
			!hostCreate(t, dev, sizes[i], 1, "hostPlacementRead", read, EGraphicsResourceFlag_HostMemoryRead) ||
			!hostCreate(t, dev, sizes[i], 2, "hostPlacementPlain", plain)
		)
			return;

		const DeviceMemoryBlock &readBlock = hostBlock(dev, read);
		const DeviceMemoryBlock &plainBlock = hostBlock(dev, plain);

		Test_assert(t, "hostPlacementReadDedicated", readBlock.isDedicated);
		Test_assert(t, "hostPlacementPlainDedicated", plainBlock.isDedicated);

		if(dedicated) {
			Test_assert(t, "hostPlacementReadHost", !(readBlock.allocationTypeExt & 1));
			Test_assert(t, "hostPlacementPlainHost", !(plainBlock.allocationTypeExt & 1));
		}

		//The CPU's view exists exactly where the memory is cached

		const Bool hasView = !!read.hostMemory();

		Test_assert(t, "hostPlacementPlainNoView", !plain.hostMemory());

		if(dedicated)
			Test_assert(t, "hostPlacementReadCachedView", hasView && !read.data()->resource.hostUncached);

		if(dev.api() == EGraphicsApi_Vulkan)
			Test_assert(t, "hostPlacementReadCached", hasView == !!(readBlock.allocationTypeExt & 8));
	}
}
