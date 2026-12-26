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

using namespace oxc::c;

//SHFile and DescriptorLayoutInfo are plain C structs with no wrapper, so they get a local guard rather than a
//manual free on every exit path.

namespace {

	//graphics.hpp already has the guard these were: OwnedList frees its list on every exit path, error
	//returns included.

	using OwnedSHFile = oxc::gfx::OwnedList<SHFile>;
	using OwnedLayoutInfo = oxc::gfx::OwnedList<DescriptorLayoutInfo>;

	//The registry's index counts exactly what its list holds, and finds every entry on its own slot.

	Bool registryAgrees(const GraphicsDevice *device) {

		const HashSetLiveResource &live = device->liveResources;

		if(live.index.count != live.list.length)
			return false;

		for(U64 i = 0; i < live.list.length; ++i)
			if(HashSetLiveResource_find(&live, &live.list.ptr[i].resource) != i)
				return false;

		return true;
	}
}

// -- Resource registry ------------------------------------------------------------

//What a lost device names a fault with (docs/graphics_api.md, "Device loss"): an address inside a buffer resolves to
// that buffer and the offset into it, a neighbour's address never to the wrong one, and a freed buffer is still named,
// as freed, since a fault in its old memory is what the registry is for.
//A Vulkan buffer only has a device address with buffer device address, so without one the address checks skip.

extern "C" void Test_graphicsResourceRegistry(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "Resource registry");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	oxc::gfx::DeviceBuffer a, b;

	Test_assert(t, "createA", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRWBindful, "Registry A", 4096, a, nullptr, e_rr
	));

	Test_assert(t, "createB", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRWBindful, "Registry B", 4096, b, nullptr, e_rr
	));

	if(!a || !b)
		return;

	const U64 addressA = a.data()->resource.deviceAddress;
	const U64 addressB = b.data()->resource.deviceAddress;

	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);
	CharString str = CharString_createNull();

	//The address checks need both addresses; the stats and breadcrumbs below run either way

	const Bool hasAddresses = addressA && addressB;

	if(!hasAddresses)
		Test_print(t, "Resource registry: no device addresses, the address lookups are skipped");

	//Non owning: compared only against a and b, which this test keeps alive.

	WeakRefPtr *found = nullptr;
	U64 offset = 0;

	if (hasAddresses) {

		Test_assert(t, "findA", GraphicsDeviceRef_findResourceByAddress(deviceRef, addressA + 64, &found, &offset));
		Test_assert(t, "findAIsA", found == a.handle() && offset == 64);

		Test_assert(t, "findB", GraphicsDeviceRef_findResourceByAddress(deviceRef, addressB + 4095, &found, &offset));
		Test_assert(t, "findBIsB", found == b.handle() && offset == 4095);

		//The byte past A's end is not A, whatever else may live there.

		found = nullptr;
		GraphicsDeviceRef_findResourceByAddress(deviceRef, addressA + 4096, &found, &offset);
		Test_assert(t, "pastAIsNotA", found != a.handle());
	}

	b.release();

	//Freed: no longer found as live, but still named for a fault in its old memory.

	if (hasAddresses) {

		found = nullptr;
		GraphicsDeviceRef_findResourceByAddress(deviceRef, addressB + 16, &found, &offset);
		Test_assert(t, "freedNotLive", found == nullptr || found == a.handle());

		Test_assert(t, "freedDescribed", GraphicsDevice_describeResource(
			RefPtr_data(deviceRef, GraphicsDevice), addressB + 16, 0, &str, alloc, e_rr
		));

		const CharString expectFreed = CharString_createRefCStrConst("freed");
		const CharString expectName = CharString_createRefCStrConst("Registry B");

		Test_assert(t, "freedNamed",
			CharString_containsStringSensitive(&str, &expectFreed, 0, CharString_length(str)) &&
			CharString_containsStringSensitive(&str, &expectName, 0, CharString_length(str))
		);

		CharString_free(&str, alloc);
	}

	//Memory stats name the live buffer, and not the freed one

	Test_assert(t, "memoryStats", GraphicsDeviceRef_getMemoryStats(deviceRef, alloc, &str, e_rr));

	const CharString expectLive = CharString_createRefCStrConst("\"Registry A\"");
	const CharString expectGone = CharString_createRefCStrConst("\"Registry B\"");

	Test_assert(t, "memoryStatsNamed",
		CharString_containsStringSensitive(&str, &expectLive, 0, CharString_length(str)) &&
		!CharString_containsStringSensitive(&str, &expectGone, 0, CharString_length(str))
	);

	CharString_free(&str, alloc);

	//Breadcrumbs, where the device has them (a debug device does): each scope of a submit is recorded under its id,
	// and once the submit completed its slot reads 2, ended. A lost device would leave the scope it was in at 1.

	GraphicsDevice *device = RefPtr_data(deviceRef, GraphicsDevice);

	if(!device->breadcrumbs) {
		Test_print(t, "Resource registry: no breadcrumbs on this device, their checks are skipped");
		return;
	}

	const ImageRange all{ U32_MAX, U32_MAX };
	oxc::gfx::RenderTexture target;
	oxc::gfx::CommandList list;

	if(!Test_assert(t, "breadcrumbTarget", dev.createRenderTexture(
		16, 16, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Breadcrumb target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "breadcrumbList", dev.createCommandList(4 * KIBI, 16, 8, list, true, e_rr)))
		return;

	Test_assert(t, "breadcrumbBegin", list.begin(true, e_rr));

	for(U32 id = 71; id <= 72; ++id) {
		oxc::gfx::CommandScope scope = list.scope({}, id, {}, e_rr);
		Test_assert(t, "breadcrumbScope", (Bool) scope);
		Test_assert(t, "breadcrumbClear", scope.clearImagef(F32x4_zero(), all, target.handle(), e_rr));
		Test_assert(t, "breadcrumbScopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "breadcrumbEnd", list.end(e_rr));

	if(!Test_assert(t, "breadcrumbSubmit", dev.submit({ &list }, {}, 0, 0, e_rr)))
		return;

	if(!Test_assert(t, "breadcrumbWait", dev.wait(e_rr)))
		return;

	//The frame this submit used holds 71 and 72 next to each other, between the uploads (first) and the readbacks
	// (last) every submit records. Every slot of it, those two included, has to read ended.

	Bool recorded = false, ended = true;

	for(U32 f = 0; f < device->framesInFlight && !recorded; ++f) {

		const ListU32 scopes = device->breadcrumbScopes[f];

		for(U64 j = 0; j + 1 < scopes.length && !recorded; ++j)
			recorded = scopes.ptr[j] == 71 && scopes.ptr[j + 1] == 72;

		if(!recorded)
			continue;

		recorded =
			scopes.ptr[0] == GRAPHICS_BREADCRUMB_UPLOADS && scopes.ptr[scopes.length - 1] == GRAPHICS_BREADCRUMB_READBACKS;

		for(U64 j = 0; j < scopes.length; ++j)
			ended &= device->breadcrumbs[(U64) f * GRAPHICS_BREADCRUMBS + j] == 2;
	}

	Test_assert(t, "breadcrumbScopesRecorded", recorded);
	Test_assert(t, "breadcrumbScopesEnded", recorded && ended);
}

// -- Resource registry set ---------------------------------------------------------

//The registry is a set keyed on the resource. Buffers past the small mode and past the first slot array are registered,
// then freed out of order so the swap erases move entries around: the index has to keep agreeing with the list, a
// freed resource is no longer found, and the freed ring names the last one freed.
//A resource registers once, so registering a live one again is refused and leaves the registry as it was.

extern "C" void Test_graphicsResourceRegistrySet(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "Resource registry set");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	GraphicsDevice *device = RefPtr_data(deviceRef, GraphicsDevice);

	static const U32 count = 64;

	oxc::gfx::DeviceBuffer buffers[count];
	char name[] = "Registry set 00";

	const U64 baseline = device->liveResources.list.length;

	Test_assert(t, "agreesBefore", registryAgrees(device));

	for(U32 i = 0; i < count; ++i) {

		name[13] = (char) ('0' + i / 10);
		name[14] = (char) ('0' + i % 10);

		if(!Test_assert(t, "createBuffer", dev.createBuffer(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRWBindful, name, 256, buffers[i], nullptr, e_rr
		)))
			return;
	}

	Test_assert(t, "registeredAll", device->liveResources.list.length == baseline + count);
	Test_assert(t, "agreesAfterGrowth", registryAgrees(device));

	Bool allFound = true;

	for(U32 i = 0; i < count; ++i) {

		const WeakRefPtr *key = buffers[i].handle();
		const U64 index = HashSetLiveResource_find(&device->liveResources, &key);

		allFound &= index != U64_MAX && device->liveResources.list.ptr[index].resource == key;
	}

	Test_assert(t, "allFound", allFound);

	//Registering a live resource again changes nothing, and the name the refused entry carried is freed.

	const CharString duplicate = CharString_createRefCStrConst("Registry duplicate");

	Test_assert(t, "doubleRegisterRefused", !GraphicsDevice_registerResource(
		device, buffers[0].handle(), 0, &duplicate, nullptr
	));

	Test_assert(t, "doubleRegisterLeftNothing", (
		device->liveResources.list.length == baseline + count && registryAgrees(device)
	));

	//Every third first, then the rest from the back

	const WeakRefPtr *freedKeys[count];
	U32 lastFreed = 0;

	for(U32 i = 0; i < count; i += 3) {
		freedKeys[i] = buffers[i].handle();
		buffers[i].release();
		lastFreed = i;
	}

	Test_assert(t, "agreesAfterThirds", registryAgrees(device));

	for(U32 i = count; i > 0; --i) {

		const U32 j = i - 1;

		if(!(j % 3))
			continue;

		freedKeys[j] = buffers[j].handle();
		buffers[j].release();
		lastFreed = j;
	}

	Test_assert(t, "emptied", device->liveResources.list.length == baseline);
	Test_assert(t, "agreesAfterAll", registryAgrees(device));

	Bool noneFound = true;

	for(U32 i = 0; i < count; ++i)
		noneFound &= HashSetLiveResource_find(&device->liveResources, &freedKeys[i]) == U64_MAX;

	Test_assert(t, "noneFound", noneFound);

	//The ring holds the newest 32 frees, so the last one is named by its newest slot, and a lookup by its API object
	// reports it as freed.

	const FreedResource freed =
		device->freedResources[(device->freedResourceNext + GRAPHICS_FREED_RESOURCES - 1) % GRAPHICS_FREED_RESOURCES];

	name[13] = (char) ('0' + lastFreed / 10);
	name[14] = (char) ('0' + lastFreed % 10);

	Test_assert(t, "ringNamesLastFreed", (
		freed.freedAt && freed.type == EResourceType_DeviceBuffer && CharString_equalsCStringSensitive(&freed.name, name)
	));

	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);
	CharString str = CharString_createNull();

	Test_assert(t, "ringDescribed", GraphicsDevice_describeResource(device, 0, freed.apiObject, &str, alloc, e_rr));

	const CharString expectFreed = CharString_createRefCStrConst("freed");

	Test_assert(t, "ringDescribedAsFreed", (
		CharString_containsStringSensitive(&str, &expectFreed, 0, CharString_length(str)) &&
		CharString_containsStringSensitive(&str, &freed.name, 0, CharString_length(str))
	));

	CharString_free(&str, alloc);
}

// -- 23. TextureRef predicates and accessors -------------------------------------

//These decide what a resource is allowed to be used as, so they gate real behaviour rather than only describing it.
//isRenderTargetWritable is what clearImages and the color attachments check, and isDepthStencil is what tells a
// depth attachment apart from a color one, so getting either wrong silently misroutes a resource.

extern "C" void Test_graphicsTextureRef(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "TextureRef");

	//The harness owns this ref, so it is borrowed rather than adopted.

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	//Declared so the destructors unwind in the order the old clean block released them: buffer, then the depth
	//stencil, then the render texture.

	oxc::gfx::RenderTexture renderTexture;
	oxc::gfx::DepthStencil depthStencil;
	oxc::gfx::DeviceBuffer buffer;

	Test_assert(t, "createRenderTexture", dev.createRenderTexture(
		32, 16, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Predicate render texture", renderTexture,
		EMSAASamples_Off, nullptr, e_rr
	));

	Test_assert(t, "createDepthStencil", dev.createDepthStencil(
		32, 16, EDepthStencilFormat_D32, false, "Predicate depth stencil", depthStencil, EMSAASamples_Off, e_rr
	));

	Test_assert(t, "createBuffer", dev.createBuffer(
		EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None, "Predicate buffer", 256, buffer, nullptr, e_rr
	));

	if(!renderTexture || !depthStencil || !buffer)
		return;

	//Every predicate below answers for a NULL ref as well, which a wrapper holding a valid handle cannot
	// express, so the whole group stays on the C entry point and borrows each handle().

	//A texture is anything that resolves to a unified texture, which a buffer never does

	Test_assert(t, "renderIsTexture", renderTexture.isTexture());
	Test_assert(t, "depthIsTexture", depthStencil.isTexture());
	Test_assert(t, "bufferIsNotTexture", !TextureRef_isTexture(buffer.handle()));
	Test_assert(t, "nullIsNotTexture", !TextureRef_isTexture(nullptr));

	//Depth is decided by the object kind, not by the format it happens to carry

	Test_assert(t, "depthIsDepthStencil", depthStencil.isDepthStencil());
	Test_assert(t, "renderIsNotDepthStencil", !renderTexture.isDepthStencil());
	Test_assert(t, "bufferIsNotDepthStencil", !TextureRef_isDepthStencil(buffer.handle()));
	Test_assert(t, "nullIsNotDepthStencil", !TextureRef_isDepthStencil(nullptr));

	//Only render textures and swapchains can be written as a render target, so a depth stencil is excluded here
	// even though it is a perfectly valid attachment

	Test_assert(t, "renderIsWritable", renderTexture.isRenderTargetWritable());
	Test_assert(t, "depthIsNotWritable", !depthStencil.isRenderTargetWritable());
	Test_assert(t, "bufferIsNotWritable", !TextureRef_isRenderTargetWritable(buffer.handle()));
	Test_assert(t, "nullIsNotWritable", !TextureRef_isRenderTargetWritable(nullptr));

	//The unified texture is what every command reads dimensions and ownership from

	const UnifiedTexture render = renderTexture.unifiedTexture();
	const UnifiedTexture depth = depthStencil.unifiedTexture();

	Test_assert(t, "renderSize", render.width == 32 && render.height == 16);
	Test_assert(t, "renderDevice", render.resource.device == deviceRef);
	Test_assert(t, "renderFormat", render.textureFormatId == (U8) ETextureFormatId_RGBA8 && !render.depthFormat);

	Test_assert(t, "depthSize", depth.width == 32 && depth.height == 16);
	Test_assert(t, "depthFormat", depth.depthFormat == (U8) EDepthStencilFormat_D32);

	//A resource that isn't a texture resolves to nothing rather than being reinterpreted as one

	const UnifiedTexture fromBuffer = TextureRef_getUnifiedTexture(buffer.handle(), nullptr);
	const UnifiedTexture fromNull = TextureRef_getUnifiedTexture(nullptr, nullptr);

	Test_assert(t, "bufferHasNoTexture", !fromBuffer.resource.device && !fromBuffer.width);
	Test_assert(t, "nullHasNoTexture", !fromNull.resource.device && !fromNull.width);

	//Handles come from the per image bindless allocation, and nothing here was exposed

	Test_assert(t, "noReadHandle", renderTexture.readHandle(0, 0) == BindlessDescriptor_None);
	Test_assert(t, "noWriteHandle", renderTexture.writeHandle(0, 0) == BindlessDescriptor_None);

	Test_assert(t, "currMatchesImage0",
		renderTexture.currReadHandle(0) == renderTexture.readHandle(0, 0)
	);

	//An out of range image, an unsupported subresource and a NULL ref all answer as nothing

	Test_assert(t, "handleImageOOB", renderTexture.readHandle(0, 5) == BindlessDescriptor_None);
	Test_assert(t, "handleSubResource", renderTexture.readHandle(1, 0) == BindlessDescriptor_None);
	Test_assert(t, "handleNull", TextureRef_getReadHandle(nullptr, 0, 0) == BindlessDescriptor_None);

	const UnifiedTextureImage oob = TextureRef_getImage(renderTexture.handle(), 0, 5);
	Test_assert(t, "imageOOBZero", !oob.readHandle && !oob.writeHandle);

	//An exposed render target gets real, distinct handles that resolve in the default table

	if (dev.info().capabilities.flags.features & EGraphicsFeatures_Bindless) {

		oxc::gfx::RenderTexture exposed;

		if(Test_assert(t, "createExposed", dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_ShaderRWBindless,
			"Predicate exposed target", exposed, EMSAASamples_Off, nullptr, e_rr
		))) {

			const BindlessDescriptor read = exposed.readHandle(0, 0);
			const BindlessDescriptor write = exposed.writeHandle(0, 0);

			Test_assert(t, "exposedRead",
				read != BindlessDescriptor_None && BindlessDescriptor_isValid(deviceRef, nullptr, read)
			);

			Test_assert(t, "exposedWrite",
				write != BindlessDescriptor_None && BindlessDescriptor_isValid(deviceRef, nullptr, write)
			);

			Test_assert(t, "exposedDistinct", read != write);
		}
	}
}

// -- 25. Sampler and initial data uploads ----------------------------------------

//createSampler validates every field before allocating, createBufferData either moves or copies its data based
// on ownership, and a CPU backed texture is what markDirty is for.
//None of these had any coverage, and the move/copy split is exactly the kind of contract that breaks silently.

extern "C" void Test_graphicsSamplerAndData(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;
	const Allocator *alloc = Platform_instance->alloc;

	Test_setModule(t, "Sampler");

	//The harness owns this ref, so it is borrowed rather than adopted.

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	//Declared so the destructors unwind in the order the old clean block released them: texture, the copied
	//buffer, the moved buffer, then the sampler.

	oxc::gfx::Sampler sampler;
	oxc::gfx::DeviceBuffer moved;
	oxc::gfx::DeviceBuffer reffed;
	oxc::gfx::DeviceTexture texture;

	const CharString samplerName = oxc::gfx::name("Test sampler");

	const SamplerInfo valid = SamplerInfo{};
	SamplerInfo bad;

	//Sampler creation stays on the C entry point: Device::createSampler pins disallowBindlessDescriptor to
	// false, and the whole point of this block is the path that allocates no bindless descriptor at all.
	//The raw result is adopted into the wrapper right after, so teardown is still automatic.
	//A null device has no wrapper spelling either way.

	SamplerRef *rawSampler = nullptr;

	Test_assert(t, "nullDevice", !GraphicsDeviceRef_createSampler(
		nullptr, valid, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.filter = 0xFF;
	Test_assert(t, "badFilter", !GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.addressU = 0xFF;
	Test_assert(t, "badAddress", !GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.aniso = 17;
	Test_assert(t, "badAniso", !GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.borderColor = 0xFF;
	Test_assert(t, "badBorder", !GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	bad = valid;
	bad.comparisonFunction = 0xFF;
	Test_assert(t, "badCompare", !GraphicsDeviceRef_createSampler(
		deviceRef, bad, true, nullptr, &samplerName, &rawSampler, nullptr
	));

	{
		using namespace oxc::c;

		const auto checkLod = [&](const C8 *name, F32 minLod, F32 maxLod, F32 mipBias, U32 errorSubId) {

			SamplerInfo info = valid;
			info.minLod = F32_castF16(minLod);
			info.maxLod = F32_castF16(maxLod);
			info.mipBias = F32_castF16(mipBias);

			Error err = Error_none();
			oxc::gfx::Sampler result;
			const Bool created = dev.createSampler(info, "LOD sampler", result, nullptr, true, &err);

			const Bool refused =
				!created && err.genericError == EGenericError_InvalidParameter &&
				err.paramId == 1 && err.errorSubId == errorSubId;

			Test_assert(t, name, errorSubId ? refused : created);
		};

		checkLod("lowestMipBias", 0, 1, -15, 0);
		checkLod("highestMipBias", 0, 1, 15, 0);
		checkLod("badLodRange", 2, 1, 0, 9);
		checkLod("belowMinMipBias", 0, 1, -16, 10);
		checkLod("aboveMaxMipBias", 0, 1, 16, 10);
	}

	Test_assert(t, "rejectedNothing", !rawSampler);

	//disallowBindlessDescriptor keeps this identical on devices with and without bindless

	if(Test_assert(t, "create", GraphicsDeviceRef_createSampler(
		deviceRef, valid, true, nullptr, &samplerName, &rawSampler, e_rr
	))) {

		sampler = oxc::gfx::Sampler(oxc::RefPtr<Sampler>::adopt(rawSampler));

		Test_assert(t, "device", sampler.data()->device == deviceRef);
		Test_assert(t, "noBindless", !sampler.data()->bindlessDescriptorTable);

		//A maxLod of 0 would make every sampler unusable, so it defaults to F16 max instead

		Test_assert(t, "maxLodDefaulted", sampler.data()->info.maxLod);
	}

	//createBufferData moves an owned buffer but copies a ref, since a ref can't be taken over

	Test_setModule(t, "DeviceBuffer/data");

	oxc::Buffer owned(*alloc);
	Test_assert(t, "ownedAlloc", owned.createEmptyBytes(64, e_rr));

	if(Test_assert(t, "createMoved", dev.createBufferData(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Test moved buffer", &owned.handle(), moved, nullptr, e_rr
	))) {
		Test_assert(t, "ownedMoved", !owned.handle().ptr);
		Test_assert(t, "movedSize", moved.data()->resource.size == 64);
	}

	U8 stack[32] = { 1, 2, 3, 4 };
	Buffer dataRef = Buffer_createRefConst(stack, sizeof(stack));

	if(Test_assert(t, "createRef", dev.createBufferData(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Test copied buffer", &dataRef, reffed, nullptr, e_rr
	))) {
		Test_assert(t, "refIntact", dataRef.ptr == stack);
		Test_assert(t, "refSize", reffed.data()->resource.size == 32);
	}

	Test_assert(t, "nullData", !dev.createBufferData(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Test copied buffer", nullptr, moved, nullptr, nullptr
	));

	//A CPU backed texture keeps its data around, which is what markDirty re-uploads from

	Test_setModule(t, "DeviceTexture");

	oxc::Buffer texData(*alloc);
	Test_assert(t, "texAlloc", texData.createEmptyBytes(4 * 4 * 4, e_rr));

	if(Test_assert(t, "texCreate", dev.createTexture(
		ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_CPUBacked,
		4, 4, 1, "Test texture", &texData.handle(), texture, nullptr, e_rr
	))) {
		Test_assert(t, "texMarkDirty", texture.markDirty(0, 0, 0, 2, 2, 1, e_rr));
		Test_assert(t, "texMarkDirtyOOB", !texture.markDirty(100, 0, 0, 1, 1, 1, nullptr));
	}
}

// -- 26. PipelineLayout ----------------------------------------------------------

//Push constants have hard limits (4-128 bytes, multiple of 4, at least one stage) and the two descriptor layout
// slots each demand the opposite push descriptor flag, so handing a layout to the wrong slot has to be refused.

extern "C" void Test_graphicsPipelineLayout(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "PipelineLayout");

	//The harness owns this ref, so it is borrowed rather than adopted.

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	//Declared so the destructors unwind in the order the old clean block released them: the plain layout, then
	//the push descriptor one.
	//The pipeline layout is released inline on every path that creates one, exactly as the C module did.

	oxc::gfx::PipelineLayout layout;
	oxc::gfx::DescriptorLayout pushDescLayout;
	oxc::gfx::DescriptorLayout plainLayout;

	//PushConstants is the portable register type, since DXIL additionally accepts a constant buffer

	PipelineLayoutInfo pc{};
	pc.pushConstants.registerType = EGfxRegisterType_PushConstants;
	pc.pushConstants.count = 1;
	pc.pushConstants.constantBufferSize = 16;
	pc.pushConstants.visibility = U32_MAX;

	PipelineLayoutInfo bad;

	//A null device and a null info have no wrapper spelling by design, so these two stay on the C entry point;
	// everything below that only has a bad info goes through the wrapper.

	const CharString layoutName = oxc::gfx::name("Test pipeline layout");
	PipelineLayoutRef *badLayout = nullptr;

	Test_assert(t, "nullDevice", !GraphicsDeviceRef_createPipelineLayout(nullptr, &pc, &layoutName, &badLayout, nullptr));
	Test_assert(
		t, "nullInfo", !GraphicsDeviceRef_createPipelineLayout(deviceRef, nullptr, &layoutName, &badLayout, nullptr)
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
	bad.pushConstants.registerType = EGfxRegisterType_Sampler;
	Test_assert(t, "pcWrongType", !dev.createPipelineLayout(bad, "Test pipeline layout", layout, nullptr));

	Test_assert(t, "rejectedNothing", !badLayout && !layout);

	if(Test_assert(t, "pcCreate", dev.createPipelineLayout(pc, "Test pipeline layout", layout, e_rr)))
		layout.release();

	//One push descriptor layout and one plain layout, so each can be offered to the slot meant for the other.
	//Space 3 keeps the constant buffer clear of the default layouts on both apis.

	DescriptorBinding cbv{};
	cbv.registerType = EGfxRegisterType_ConstantBuffer;
	cbv.count = 1;
	cbv.binding.space = 3;
	cbv.binding.binding = 0;
	cbv.visibility = U32_MAX;
	cbv.constantBufferSize = 64;

	CharString cbvName = oxc::gfx::name("testPushCBuffer");

	//Both infos only ref stack memory, so neither needs an owning guard and a refused create leaks nothing.

	DescriptorLayoutInfo pushInfo{};
	pushInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	(void) ListDescriptorBinding_createRefConst(&cbv, 1, &pushInfo.bindings, nullptr);
	(void) ListCharString_createRefConst(&cbvName, 1, &pushInfo.bindingNames, nullptr);

	DescriptorBinding bab{};
	bab.registerType = EGfxRegisterType_ByteAddressBuffer;
	bab.count = 1;
	bab.binding.space = 0;
	bab.binding.binding = 0;
	bab.visibility = 1 << EGfxPipelineStage_Compute;

	CharString babName = oxc::gfx::name("testPlainBuffer");

	DescriptorLayoutInfo plainInfo{};
	(void) ListDescriptorBinding_createRefConst(&bab, 1, &plainInfo.bindings, nullptr);
	(void) ListCharString_createRefConst(&babName, 1, &plainInfo.bindingNames, nullptr);

	Test_assert(t, "pushDescLayout", dev.createDescriptorLayout(
		pushInfo, "Test push descriptor layout", pushDescLayout, e_rr
	));

	Test_assert(t, "plainLayout", dev.createDescriptorLayout(plainInfo, "Test plain layout", plainLayout, e_rr));

	if (pushDescLayout && plainLayout) {

		bad = PipelineLayoutInfo{};
		bad.bindings = pushDescLayout.handle();
		Test_assert(t, "pushAsBindings", !dev.createPipelineLayout(bad, "Test pipeline layout combos", layout, nullptr));

		bad = PipelineLayoutInfo{};
		bad.pushDescriptors = plainLayout.handle();
		Test_assert(t, "plainAsPushDesc", !dev.createPipelineLayout(bad, "Test pipeline layout combos", layout, nullptr));

		Test_assert(t, "comboRejectedNothing", !layout);

		PipelineLayoutInfo good{};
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

extern "C" void Test_graphicsShaderReflection(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;
	const Allocator *alloc = Platform_instance->alloc;

	Test_setModule(t, "ShaderReflection");

	//The harness owns this ref, so it is borrowed rather than adopted.

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	const CharString path = oxc::gfx::name("//OxC3_graphics/shaders/image_copy.oiSH");

	//Both types are read through for the whole life of everything made from them, so they lead the block and
	//outlive every handle below.

	const RefPtrType fileHandleType = FileHandle_makeType(alloc);
	const RefPtrType memStreamType = MemoryStream_makeType(alloc);

	//Declared so the destructors unwind in the order the old clean block released them: pipeline, pipeline
	//layout, bindings layout, push descriptor layout, the two detected infos, the oiSH, the stream, the bytes.

	oxc::Buffer data(*alloc);
	oxc::RefPtr<MemoryStream> stream;
	OwnedSHFile shader(alloc);
	OwnedLayoutInfo info(alloc);
	OwnedLayoutInfo pushDesc(alloc);
	oxc::gfx::DescriptorLayout pushDescLayout;
	oxc::gfx::DescriptorLayout bindingsLayout;
	oxc::gfx::PipelineLayout pipelineLayout;
	oxc::gfx::Pipeline pipeline;

	DescriptorBinding pushConst{};

	//The same guard the device tests use; a build without the shader compiler has nothing to reflect

	if (!File_hasFile(&path, alloc)) {
		Test_print(t, "Prebuilt shaders unavailable, skipping shader reflection tests");
		return;
	}

	if(!Test_assert(t, "readFile", File_read(&path, U64_MAX, 0, 0, &fileHandleType, &data.handle(), e_rr)))
		return;

	U64 streamOffset = 0;
	MemoryStreamRef *rawStream = nullptr;

	Test_assert(t, "createStream", MemoryStream_createFromBufferRegion(
		Buffer_createRefFromBuffer(data.handle(), true), 0, Buffer_length(data.handle()),
		EMemoryStreamFlags_None, &memStreamType, &rawStream, e_rr
	));

	stream = oxc::RefPtr<MemoryStream>::adopt(rawStream);

	//MemoryStreamRef and the StreamRef the oiSH reader consumes are both bare RefPtr typedefs, so the handle
	// crosses without the C module's cast.

	if (
		!stream ||
		!Test_assert(t, "readSHFile", SHFile_read(stream.handle(), &streamOffset, false, alloc, &shader.list, e_rr))
	)
		return;

	Test_assert(t, "hasEntries", shader.list.entries.length && shader.list.binaries.length);
	Test_assert(t, "isComplete", SHFile_isComplete(&shader.list));

	//ROTATE is a uniform, so the two permutations are found by value and resolve to different binaries

	const CharString entryName = oxc::gfx::name("mainSingle");
	const CharString missingName = oxc::gfx::name("doesNotExist");

	CharString uniformsFalse[2] = { oxc::gfx::name("ROTATE"), oxc::gfx::name("false") };
	CharString uniformsTrue[2] = { oxc::gfx::name("ROTATE"), oxc::gfx::name("true") };

	//Every binary of this shader also carries a TEXEL define (it types the copy's two textures, see
	// image_copy.hlsl), so a lookup that names no define matches nothing at all.

	CharString definesUint[2] = { oxc::gfx::name("TEXEL"), oxc::gfx::name("U32x4") };

	ListCharString listFalse{};
	ListCharString listTrue{};
	ListCharString listDefines{};
	(void) ListCharString_createRefConst(uniformsFalse, 2, &listFalse, nullptr);
	(void) ListCharString_createRefConst(uniformsTrue, 2, &listTrue, nullptr);
	(void) ListCharString_createRefConst(definesUint, 2, &listDefines, nullptr);

	//Device::getFirstShaderEntry pins defines and uniforms to null, so it cannot select between two variants
	// compiled from the same source, which is exactly what these four look up; they stay on the C entry point.

	const U32 idFalse = GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &entryName, &listDefines, &listFalse, ESHExtension_None, ESHExtension_None
	);

	const U32 idTrue = GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &entryName, &listDefines, &listTrue, ESHExtension_None, ESHExtension_None
	);

	Test_assert(t, "entryFound", idFalse != U32_MAX);
	Test_assert(t, "entryFoundTrue", idTrue != U32_MAX && idTrue != idFalse);

	Test_assert(t, "entryMissing", GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &missingName, &listDefines, &listFalse, ESHExtension_None, ESHExtension_None
	) == U32_MAX);

	//The copy shader doesn't use ray query, so requiring it can't find anything

	Test_assert(t, "entryWrongExtension", GraphicsDeviceRef_getFirstShaderEntry(
		deviceRef, &shader.list, &entryName, nullptr, &listFalse, ESHExtension_None, ESHExtension_RayQuery
	) == U32_MAX);

	Test_assert(t, "entryNullDevice", GraphicsDeviceRef_getFirstShaderEntry(
		nullptr, &shader.list, &entryName, nullptr, &listFalse, ESHExtension_None, ESHExtension_None
	) == U32_MAX);

	if(idFalse == U32_MAX)
		return;

	//The copy shader is compiled with push constants and push descriptors, which is what detect has to find

	{
		using namespace oxc::c;

		//AssumePushDescriptors with no output to infer into is refused, and the ordinary layout keeps no storage

		OwnedLayoutInfo refuseInfo(alloc);
		Error refuseErr = Error_none();

		Test_assert(t, "detectPushDescOutRequired",
			!dev.detectLayout(
				shader.list, idFalse, refuseInfo.list,
				nullptr, nullptr, {}, nullptr,
				EDescriptorLayoutFlags_None,
				EDetectDescriptorLayoutFlags_AssumePushDescriptors,
				&refuseErr
			) && refuseErr.genericError == EGenericError_InvalidParameter && refuseErr.paramId == 4 &&
			!refuseErr.errorSubId && !refuseInfo.list.bindings.ptr && !refuseInfo.list.bindingNames.ptr &&
			!refuseInfo.list.immutableSamplers.ptr
		);

		if(!Test_assert(t, "detectLayout", dev.detectLayout(
			shader.list, idFalse, info.list,
			nullptr, &pushConst, {}, &pushDesc.list,
			EDescriptorLayoutFlags_None,
			(EDetectDescriptorLayoutFlags)(
				EDetectDescriptorLayoutFlags_AssumePushDescriptors | EDetectDescriptorLayoutFlags_AssumePushConstants
			),
			e_rr
		)))
			return;
	}

	//SPIRV reflects the settings as a real push constant register, DXIL reflects them as a constant buffer that
	// AssumePushDescriptors routes into the push descriptors instead, so both shapes are legal here.

	Test_assert(t, "detectedPushConstantsSane", pushConst.count <= 1);

	if(pushConst.count)
		Test_assert(t, "detectedPushConstantsSize",
			pushConst.constantBufferSize && !(pushConst.constantBufferSize & 3) && pushConst.constantBufferSize <= 128
		);

	Test_assert(t, "detectedPushDescriptors", pushDesc.list.bindings.length >= 1);
	Test_assert(t, "detectedPushFlag", pushDesc.list.flags & EDescriptorLayoutFlags_HasPushDescriptors);

	//An output that's already used is refused and keeps its flags, even if it only holds a name

	{
		using namespace oxc::c;

		ListU32 usedEntries{};
		DescriptorBinding usedPush{};
		CharString usedName = oxc::gfx::name("usedName");
		OwnedLayoutInfo usedInfo(alloc), usedPushDesc(alloc);

		const Bool usedSetup =
			ListU32_createRefConst(&idFalse, 1, &usedEntries, e_rr) &&
			ListCharString_pushBack(&usedPushDesc.list.bindingNames, usedName, alloc, e_rr);

		Error usedErr = Error_none();
		const Bool detected = GraphicsDeviceRef_detectLayoutFromEntries(
			deviceRef, &shader.list, &usedEntries, EDescriptorLayoutFlags_None,
			EDetectDescriptorLayoutFlags_AssumePushDescriptors, nullptr, nullptr, &usedPush, &usedInfo.list,
			&usedPushDesc.list, &usedErr
		);

		Test_assert(t, "usedPushSetup", usedSetup);
		Test_assert(t, "usedPushRefused", !detected && usedErr.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "usedPushFlagsKept", usedPushDesc.list.flags == EDescriptorLayoutFlags_None);
	}

	//The detected layouts have to round trip through real creation, since that's what they're for

	if(!Test_assert(t, "createReflectedPushDesc", dev.createDescriptorLayout(
		pushDesc.list, "Reflected push descriptor layout", pushDescLayout, e_rr
	)))
		return;

	if(info.list.bindings.length && !Test_assert(t, "createReflectedBindings", dev.createDescriptorLayout(
		info.list, "Reflected descriptor layout", bindingsLayout, e_rr
	)))
		return;

	PipelineLayoutInfo pipelineInfo{};
	pipelineInfo.bindings = bindingsLayout.handle();
	pipelineInfo.pushDescriptors = pushDescLayout.handle();
	pipelineInfo.pushConstants = pushConst;

	if(!Test_assert(t, "createReflectedPipelineLayout", dev.createPipelineLayout(
		pipelineInfo, "Reflected pipeline layout", pipelineLayout, e_rr
	)))
		return;

	//checkShaderFeatures is what refuses an oiSH the device can't run, so the one the device does run has to pass

	const SHEntry *entry = &shader.list.entries.ptr[(U16) idFalse];
	const SHBinaryInfo *binary = &shader.list.binaries.ptr[entry->binaryIds.ptr[idFalse >> 16]];

	Test_assert(t, "checkFeatures", dev.checkShaderFeatures(*binary, *entry, e_rr));

	//A null device has no wrapper spelling, so this one negative stays on the C entry point.

	Test_assert(t, "checkFeaturesNullDevice", !GraphicsDeviceRef_checkShaderFeatures(nullptr, binary, entry, nullptr));

	//An actual compute pipeline out of the public api, which nothing in the suite created before

	//Device::createComputePipeline resolves the entry by name itself and pins the SPIRV entrypoint to "main",
	// so it can express neither the reflected id this module already resolved nor the entry name it belongs to;
	// both calls stay on the C entry point and the result is adopted into the wrapper for teardown.

	const CharString pipelineName = oxc::gfx::name("Reflected compute pipeline");
	PipelineRef *rawPipeline = nullptr;

	if(Test_assert(t, "createPipeline", GraphicsDeviceRef_createPipelineCompute(
		deviceRef, &shader.list, &pipelineName, idFalse, &entryName, EPipelineFlags_None,
		pipelineLayout.handle(), &rawPipeline, e_rr
	))) {
		pipeline = oxc::gfx::Pipeline(oxc::RefPtr<Pipeline>::adopt(rawPipeline));
		Test_assert(t, "pipelineTypeId", pipeline.handle()->refPtrType->typeId == (TypeId) EGraphicsTypeId_Pipeline);
	}

	//An out of bounds entry id has to be refused rather than read

	PipelineRef *badPipeline = nullptr;

	Test_assert(t, "createPipelineBadEntry", !GraphicsDeviceRef_createPipelineCompute(
		deviceRef, &shader.list, &pipelineName, 0xFFFF, &entryName, EPipelineFlags_None,
		pipelineLayout.handle(), &badPipeline, nullptr
	));

	Test_assert(t, "badPipelineNothing", !badPipeline);
}
