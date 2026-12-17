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

//graphics/test/interface/test_graphics_resources.cpp
//
//Resource modules: texture predicates, samplers and uploads, pipeline layouts and
// shader reflection (23, 25, 26, 27). These need a live device.
//Written against the C++ layer (graphics/graphics.hpp) rather than the C API.
//Same coverage as the C module it replaces, minus the teardown: every handle here releases itself, so there
//is no clean label, no goto chain and no ordered list of RefPtr_dec calls to keep in step with the locals.
//What is left is the test.

#include "graphics/graphics.hpp"

//memory_stream.h and file.h enter oxc::c in the order types/container/memory_stream.hpp and platforms/file.hpp
//establish for them; graphics.hpp already supplied every pre-include those two headers need.

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
	#include "types/container/memory_stream.h"
	#include "platforms/file.h"
	#include "graphics/generic/device_internal.h"
}}

//SHFile and DescriptorLayoutInfo are plain C structs with no wrapper, so they get a local guard rather than a
//manual free on every exit path.

namespace {

	//graphics.hpp already has the guard these were: OwnedList frees its list on every exit path, error
	//returns included.

	using OwnedSHFile = oxc::gfx::OwnedList<oxc::c::SHFile>;
	using OwnedLayoutInfo = oxc::gfx::OwnedList<oxc::c::DescriptorLayoutInfo>;

	//The registry's index counts exactly what its list holds, and finds every entry on its own slot.

	oxc::c::Bool registryAgrees(const oxc::c::GraphicsDevice *device) {

		const oxc::c::HashSetLiveResource &live = device->liveResources;

		if(live.index.count != live.list.length)
			return false;

		for(oxc::c::U64 i = 0; i < live.list.length; ++i)
			if(oxc::c::HashSetLiveResource_find(&live, &live.list.ptr[i].resource) != i)
				return false;

		return true;
	}
}

// -- Resource registry ------------------------------------------------------------

//What a lost device names a fault with (docs/graphics_api.md, "Device loss"): an address inside a buffer resolves to
// that buffer and the offset into it, a neighbour's address never to the wrong one, and a freed buffer is still named,
// as freed, since a fault in its old memory is what the registry is for.
//A Vulkan buffer only has a device address with buffer device address, so without one the address checks skip.

extern "C" void Test_graphicsResourceRegistry(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;

	Test_setModule(t, "Resource registry");

	Device dev = Device::share(deviceRef);
	DeviceBuffer a, b;

	Test_assert(t, "createA", dev.createBuffer(
		c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRWBindful, "Registry A", 4096, a, nullptr, e_rr
	));

	Test_assert(t, "createB", dev.createBuffer(
		c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRWBindful, "Registry B", 4096, b, nullptr, e_rr
	));

	if(!a || !b)
		return;

	const c::U64 addressA = a.data()->resource.deviceAddress;
	const c::U64 addressB = b.data()->resource.deviceAddress;

	const c::Allocator *alloc = c::GraphicsDeviceRef_getAlloc(deviceRef);
	c::CharString str = c::CharString_createNull();

	//The address checks need both addresses; the stats and breadcrumbs below run either way

	const c::Bool hasAddresses = addressA && addressB;

	if(!hasAddresses)
		c::Test_print(t, "Resource registry: no device addresses, the address lookups are skipped");

	//Non owning: compared only against a and b, which this test keeps alive.

	c::WeakRefPtr *found = nullptr;
	c::U64 offset = 0;

	if (hasAddresses) {

		Test_assert(t, "findA", c::GraphicsDeviceRef_findResourceByAddress(deviceRef, addressA + 64, &found, &offset));
		Test_assert(t, "findAIsA", found == a.handle() && offset == 64);

		Test_assert(t, "findB", c::GraphicsDeviceRef_findResourceByAddress(deviceRef, addressB + 4095, &found, &offset));
		Test_assert(t, "findBIsB", found == b.handle() && offset == 4095);

		//The byte past A's end is not A, whatever else may live there.

		found = nullptr;
		c::GraphicsDeviceRef_findResourceByAddress(deviceRef, addressA + 4096, &found, &offset);
		Test_assert(t, "pastAIsNotA", found != a.handle());
	}

	b.release();

	//Freed: no longer found as live, but still named for a fault in its old memory.

	if (hasAddresses) {

		found = nullptr;
		c::GraphicsDeviceRef_findResourceByAddress(deviceRef, addressB + 16, &found, &offset);
		Test_assert(t, "freedNotLive", found == nullptr || found == a.handle());

		Test_assert(t, "freedDescribed", c::GraphicsDevice_describeResource(
			RefPtr_data(deviceRef, c::GraphicsDevice), addressB + 16, 0, &str, alloc, e_rr
		));

		const c::CharString expectFreed = c::CharString_createRefCStrConst("freed");
		const c::CharString expectName = c::CharString_createRefCStrConst("Registry B");

		Test_assert(t, "freedNamed",
			c::CharString_containsStringSensitive(&str, &expectFreed, 0, c::CharString_length(str)) &&
			c::CharString_containsStringSensitive(&str, &expectName, 0, c::CharString_length(str))
		);

		c::CharString_free(&str, alloc);
	}

	//Memory stats name the live buffer, and not the freed one

	Test_assert(t, "memoryStats", c::GraphicsDeviceRef_getMemoryStats(deviceRef, alloc, &str, e_rr));

	const c::CharString expectLive = c::CharString_createRefCStrConst("\"Registry A\"");
	const c::CharString expectGone = c::CharString_createRefCStrConst("\"Registry B\"");

	Test_assert(t, "memoryStatsNamed",
		c::CharString_containsStringSensitive(&str, &expectLive, 0, c::CharString_length(str)) &&
		!c::CharString_containsStringSensitive(&str, &expectGone, 0, c::CharString_length(str))
	);

	c::CharString_free(&str, alloc);

	//Breadcrumbs, where the device has them (a debug device does): each scope of a submit is recorded under its id,
	// and once the submit completed its slot reads 2, ended. A lost device would leave the scope it was in at 1.

	c::GraphicsDevice *device = RefPtr_data(deviceRef, c::GraphicsDevice);

	if(!device->breadcrumbs) {
		c::Test_print(t, "Resource registry: no breadcrumbs on this device, their checks are skipped");
		return;
	}

	const c::ImageRange all{ c::U32_MAX, c::U32_MAX };
	RenderTexture target;
	CommandList list;

	if(!Test_assert(t, "breadcrumbTarget", dev.createRenderTexture(
		16, 16, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Breadcrumb target", target,
		c::EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "breadcrumbList", dev.createCommandList(4 * c::KIBI, 16, 8, list, true, e_rr)))
		return;

	Test_assert(t, "breadcrumbBegin", list.begin(true, e_rr));

	for(c::U32 id = 71; id <= 72; ++id) {
		CommandScope scope = list.scope({}, id, {}, e_rr);
		Test_assert(t, "breadcrumbScope", (c::Bool) scope);
		Test_assert(t, "breadcrumbClear", scope.clearImagef(c::F32x4_zero(), all, target.handle(), e_rr));
		Test_assert(t, "breadcrumbScopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "breadcrumbEnd", list.end(e_rr));

	if(!Test_assert(t, "breadcrumbSubmit", dev.submit({ &list }, {}, 0, 0, e_rr)))
		return;

	if(!Test_assert(t, "breadcrumbWait", dev.wait(e_rr)))
		return;

	//The frame this submit used holds 71 and 72 next to each other, between the uploads (first) and the readbacks
	// (last) every submit records. Every slot of it, those two included, has to read ended.

	c::Bool recorded = false, ended = true;

	for(c::U32 f = 0; f < device->framesInFlight && !recorded; ++f) {

		const c::ListU32 scopes = device->breadcrumbScopes[f];

		for(c::U64 j = 0; j + 1 < scopes.length && !recorded; ++j)
			recorded = scopes.ptr[j] == 71 && scopes.ptr[j + 1] == 72;

		if(!recorded)
			continue;

		recorded =
			scopes.ptr[0] == GRAPHICS_BREADCRUMB_UPLOADS && scopes.ptr[scopes.length - 1] == GRAPHICS_BREADCRUMB_READBACKS;

		for(c::U64 j = 0; j < scopes.length; ++j)
			ended &= device->breadcrumbs[(c::U64) f * GRAPHICS_BREADCRUMBS + j] == 2;
	}

	Test_assert(t, "breadcrumbScopesRecorded", recorded);
	Test_assert(t, "breadcrumbScopesEnded", recorded && ended);
}

// -- Resource registry set ---------------------------------------------------------

//The registry is a set keyed on the resource. Buffers past the small mode and past the first slot array are registered,
// then freed out of order so the swap erases move entries around: the index has to keep agreeing with the list, a
// freed resource is no longer found, and the freed ring names the last one freed.
//A resource registers once, so registering a live one again is refused and leaves the registry as it was.

extern "C" void Test_graphicsResourceRegistrySet(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;

	Test_setModule(t, "Resource registry set");

	Device dev = Device::share(deviceRef);
	c::GraphicsDevice *device = RefPtr_data(deviceRef, c::GraphicsDevice);

	static const c::U32 count = 64;

	DeviceBuffer buffers[count];
	char name[] = "Registry set 00";

	const c::U64 baseline = device->liveResources.list.length;

	Test_assert(t, "agreesBefore", registryAgrees(device));

	for(c::U32 i = 0; i < count; ++i) {

		name[13] = (char) ('0' + i / 10);
		name[14] = (char) ('0' + i % 10);

		if(!Test_assert(t, "createBuffer", dev.createBuffer(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRWBindful, name, 256, buffers[i], nullptr, e_rr
		)))
			return;
	}

	Test_assert(t, "registeredAll", device->liveResources.list.length == baseline + count);
	Test_assert(t, "agreesAfterGrowth", registryAgrees(device));

	c::Bool allFound = true;

	for(c::U32 i = 0; i < count; ++i) {

		const c::WeakRefPtr *key = buffers[i].handle();
		const c::U64 index = c::HashSetLiveResource_find(&device->liveResources, &key);

		allFound &= index != c::U64_MAX && device->liveResources.list.ptr[index].resource == key;
	}

	Test_assert(t, "allFound", allFound);

	//Registering a live resource again changes nothing, and the name the refused entry carried is freed.

	const c::CharString duplicate = c::CharString_createRefCStrConst("Registry duplicate");

	Test_assert(t, "doubleRegisterRefused", !c::GraphicsDevice_registerResource(
		device, buffers[0].handle(), 0, &duplicate, nullptr
	));

	Test_assert(t, "doubleRegisterLeftNothing", (
		device->liveResources.list.length == baseline + count && registryAgrees(device)
	));

	//Every third first, then the rest from the back

	const c::WeakRefPtr *freedKeys[count];
	c::U32 lastFreed = 0;

	for(c::U32 i = 0; i < count; i += 3) {
		freedKeys[i] = buffers[i].handle();
		buffers[i].release();
		lastFreed = i;
	}

	Test_assert(t, "agreesAfterThirds", registryAgrees(device));

	for(c::U32 i = count; i > 0; --i) {

		const c::U32 j = i - 1;

		if(!(j % 3))
			continue;

		freedKeys[j] = buffers[j].handle();
		buffers[j].release();
		lastFreed = j;
	}

	Test_assert(t, "emptied", device->liveResources.list.length == baseline);
	Test_assert(t, "agreesAfterAll", registryAgrees(device));

	c::Bool noneFound = true;

	for(c::U32 i = 0; i < count; ++i)
		noneFound &= c::HashSetLiveResource_find(&device->liveResources, &freedKeys[i]) == c::U64_MAX;

	Test_assert(t, "noneFound", noneFound);

	//The ring holds the newest 32 frees, so the last one is named by its newest slot, and a lookup by its API object
	// reports it as freed.

	const c::FreedResource freed =
		device->freedResources[(device->freedResourceNext + GRAPHICS_FREED_RESOURCES - 1) % GRAPHICS_FREED_RESOURCES];

	name[13] = (char) ('0' + lastFreed / 10);
	name[14] = (char) ('0' + lastFreed % 10);

	Test_assert(t, "ringNamesLastFreed", (
		freed.freedAt && freed.type == c::EResourceType_DeviceBuffer && c::CharString_equalsCStringSensitive(&freed.name, name)
	));

	const c::Allocator *alloc = c::GraphicsDeviceRef_getAlloc(deviceRef);
	c::CharString str = c::CharString_createNull();

	Test_assert(t, "ringDescribed", c::GraphicsDevice_describeResource(device, 0, freed.apiObject, &str, alloc, e_rr));

	const c::CharString expectFreed = c::CharString_createRefCStrConst("freed");

	Test_assert(t, "ringDescribedAsFreed", (
		c::CharString_containsStringSensitive(&str, &expectFreed, 0, c::CharString_length(str)) &&
		c::CharString_containsStringSensitive(&str, &freed.name, 0, c::CharString_length(str))
	));

	c::CharString_free(&str, alloc);
}

// -- 23. TextureRef predicates and accessors -------------------------------------

//These decide what a resource is allowed to be used as, so they gate real behaviour rather than only describing it.
//isRenderTargetWritable is what clearImages and the color attachments check, and isDepthStencil is what tells a
// depth attachment apart from a color one, so getting either wrong silently misroutes a resource.

extern "C" void Test_graphicsTextureRef(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;

	Test_setModule(t, "TextureRef");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	//Declared so the destructors unwind in the order the old clean block released them: buffer, then the depth
	//stencil, then the render texture.

	RenderTexture renderTexture;
	DepthStencil depthStencil;
	DeviceBuffer buffer;

	Test_assert(t, "createRenderTexture", dev.createRenderTexture(
		32, 16, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Predicate render texture", renderTexture,
		c::EMSAASamples_Off, nullptr, e_rr
	));

	Test_assert(t, "createDepthStencil", dev.createDepthStencil(
		32, 16, c::EDepthStencilFormat_D32, false, "Predicate depth stencil", depthStencil, c::EMSAASamples_Off, e_rr
	));

	Test_assert(t, "createBuffer", dev.createBuffer(
		c::EDeviceBufferUsage_Vertex, c::EGraphicsResourceFlag_None, "Predicate buffer", 256, buffer, nullptr, e_rr
	));

	if(!renderTexture || !depthStencil || !buffer)
		return;

	//Every predicate below answers for a NULL ref as well, which a wrapper holding a valid handle cannot
	// express, so the whole group stays on the C entry point and borrows each handle().

	//A texture is anything that resolves to a unified texture, which a buffer never does

	Test_assert(t, "renderIsTexture", renderTexture.isTexture());
	Test_assert(t, "depthIsTexture", depthStencil.isTexture());
	Test_assert(t, "bufferIsNotTexture", !c::TextureRef_isTexture(buffer.handle()));
	Test_assert(t, "nullIsNotTexture", !c::TextureRef_isTexture(nullptr));

	//Depth is decided by the object kind, not by the format it happens to carry

	Test_assert(t, "depthIsDepthStencil", depthStencil.isDepthStencil());
	Test_assert(t, "renderIsNotDepthStencil", !renderTexture.isDepthStencil());
	Test_assert(t, "bufferIsNotDepthStencil", !c::TextureRef_isDepthStencil(buffer.handle()));
	Test_assert(t, "nullIsNotDepthStencil", !c::TextureRef_isDepthStencil(nullptr));

	//Only render textures and swapchains can be written as a render target, so a depth stencil is excluded here
	// even though it is a perfectly valid attachment

	Test_assert(t, "renderIsWritable", renderTexture.isRenderTargetWritable());
	Test_assert(t, "depthIsNotWritable", !depthStencil.isRenderTargetWritable());
	Test_assert(t, "bufferIsNotWritable", !c::TextureRef_isRenderTargetWritable(buffer.handle()));
	Test_assert(t, "nullIsNotWritable", !c::TextureRef_isRenderTargetWritable(nullptr));

	//The unified texture is what every command reads dimensions and ownership from

	const c::UnifiedTexture render = renderTexture.unifiedTexture();
	const c::UnifiedTexture depth = depthStencil.unifiedTexture();

	Test_assert(t, "renderSize", render.width == 32 && render.height == 16);
	Test_assert(t, "renderDevice", render.resource.device == deviceRef);
	Test_assert(t, "renderFormat", render.textureFormatId == (c::U8) c::ETextureFormatId_RGBA8 && !render.depthFormat);

	Test_assert(t, "depthSize", depth.width == 32 && depth.height == 16);
	Test_assert(t, "depthFormat", depth.depthFormat == (c::U8) c::EDepthStencilFormat_D32);

	//A resource that isn't a texture resolves to nothing rather than being reinterpreted as one

	const c::UnifiedTexture fromBuffer = c::TextureRef_getUnifiedTexture(buffer.handle(), nullptr);
	const c::UnifiedTexture fromNull = c::TextureRef_getUnifiedTexture(nullptr, nullptr);

	Test_assert(t, "bufferHasNoTexture", !fromBuffer.resource.device && !fromBuffer.width);
	Test_assert(t, "nullHasNoTexture", !fromNull.resource.device && !fromNull.width);

	//Handles come from the per image bindless allocation, and nothing here was exposed

	Test_assert(t, "noReadHandle", renderTexture.readHandle(0, 0) == c::BindlessDescriptor_None);
	Test_assert(t, "noWriteHandle", renderTexture.writeHandle(0, 0) == c::BindlessDescriptor_None);

	Test_assert(t, "currMatchesImage0",
		renderTexture.currReadHandle(0) == renderTexture.readHandle(0, 0)
	);

	//An out of range image, an unsupported subresource and a NULL ref all answer as nothing

	Test_assert(t, "handleImageOOB", renderTexture.readHandle(0, 5) == c::BindlessDescriptor_None);
	Test_assert(t, "handleSubResource", renderTexture.readHandle(1, 0) == c::BindlessDescriptor_None);
	Test_assert(t, "handleNull", c::TextureRef_getReadHandle(nullptr, 0, 0) == c::BindlessDescriptor_None);

	const c::UnifiedTextureImage oob = c::TextureRef_getImage(renderTexture.handle(), 0, 5);
	Test_assert(t, "imageOOBZero", !oob.readHandle && !oob.writeHandle);

	//An exposed render target gets real, distinct handles that resolve in the default table

	if (dev.info().capabilities.flags.features & c::EGraphicsFeatures_Bindless) {

		RenderTexture exposed;

		if(Test_assert(t, "createExposed", dev.createRenderTexture(
			8, 8, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_ShaderRWBindless,
			"Predicate exposed target", exposed, c::EMSAASamples_Off, nullptr, e_rr
		))) {

			const c::BindlessDescriptor read = exposed.readHandle(0, 0);
			const c::BindlessDescriptor write = exposed.writeHandle(0, 0);

			Test_assert(t, "exposedRead",
				read != c::BindlessDescriptor_None && c::BindlessDescriptor_isValid(deviceRef, nullptr, read)
			);

			Test_assert(t, "exposedWrite",
				write != c::BindlessDescriptor_None && c::BindlessDescriptor_isValid(deviceRef, nullptr, write)
			);

			Test_assert(t, "exposedDistinct", read != write);
		}
	}
}

// -- 25. Sampler and initial data uploads ----------------------------------------

//createSampler validates every field before allocating, createBufferData either moves or copies its data based
// on ownership, and a CPU backed texture is what markDirty is for.
//None of these had any coverage, and the move/copy split is exactly the kind of contract that breaks silently.

extern "C" void Test_graphicsSamplerAndData(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;
	const c::Allocator *alloc = c::Platform_instance->alloc;

	Test_setModule(t, "Sampler");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	//Declared so the destructors unwind in the order the old clean block released them: texture, the copied
	//buffer, the moved buffer, then the sampler.

	Sampler sampler;
	DeviceBuffer moved;
	DeviceBuffer reffed;
	DeviceTexture texture;

	const c::CharString samplerName = name("Test sampler");

	const c::SamplerInfo valid = c::SamplerInfo{};
	c::SamplerInfo bad;

	//Sampler creation stays on the C entry point: Device::createSampler pins disallowBindlessDescriptor to
	// false, and the whole point of this block is the path that allocates no bindless descriptor at all.
	//The raw result is adopted into the wrapper right after, so teardown is still automatic.
	//A null device has no wrapper spelling either way.

	c::SamplerRef *rawSampler = nullptr;

	Test_assert(t, "nullDevice", !c::GraphicsDeviceRef_createSampler(
		nullptr, valid, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.filter = 0xFF;
	Test_assert(t, "badFilter", !c::GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.addressU = 0xFF;
	Test_assert(t, "badAddress", !c::GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.aniso = 17;
	Test_assert(t, "badAniso", !c::GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.borderColor = 0xFF;
	Test_assert(t, "badBorder", !c::GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.comparisonFunction = 0xFF;
	Test_assert(t, "badCompare", !c::GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	Test_assert(t, "rejectedNothing", !rawSampler);

	//disallowBindlessDescriptor keeps this identical on devices with and without bindless

	if(Test_assert(t, "create", c::GraphicsDeviceRef_createSampler(
		deviceRef, valid, true, nullptr, &samplerName, &rawSampler, e_rr
	))) {

		sampler = Sampler(RefPtr<c::Sampler>::adopt(rawSampler));

		Test_assert(t, "device", sampler.data()->device == deviceRef);
		Test_assert(t, "noBindless", !sampler.data()->bindlessDescriptorTable);

		//A maxLod of 0 would make every sampler unusable, so it defaults to F16 max instead

		Test_assert(t, "maxLodDefaulted", sampler.data()->info.maxLod);
	}

	//createBufferData moves an owned buffer but copies a ref, since a ref can't be taken over

	Test_setModule(t, "DeviceBuffer/data");

	Buffer owned(*alloc);
	Test_assert(t, "ownedAlloc", owned.createEmptyBytes(64, e_rr));

	if(Test_assert(t, "createMoved", dev.createBufferData(
		c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Test moved buffer", &owned.handle(), moved, nullptr, e_rr
	))) {
		Test_assert(t, "ownedMoved", !owned.handle().ptr);
		Test_assert(t, "movedSize", moved.data()->resource.size == 64);
	}

	c::U8 stack[32] = { 1, 2, 3, 4 };
	c::Buffer dataRef = c::Buffer_createRefConst(stack, sizeof(stack));

	if(Test_assert(t, "createRef", dev.createBufferData(
		c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Test copied buffer", &dataRef, reffed, nullptr, e_rr
	))) {
		Test_assert(t, "refIntact", dataRef.ptr == stack);
		Test_assert(t, "refSize", reffed.data()->resource.size == 32);
	}

	Test_assert(t, "nullData", !dev.createBufferData(
		c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Test copied buffer", nullptr, moved, nullptr, nullptr
	));

	//A CPU backed texture keeps its data around, which is what markDirty re-uploads from

	Test_setModule(t, "DeviceTexture");

	Buffer texData(*alloc);
	Test_assert(t, "texAlloc", texData.createEmptyBytes(4 * 4 * 4, e_rr));

	if(Test_assert(t, "texCreate", dev.createTexture(
		c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_CPUBacked,
		4, 4, 1, "Test texture", &texData.handle(), texture, nullptr, e_rr
	))) {
		Test_assert(t, "texMarkDirty", texture.markDirty(0, 0, 0, 2, 2, 1, e_rr));
		Test_assert(t, "texMarkDirtyOOB", !texture.markDirty(100, 0, 0, 1, 1, 1, nullptr));
	}
}

// -- 26. PipelineLayout ----------------------------------------------------------

//Push constants have hard limits (4-128 bytes, multiple of 4, at least one stage) and the two descriptor layout
// slots each demand the opposite push descriptor flag, so handing a layout to the wrong slot has to be refused.

extern "C" void Test_graphicsPipelineLayout(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;

	Test_setModule(t, "PipelineLayout");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	//Declared so the destructors unwind in the order the old clean block released them: the plain layout, then
	//the push descriptor one.
	//The pipeline layout is released inline on every path that creates one, exactly as the C module did.

	PipelineLayout layout;
	DescriptorLayout pushDescLayout;
	DescriptorLayout plainLayout;

	//PushConstants is the portable register type, since DXIL additionally accepts a constant buffer

	c::PipelineLayoutInfo pc{};
	pc.pushConstants.registerType = c::EGfxRegisterType_PushConstants;
	pc.pushConstants.count = 1;
	pc.pushConstants.constantBufferSize = 16;
	pc.pushConstants.visibility = c::U32_MAX;

	c::PipelineLayoutInfo bad;

	//A null device and a null info have no wrapper spelling by design, so these two stay on the C entry point;
	// everything below that only has a bad info goes through the wrapper.

	const c::CharString layoutName = name("Test pipeline layout");
	c::PipelineLayoutRef *badLayout = nullptr;

	Test_assert(t, "nullDevice", !c::GraphicsDeviceRef_createPipelineLayout(nullptr, &pc, &layoutName, &badLayout, nullptr));
	Test_assert(
		t, "nullInfo", !c::GraphicsDeviceRef_createPipelineLayout(deviceRef, nullptr, &layoutName, &badLayout, nullptr)
	);

	bad = pc;
	bad.pushConstants.constantBufferSize = 0;
	Test_assert(t, "pcZeroSize", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	bad = pc;
	bad.pushConstants.constantBufferSize = 132;
	Test_assert(t, "pcTooBig", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	bad = pc;
	bad.pushConstants.constantBufferSize = 18;
	Test_assert(t, "pcMisaligned", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	bad = pc;
	bad.pushConstants.visibility = 0;
	Test_assert(t, "pcNoVisibility", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	bad = pc;
	bad.pushConstants.count = 2;
	Test_assert(t, "pcTwoRanges", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	bad = pc;
	bad.pushConstants.registerType = c::EGfxRegisterType_Sampler;
	Test_assert(t, "pcWrongType", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	Test_assert(t, "rejectedNothing", !badLayout && !layout);

	if(Test_assert(t, "pcCreate", dev.createPipelineLayout(pc, "Test pipeline layout", layout, e_rr)))
		layout.release();

	//One push descriptor layout and one plain layout, so each can be offered to the slot meant for the other.
	//Space 3 keeps the constant buffer clear of the default layouts on both apis.

	c::DescriptorBinding cbv{};
	cbv.registerType = c::EGfxRegisterType_ConstantBuffer;
	cbv.count = 1;
	cbv.binding.space = 3;
	cbv.binding.binding = 0;
	cbv.visibility = c::U32_MAX;
	cbv.constantBufferSize = 64;

	c::CharString cbvName = name("testPushCBuffer");

	//Both infos only ref stack memory, so neither needs an owning guard and a refused create leaks nothing.

	c::DescriptorLayoutInfo pushInfo{};
	pushInfo.flags = c::EDescriptorLayoutFlags_HasPushDescriptors;
	(void) c::ListDescriptorBinding_createRefConst(&cbv, 1, &pushInfo.bindings, nullptr);
	(void) c::ListCharString_createRefConst(&cbvName, 1, &pushInfo.bindingNames, nullptr);

	c::DescriptorBinding bab{};
	bab.registerType = c::EGfxRegisterType_ByteAddressBuffer;
	bab.count = 1;
	bab.binding.space = 0;
	bab.binding.binding = 0;
	bab.visibility = 1 << c::EGfxPipelineStage_Compute;

	c::CharString babName = name("testPlainBuffer");

	c::DescriptorLayoutInfo plainInfo{};
	(void) c::ListDescriptorBinding_createRefConst(&bab, 1, &plainInfo.bindings, nullptr);
	(void) c::ListCharString_createRefConst(&babName, 1, &plainInfo.bindingNames, nullptr);

	Test_assert(t, "pushDescLayout", dev.createDescriptorLayout(
		pushInfo, "Test push descriptor layout", pushDescLayout, e_rr
	));

	Test_assert(t, "plainLayout", dev.createDescriptorLayout(plainInfo, "Test plain layout", plainLayout, e_rr));

	if (pushDescLayout && plainLayout) {

		bad = c::PipelineLayoutInfo{};
		bad.bindings = pushDescLayout.handle();
		Test_assert(t, "pushAsBindings", !dev.createPipelineLayout(bad, "Test pipeline layout combos", layout, nullptr));

		bad = c::PipelineLayoutInfo{};
		bad.pushDescriptors = plainLayout.handle();
		Test_assert(t, "plainAsPushDesc", !dev.createPipelineLayout(bad, "Test pipeline layout combos", layout, nullptr));

		Test_assert(t, "comboRejectedNothing", !layout);

		c::PipelineLayoutInfo good{};
		good.pushDescriptors = pushDescLayout.handle();

		if(Test_assert(t, "pushDescCreate", dev.createPipelineLayout(
			good, "Test pipeline layout combos", layout, e_rr
		)))
			layout.release();
	}
}

// -- 27. Shader reflection and pipeline creation ---------------------------------

//The prebuilt image_copy.oiSH is the one shader every build with the compiler enabled ships, so it's what the
// reflection api can be exercised against without compiling anything in the test itself.
//This is the same route GraphicsDeviceRef_createPrebuiltShaders takes internally, but through the public api and
// with the failure cases the internal path never hits.

extern "C" void Test_graphicsShaderReflection(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;
	const c::Allocator *alloc = c::Platform_instance->alloc;

	Test_setModule(t, "ShaderReflection");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	const c::CharString path = name("//OxC3_graphics/shaders/image_copy.oiSH");

	//Both types are read through for the whole life of everything made from them, so they lead the block and
	//outlive every handle below.

	const c::RefPtrType fileHandleType = c::FileHandle_makeType(alloc);
	const c::RefPtrType memStreamType = c::MemoryStream_makeType(alloc);

	//Declared so the destructors unwind in the order the old clean block released them: pipeline, pipeline
	//layout, bindings layout, push descriptor layout, the two detected infos, the oiSH, the stream, the bytes.

	Buffer data(*alloc);
	RefPtr<c::MemoryStream> stream;
	OwnedSHFile shader(alloc);
	OwnedLayoutInfo info(alloc);
	OwnedLayoutInfo pushDesc(alloc);
	DescriptorLayout pushDescLayout;
	DescriptorLayout bindingsLayout;
	PipelineLayout pipelineLayout;
	Pipeline pipeline;

	c::DescriptorBinding pushConst{};

	//The same guard the device tests use; a build without the shader compiler has nothing to reflect

	if (!c::File_hasFile(&path, alloc)) {
		Test_print(t, "Prebuilt shaders unavailable, skipping shader reflection tests");
		return;
	}

	if(!Test_assert(t, "readFile", c::File_read(&path, c::U64_MAX, 0, 0, &fileHandleType, &data.handle(), e_rr)))
		return;

	c::U64 streamOffset = 0;
	c::MemoryStreamRef *rawStream = nullptr;

	Test_assert(t, "createStream", c::MemoryStream_createFromBufferRegion(
		c::Buffer_createRefFromBuffer(data.handle(), true), 0, c::Buffer_length(data.handle()),
		c::EMemoryStreamFlags_None, &memStreamType, &rawStream, e_rr
	));

	stream = RefPtr<c::MemoryStream>::adopt(rawStream);

	//MemoryStreamRef and the StreamRef the oiSH reader consumes are both bare RefPtr typedefs, so the handle
	// crosses without the C module's cast.

	if (
		!stream ||
		!Test_assert(t, "readSHFile", c::SHFile_read(stream.handle(), &streamOffset, false, alloc, &shader.list, e_rr))
	)
		return;

	Test_assert(t, "hasEntries", shader.list.entries.length && shader.list.binaries.length);
	Test_assert(t, "isComplete", c::SHFile_isComplete(&shader.list));

	//ROTATE is a uniform, so the two permutations are found by value and resolve to different binaries

	const c::CharString entryName = name("mainSingle");
	const c::CharString missingName = name("doesNotExist");

	c::CharString uniformsFalse[2] = { name("ROTATE"), name("false") };
	c::CharString uniformsTrue[2] = { name("ROTATE"), name("true") };

	//Every binary of this shader also carries a TEXEL define (it types the copy's two textures, see
	// image_copy.hlsl), so a lookup that names no define matches nothing at all.

	c::CharString definesUint[2] = { name("TEXEL"), name("U32x4") };

	c::ListCharString listFalse{};
	c::ListCharString listTrue{};
	c::ListCharString listDefines{};
	(void) c::ListCharString_createRefConst(uniformsFalse, 2, &listFalse, nullptr);
	(void) c::ListCharString_createRefConst(uniformsTrue, 2, &listTrue, nullptr);
	(void) c::ListCharString_createRefConst(definesUint, 2, &listDefines, nullptr);

	//Device::getFirstShaderEntry pins defines and uniforms to null, so it cannot select between two variants
	// compiled from the same source, which is exactly what these four look up; they stay on the C entry point.

	const c::U32 idFalse = c::GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &entryName, &listDefines, &listFalse, c::ESHExtension_None, c::ESHExtension_None
	);

	const c::U32 idTrue = c::GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &entryName, &listDefines, &listTrue, c::ESHExtension_None, c::ESHExtension_None
	);

	Test_assert(t, "entryFound", idFalse != c::U32_MAX);
	Test_assert(t, "entryFoundTrue", idTrue != c::U32_MAX && idTrue != idFalse);

	Test_assert(t, "entryMissing", c::GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &missingName, &listDefines, &listFalse, c::ESHExtension_None, c::ESHExtension_None
	) == c::U32_MAX);

	//The copy shader doesn't use ray query, so requiring it can't find anything

	Test_assert(t, "entryWrongExtension", c::GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &entryName, nullptr, &listFalse, c::ESHExtension_None, c::ESHExtension_RayQuery
	) == c::U32_MAX);

	Test_assert(t, "entryNullDevice", c::GraphicsDeviceRef_getFirstShaderEntry(
		nullptr, &shader.list, &entryName, nullptr, &listFalse, c::ESHExtension_None, c::ESHExtension_None
	) == c::U32_MAX);

	if(idFalse == c::U32_MAX)
		return;

	//The copy shader is compiled with push constants and push descriptors, which is what detect has to find

	//Device::detectLayout pins the detect flags to none and gates each out parameter on a name list, so the
	// Assume* pair below has no wrapper spelling and this call stays on the C entry point.

	if(!Test_assert(t, "detectLayout", c::GraphicsDeviceRef_detectLayoutFromEntry(
		deviceRef, &shader.list, idFalse,
		c::EDescriptorLayoutFlags_None,
		(c::EDetectDescriptorLayoutFlags)(
			c::EDetectDescriptorLayoutFlags_AssumePushDescriptors | c::EDetectDescriptorLayoutFlags_AssumePushConstants
		),
		nullptr, nullptr,
		&pushConst, &info.list, &pushDesc.list, e_rr
	)))
		return;

	//SPIRV reflects the settings as a real push constant register, DXIL reflects them as a constant buffer that
	// AssumePushDescriptors routes into the push descriptors instead, so both shapes are legal here.

	Test_assert(t, "detectedPushConstantsSane", pushConst.count <= 1);

	if(pushConst.count)
		Test_assert(t, "detectedPushConstantsSize",
			pushConst.constantBufferSize && !(pushConst.constantBufferSize & 3) && pushConst.constantBufferSize <= 128
		);

	Test_assert(t, "detectedPushDescriptors", pushDesc.list.bindings.length >= 1);
	Test_assert(t, "detectedPushFlag", pushDesc.list.flags & c::EDescriptorLayoutFlags_HasPushDescriptors);

	//The detected layouts have to round trip through real creation, since that's what they're for

	if(!Test_assert(t, "createReflectedPushDesc", dev.createDescriptorLayout(
		pushDesc.list, "Reflected push descriptor layout", pushDescLayout, e_rr
	)))
		return;

	if(info.list.bindings.length && !Test_assert(t, "createReflectedBindings", dev.createDescriptorLayout(
		info.list, "Reflected descriptor layout", bindingsLayout, e_rr
	)))
		return;

	c::PipelineLayoutInfo pipelineInfo{};
	pipelineInfo.bindings = bindingsLayout.handle();
	pipelineInfo.pushDescriptors = pushDescLayout.handle();
	pipelineInfo.pushConstants = pushConst;

	if(!Test_assert(t, "createReflectedPipelineLayout", dev.createPipelineLayout(
		pipelineInfo, "Reflected pipeline layout", pipelineLayout, e_rr
	)))
		return;

	//checkShaderFeatures is what refuses an oiSH the device can't run, so the one the device does run has to pass

	const c::SHEntry *entry = &shader.list.entries.ptr[(c::U16) idFalse];
	const c::SHBinaryInfo *binary = &shader.list.binaries.ptr[entry->binaryIds.ptr[idFalse >> 16]];

	Test_assert(t, "checkFeatures", dev.checkShaderFeatures(*binary, *entry, e_rr));

	//A null device has no wrapper spelling, so this one negative stays on the C entry point.

	Test_assert(t, "checkFeaturesNullDevice", !c::GraphicsDeviceRef_checkShaderFeatures(nullptr, binary, entry, nullptr));

	//An actual compute pipeline out of the public api, which nothing in the suite created before

	//Device::createComputePipeline resolves the entry by name itself and pins the SPIRV entrypoint to "main",
	// so it can express neither the reflected id this module already resolved nor the entry name it belongs to;
	// both calls stay on the C entry point and the result is adopted into the wrapper for teardown.

	const c::CharString pipelineName = name("Reflected compute pipeline");
	c::PipelineRef *rawPipeline = nullptr;

	if(Test_assert(t, "createPipeline", c::GraphicsDeviceRef_createPipelineCompute(
		deviceRef, &shader.list, &pipelineName, idFalse, &entryName, c::EPipelineFlags_None,
		pipelineLayout.handle(), &rawPipeline, e_rr
	))) {
		pipeline = Pipeline(RefPtr<c::Pipeline>::adopt(rawPipeline));
		Test_assert(t, "pipelineTypeId", pipeline.handle()->refPtrType->typeId == (c::TypeId) c::EGraphicsTypeId_Pipeline);
	}

	//An out of bounds entry id has to be refused rather than read

	c::PipelineRef *badPipeline = nullptr;

	Test_assert(t, "createPipelineBadEntry", !c::GraphicsDeviceRef_createPipelineCompute(
		deviceRef, &shader.list, &pipelineName, 0xFFFF, &entryName, c::EPipelineFlags_None,
		pipelineLayout.handle(), &badPipeline, nullptr
	));

	Test_assert(t, "badPipelineNothing", !badPipeline);
}

// -- Variant pairs ---------------------------------------------------------------------

//Device::resolveEntry carries defines and uniforms as flat [key, value] lists, and the lookup underneath
// matches them as sets, so a request whose pair count disagrees with a binary's must not select it and a
// request longer than the wrapper's fixed arrays must still reach the lookup whole.

//No prebuilt oiSH carries a binary with no defines or with more than sixteen define pairs, which is the
// shape these rows need, so the fixture is built in memory: one compute entry over four binaries - plain
// (no pairs), sixteen pairs, seventeen pairs whose first sixteen equal the sibling's, and one declaring
// CoopVec for the preferred-extension rows. Entry selection reads identifiers and never runs a
// blob, so the four byte SPIR-V placeholder the oiSH format tests use is enough; nothing here compiles or
// dispatches a binary.

//Every string the fixture and the variants name is a literal or a function local array declared before the
// rows, so all of it is alive through every resolveEntry call below; addBinary copies what it needs into the
// file's allocator, and the file guard releases the fixture on every exit path.

extern "C" void Test_graphicsVariantPairs(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "VariantPairs");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	const c::Allocator *alloc = dev.alloc();

	c::Error *e_rr = &t->err;

	//The placeholder blob: four bytes, a multiple of four as addBinary requires, and never read.
	//Same placeholder the oiSH format tests use.

	const c::U8 dummySPIRV[4] = { 0x03, 0x02, 0x23, 0x07 };

	//The sixteen pairs the sibling binary and the prefix of the seventeen pair binary share, then the
	// seventeenth pair the seventeen pair binary adds: K0..K16 with values 0..16.

	c::CharString defineStrings[34] = {
		name("K0"), name("0"),   name("K1"), name("1"),   name("K2"), name("2"),
		name("K3"), name("3"),   name("K4"), name("4"),   name("K5"), name("5"),
		name("K6"), name("6"),   name("K7"), name("7"),   name("K8"), name("8"),
		name("K9"), name("9"),   name("K10"), name("10"), name("K11"), name("11"),
		name("K12"), name("12"), name("K13"), name("13"), name("K14"), name("14"),
		name("K15"), name("15"), name("K16"), name("16")
	};

	c::ListCharString defineList16{};
	c::ListCharString defineList17{};

	if (
		!Test_assert(t, "defineList16", c::ListCharString_createRefConst(defineStrings, 32, &defineList16, e_rr)) ||
		!Test_assert(t, "defineList17", c::ListCharString_createRefConst(defineStrings, 34, &defineList17, e_rr))
	)
		return;

	OwnedSHFile file(alloc);

	if(!Test_assert(t, "createFile", c::SHFile_create(
		c::ESHSettingsFlags_None, OXC3_VERSION, 0, alloc, &file.list, e_rr
	)))
		return;

	//One fixture binary: compute stage, oldest shader model, all vendors, placeholder blob, and whatever
	// defines and extensions the row needs. addBinary copies all of it into the file's allocator.

	auto addBinary = [&](c::ESHExtension extensions, const c::ListCharString &defines) -> c::Bool {

		c::SHBinaryInfo info{};

		info.identifier.entrypoint = name("main");
		info.identifier.defines = defines;
		info.identifier.extensions = extensions;
		info.identifier.shaderVersion = c::OISH_SHADER_MODEL_MIN;
		info.identifier.stageType = c::EGfxPipelineStage_Compute;
		info.vendorMask = (c::U16) c::ESHVendor_allMask(c::ESHVendor_Count);
		info.binaries[c::EGfxBinaryType_SPIRV] = c::Buffer_createRefConst(dummySPIRV, sizeof(dummySPIRV));

		return c::SHFile_addBinary(&file.list, &info, alloc, e_rr);
	};

	c::ListCharString noDefines{};

	//Plain: no defines and no uniforms, so the empty variant lands here and nowhere else.

	if(!Test_assert(t, "addBinaryPlain", addBinary(c::ESHExtension_None, noDefines)))
		return;

	//The sixteen pair sibling and the seventeen pair binary: set equality pins each request to exactly one.

	if(!Test_assert(t, "addBinary16", addBinary(c::ESHExtension_None, defineList16)))
		return;

	if(!Test_assert(t, "addBinary17", addBinary(c::ESHExtension_None, defineList17)))
		return;

	//CoopVec maps to no device feature and is not one of the bits SHBinaryIdentifier_equals ignores (Bindless,
	// UnboundArraySize, DynamicSamplers), so this binary stays distinct from plain and passes checkShaderFeatures
	// everywhere; that is what makes it usable for the preferred-extension rows on any device.

	if(!Test_assert(t, "addBinaryExt", addBinary(c::ESHExtension_CoopVec, noDefines)))
		return;

	//One compute entry over all four binaries; the lookup walks them in order and set equality picks one.

	c::U16 binaryIds[4] = { 0, 1, 2, 3 };

	c::ListU16 idList{};

	if(!Test_assert(t, "idList", c::ListU16_createRefConst(binaryIds, 4, &idList, e_rr)))
		return;

	c::SHEntry entry{};

	entry.name = name("main");
	entry.stage = c::EGfxPipelineStage_Compute;
	entry.groupX = entry.groupY = entry.groupZ = 1;
	entry.binaryIds = idList;

	if(!Test_assert(t, "addEntry", c::SHFile_addEntrypoint(&file.list, &entry, alloc, e_rr)))
		return;

	//The empty variant: both pair lists empty, which is the plain binary's shape exactly.

	const gfx::ShaderVariant variantEmpty = { c::ESHExtension_None, c::ESHExtension_None, {}, {} };

	const c::U32 idEmpty = dev.resolveEntry(file.list, "main", variantEmpty);

	Test_assert(t, "emptyVariant", idEmpty != c::U32_MAX && (idEmpty >> 16) == 0);

	//A single unmatched define key with no value: an odd count is malformed and must refuse before any
	// lookup, never round down to the empty set the plain binary would accept.

	const gfx::ShaderVariant variantOddDefines = { c::ESHExtension_None, c::ESHExtension_None, { "LONE" }, {} };

	Test_assert(t, "oddDefinesRefuse", dev.resolveEntry(file.list, "main", variantOddDefines) == c::U32_MAX);

	//The same for a single unmatched uniform key with no value.

	const gfx::ShaderVariant variantOddUniforms = { c::ESHExtension_None, c::ESHExtension_None, {}, { "LONE" } };

	Test_assert(t, "oddUniformsRefuse", dev.resolveEntry(file.list, "main", variantOddUniforms) == c::U32_MAX);

	//A valid sixteen pair prefix with a different seventeenth pair: the prefix alone would match the
	// sibling, so the request must reach the lookup whole and be refused, never truncated onto the sibling.

	const gfx::ShaderVariant variantPrefix17 = {

		c::ESHExtension_None, c::ESHExtension_None,

		{
			"K0", "0",   "K1", "1",   "K2", "2",   "K3", "3",   "K4", "4",   "K5", "5",
			"K6", "6",   "K7", "7",   "K8", "8",   "K9", "9",   "K10", "10", "K11", "11",
			"K12", "12", "K13", "13", "K14", "14", "K15", "15", "K16", "999"
		},

		{}
	};

	Test_assert(t, "prefix17Refuse", dev.resolveEntry(file.list, "main", variantPrefix17) == c::U32_MAX);

	//The full seventeen pair list, now with the seventeenth pair the sibling does not carry: it must match
	// the seventeen pair binary and nothing else.

	const gfx::ShaderVariant variantFull17 = {

		c::ESHExtension_None, c::ESHExtension_None,

		{
			"K0", "0",   "K1", "1",   "K2", "2",   "K3", "3",   "K4", "4",   "K5", "5",
			"K6", "6",   "K7", "7",   "K8", "8",   "K9", "9",   "K10", "10", "K11", "11",
			"K12", "12", "K13", "13", "K14", "14", "K15", "15", "K16", "16"
		},

		{}
	};

	const c::U32 idFull17 = dev.resolveEntry(file.list, "main", variantFull17);

	Test_assert(t, "full17Selects", idFull17 != c::U32_MAX && (idFull17 >> 16) == 2);

	//Preferred-extension fallback: a preferred extension the ext binary carries selects it, a preferred
	// extension no binary carries falls back to the plain binary, and a disallowed extension skips the one
	// binary that carries it.

	const gfx::ShaderVariant variantPreferExt = { c::ESHExtension_CoopVec, c::ESHExtension_None, {}, {} };

	const c::U32 idPreferExt = dev.resolveEntry(file.list, "main", variantPreferExt);

	Test_assert(t, "preferExtSelects", idPreferExt != c::U32_MAX && (idPreferExt >> 16) == 3);

	const gfx::ShaderVariant variantPreferMiss = { c::ESHExtension_RayQuery, c::ESHExtension_None, {}, {} };

	const c::U32 idPreferMiss = dev.resolveEntry(file.list, "main", variantPreferMiss);

	Test_assert(t, "preferMissFallsBack", idPreferMiss != c::U32_MAX && (idPreferMiss >> 16) == 0);

	const gfx::ShaderVariant variantDisallowExt = { c::ESHExtension_None, c::ESHExtension_CoopVec, {}, {} };

	const c::U32 idDisallowExt = dev.resolveEntry(file.list, "main", variantDisallowExt);

	Test_assert(t, "disallowExtSelects", idDisallowExt != c::U32_MAX && (idDisallowExt >> 16) == 0);
}
