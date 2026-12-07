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

//graphics/test/interface/test_graphics_formats_frames.cpp
//
//Coverage group B: what a resource round trip and the frame ring do, rather than what a single shader computes.
//
//  34. GraphicsDevice/formatRoundTrip - upload known bytes per texture format, pull them back, compare
//  35. GraphicsDevice/textureShapes   - the 3D / array / mip creation gates, asserted where they are today
//  36. GraphicsDevice/framesInFlight  - cycling the frame ring harder than the other modules do
//
//Group B originally also called for 3D and texture array round trips, which are not reachable.
//UnifiedTexture_create refuses every type except 2D, refuses levels > 1, and refuses length > 1 for anything
// that isn't 3D, see src/graphics/generic/texture.c.
//Module 35 pins those refusals instead.
//So the day the resource layer grows 3D support the asserts flip and say so rather than silently passing.
//
//Written against the C++ layer (graphics/graphics.hpp), so every handle releases itself. Module 36 reads the
//frame ring's own counters, which are device internals the wrapper deliberately does not expose; those go
//through the C handle and are called out where they happen.

#include "test_graphics_shared.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and so
//cannot be reached through the c namespace.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "graphics/generic/device_texture.h"
}}

using namespace oxc::c;

//34. Per format upload -> readback round trip.

//A DeviceTexture pull writes into the resource's own cpuData.
//DevicePullCallback only reports completion and does not hand over a buffer, unlike the TexturePullCallback
// that RenderTextures use.
//So the callback just counts, and the comparison happens after the wait.

namespace {

	using namespace oxc;
	using namespace oxc::gfx;

	void pullCompleted(void *resource, void *context) {
		(void) resource;
		++*(U32*) context;
	}

	//Formats worth round tripping, deliberately not all 76.
	//This runs per adapter, so the point is to cover the shapes that the upload and readback paths treat
	//differently (channel counts, texel sizes, signedness, block compression) rather than every permutation.
	//Compressed formats are included because their row pitch is computed from block size, which is exactly
	//where a copy path gets it wrong.
	//Every entry is one OxC3 requires of any adapter it runs on, so they are all expected to round trip;
	//there is deliberately no support check here, because a format quietly losing support should fail
	//rather than skip.

	const ETextureFormatId testRoundTripFormats[] = {
		ETextureFormatId_R8,   ETextureFormatId_RG8,     ETextureFormatId_RGBA8,  ETextureFormatId_BGRA8,
		ETextureFormatId_R8u,  ETextureFormatId_RGBA8u,  ETextureFormatId_R8i,    ETextureFormatId_RGBA8i,
		ETextureFormatId_R16,  ETextureFormatId_RGBA16,  ETextureFormatId_R16f,   ETextureFormatId_RGBA16f,
		ETextureFormatId_R32u, ETextureFormatId_RGBA32u, ETextureFormatId_R32f,   ETextureFormatId_RGBA32f,
		ETextureFormatId_BGR10A2,
		ETextureFormatId_BC4,  ETextureFormatId_BC5,     ETextureFormatId_BC7
	};

	//Optional formats: present only when the adapter claims the matching capability bit, unlike the required
	//table above.
	//ASTC and BCn are alternatives rather than both being required (the enum comments say so: if one is
	//absent the other has to be there), and BC4/BC5/BC7 already sit in the required table, so ASTC is the
	//half that had no coverage at all.

	struct TestOptionalFormat {
		ETextureFormatId formatId;
		EGraphicsDataTypes dataType;
	};

	const TestOptionalFormat testOptionalFormats[] = {
		{ ETextureFormatId_RGB32f,   EGraphicsDataTypes_RGB32f },
		{ ETextureFormatId_RGB32i,   EGraphicsDataTypes_RGB32i },
		{ ETextureFormatId_RGB32u,   EGraphicsDataTypes_RGB32u },
		{ ETextureFormatId_ASTC_4x4, EGraphicsDataTypes_ASTC   },
		{ ETextureFormatId_ASTC_8x8, EGraphicsDataTypes_ASTC   }
	};

	//One format's upload / readback / compare, shared by the required table and the optional one below.
	//seed varies the byte pattern per call so a stale readback from a previous format can't masquerade as
	//a pass.

	Bool roundTripFormat(
		Test *t,
		Device &dev,
		const gfx::CommandList &emptyList,
		ETextureFormatId formatId,
		U16 w,
		U16 h,
		U64 seed
	) {

		const Allocator *alloc = dev.alloc();

		const c::ETextureFormat format = ETextureFormatId_unpack[formatId];
		const U64 texSize = ETextureFormat_getSize(format, w, h, 1);

		//createTexture demands the initial data be exactly the format's size for these dimensions, so this
		//doubles as a check that getSize agrees with what the resource layer expects.

		c::Buffer src = Buffer_createNull();

		if(!Test_assert(t, "srcAlloc", Buffer_createUninitializedBytes(texSize, alloc, &src, &t->err)))
			return false;

		for(U64 j = 0; j < texSize; ++j)
			src.ptrNonConst[j] = (U8) ((j * 7 + seed * 31 + 1) & 0xFF);

		c::Buffer upload = Buffer_createNull();
		Bool ok = Test_assert(t, "uploadCopy", Buffer_createCopy(src, alloc, &upload, &t->err));

		gfx::DeviceTexture texture;

		if(ok)
			ok = Test_assert(t, "create", dev.createTexture(
				ETextureType_2D, formatId, EGraphicsResourceFlag_CPUBacked,
				w, h, 1, "Format round trip", &upload, texture, nullptr, &t->err
			));

		//createTexture takes ownership of upload on success.
		//On failure it is still ours.

		if(!ok)
			Buffer_free(&upload, alloc);

		U32 pulled = 0;

		if(ok)
			ok = Test_assert(t, "pull", texture.pullRegion(0, 0, 0, 0, 0, 0, pullCompleted, &pulled, &t->err));

		//The upload is issued by the same submit that services the pull, so one round trip is enough.

		if(ok)
			ok = Test_assert(t, "submit", dev.submit({ &emptyList }, {}, 0, 0, &t->err));

		if(ok)
			ok = Test_assert(t, "wait", dev.wait(&t->err));

		Bool matched = false;

		if (ok) {

			Test_assert(t, "pullCalled", pulled == 1);

			//The readback lands in the texture's own cpuData.
			//Compare it byte for byte against what went up.

			const c::DeviceTexture *texPtr = texture.data();

			const Bool sameLen = Buffer_length(texPtr->cpuData) == texSize;
			Test_assert(t, "pullLength", sameLen);

			const Bool same = sameLen && Buffer_eq(
				Buffer_createRefConst(texPtr->cpuData.ptr, texSize),
				Buffer_createRefConst(src.ptr, texSize)
			);

			matched = Test_assert(t, "pullMatches", same);
		}

		Buffer_free(&src, alloc);
		return matched;
	}

	//submitCommands refuses a submit that carries neither a command list nor a swapchain, so an empty list
	//is what lets these round trips ride a real frame. The uploads and pulls themselves are queued on the
	//device, not recorded into this list.
	//
	//The C form asserted that a ListCommandListRef could be built from it as well; Device::submit builds
	//that list itself, so there is nothing left here for that assert to have checked.

	Bool makeEmptyList(Test *t, Device &dev, gfx::CommandList &emptyList) {
		return
			Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, emptyList, true, &t->err)) &&
			Test_assert(t, "beginList", emptyList.begin(true, &t->err)) &&
			Test_assert(t, "endList", emptyList.end(&t->err));
	}
}

extern "C" void Test_graphicsFormatRoundTrip(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "GraphicsDevice/formatRoundTrip");

	Device dev = Device::share(deviceRef);

	gfx::CommandList emptyList;

	if(!makeEmptyList(t, dev, emptyList))
		return;

	//A multiple of 4 in both axes so every block compressed format covers whole blocks.

	const U16 w = 8, h = 8;

	const U64 formatCount = sizeof(testRoundTripFormats) / sizeof(testRoundTripFormats[0]);
	U32 roundTripped = 0;

	for (U64 i = 0; i < formatCount; ++i)
		if(roundTripFormat(t, dev, emptyList, testRoundTripFormats[i], w, h, i))
			++roundTripped;

	//Every format in the table is required, so anything less than all of them is a failure rather than a skip.

	Test_assert(t, "roundTrippedAll", roundTripped == formatCount);

	Log::debugLn(
		*dev.alloc(), "-- formatRoundTrip: %" PRIu32 " / %" PRIu64 " formats round tripped",
		roundTripped, formatCount
	);

	//Optional formats, each paired with the capability bit that promises it.
	//Unlike the table above these are skipped when the device doesn't claim them, which is a legitimate answer
	// rather than a regression.
	//When the bit IS claimed the round trip has to work,
	// and that is what turns the claim into something checkable instead of a bit reporting on itself.

	const GraphicsDeviceCapabilities caps = dev.info().capabilities;

	U32 optionalRun = 0, optionalSkipped = 0;

	for (U64 i = 0; i < sizeof(testOptionalFormats) / sizeof(testOptionalFormats[0]); ++i) {

		const TestOptionalFormat opt = testOptionalFormats[i];

		if(!(caps.flags.dataTypes & opt.dataType)) {
			++optionalSkipped;
			continue;
		}

		if(Test_assert(t, "optionalFormat", roundTripFormat(
			t, dev, emptyList, opt.formatId, w, h, formatCount + i
		)))
			++optionalRun;
	}

	Log::debugLn(
		*dev.alloc(),
		"-- formatRoundTrip: %" PRIu32 " optional formats round tripped, %" PRIu32 " not claimed by this adapter",
		optionalRun, optionalSkipped
	);
}

//35. Texture shape gates.
//These assert the resource layer's current limits rather than a feature.
//Each one is a TODO in UnifiedTexture_create.
//When one is lifted the matching assert here fails and points at what to update.

extern "C" void Test_graphicsTextureShapes(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "GraphicsDevice/textureShapes");

	Device dev = Device::share(deviceRef);
	const Allocator *alloc = dev.alloc();

	//Helper shaped inline rather than as a function: each case wants a different size of initial data, and
	//createTexture insists the data length matches the format size exactly before it reaches the shape gates.

	const ETextureFormatId formatId = ETextureFormatId_RGBA8;
	const c::ETextureFormat format = ETextureFormatId_unpack[formatId];

	//3D is refused outright today, even though the descriptor layer already understands Texture3D views.

	{
		const U64 size = ETextureFormat_getSize(format, 4, 4, 4);
		c::Buffer dat = Buffer_createNull();

		if (Test_assert(t, "alloc3D", Buffer_createEmptyBytes(size, alloc, &dat, &t->err))) {

			gfx::DeviceTexture tex;

			Test_assert(t, "refuse3D", !dev.createTexture(
				ETextureType_3D, formatId, EGraphicsResourceFlag_CPUBacked,
				4, 4, 4, "Shape gate", &dat, tex, nullptr, nullptr
			));

			Test_assert(t, "refuse3DNoLeak", !tex.valid());
			Buffer_free(&dat, alloc);
		}
	}

	//Cube is equally refused, and for the same reason (only 2D passes the type gate).

	{
		const U64 size = ETextureFormat_getSize(format, 4, 4, 1);
		c::Buffer dat = Buffer_createNull();

		if (Test_assert(t, "allocCube", Buffer_createEmptyBytes(size, alloc, &dat, &t->err))) {

			gfx::DeviceTexture tex;

			Test_assert(t, "refuseCube", !dev.createTexture(
				ETextureType_Cube, formatId, EGraphicsResourceFlag_CPUBacked,
				4, 4, 1, "Shape gate", &dat, tex, nullptr, nullptr
			));

			Test_assert(t, "refuseCubeNoLeak", !tex.valid());
			Buffer_free(&dat, alloc);
		}
	}

	//length > 1 on a 2D texture is refused by the length gate before the type gate is reached, so this is a
	//distinct path from refuse3D even though both end in a rejection.

	{
		const U64 size = ETextureFormat_getSize(format, 4, 4, 2);
		c::Buffer dat = Buffer_createNull();

		if (Test_assert(t, "allocArray", Buffer_createEmptyBytes(size, alloc, &dat, &t->err))) {

			gfx::DeviceTexture tex;

			Test_assert(t, "refuse2DArray", !dev.createTexture(
				ETextureType_2D, formatId, EGraphicsResourceFlag_CPUBacked,
				4, 4, 2, "Shape gate", &dat, tex, nullptr, nullptr
			));

			Test_assert(t, "refuse2DArrayNoLeak", !tex.valid());
			Buffer_free(&dat, alloc);
		}
	}

	//A zero extent is refused on every axis; length is the one most likely to be left at 0 by a caller that
	//thinks of a 2D texture as having no depth.

	{
		gfx::DeviceTexture tex;
		c::Buffer empty = Buffer_createNull();

		Test_assert(t, "refuseZeroLength", !dev.createTexture(
			ETextureType_2D, formatId, EGraphicsResourceFlag_CPUBacked,
			4, 4, 0, "Shape gate", &empty, tex, nullptr, nullptr
		));

		Test_assert(t, "refuseZeroWidth", !dev.createTexture(
			ETextureType_2D, formatId, EGraphicsResourceFlag_CPUBacked,
			0, 4, 1, "Shape gate", &empty, tex, nullptr, nullptr
		));

		Test_assert(t, "refuseZeroNoLeak", !tex.valid());
	}

	//Above the documented limits of 16384 / 16384 / 256.
	//It uses no initial data, so the size check can't be what rejects it; the extent gate is.

	{
		gfx::DeviceTexture tex;
		c::Buffer empty = Buffer_createNull();

		Test_assert(t, "refuseTooWide", !dev.createTexture(
			ETextureType_2D, formatId, EGraphicsResourceFlag_CPUBacked,
			16385, 4, 1, "Shape gate", &empty, tex, nullptr, nullptr
		));

		Test_assert(t, "refuseTooWideNoLeak", !tex.valid());
	}
}

//36. Frames in flight.
//The other modules submit once or twice; this one cycles the ring several times over so the per frame
//resources (command allocators, the globals buffer, the staging and readback rings, resourcesInFlight) are
//reused rather than touched once.

extern "C" void Test_graphicsFramesInFlight(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "GraphicsDevice/framesInFlight");

	Device dev = Device::share(deviceRef);
	const Allocator *alloc = dev.alloc();

	//submitId, fifId and pendingPulls are the frame ring's own bookkeeping, which is exactly what this
	//module is about and is not something graphics.hpp exposes, so they come off the device directly.

	const GraphicsDevice *device = deviceOf(dev.handle());

	//Read the live count rather than assuming MAX_FRAMES_IN_FLIGHT: it is 2 on android and 3 elsewhere.

	const U8 fif = dev.framesInFlight();

	Test_assert(t, "framesInFlightSane", fif >= 2 && fif <= MAX_FRAMES_IN_FLIGHT);

	//As in formatRoundTrip: a submit needs to carry something, so every frame below rides this empty list.

	gfx::CommandList emptyList;

	if(!makeEmptyList(t, dev, emptyList))
		return;

	const U64 startSubmit = device->submitId;

	//Enough submits to wrap the ring more than twice, so a frame index is reused while an earlier one is
	//still being retired.

	const U32 submits = (U32) fif * 3;

	for (U32 i = 0; i < submits; ++i)
		if(!Test_assert(t, "cycleSubmit", dev.submit({ &emptyList }, {}, 0, 0, &t->err)))
			break;

	Test_assert(t, "cycleWait", dev.wait(&t->err));

	//submitId advances once per submit, and fifId must land back inside the ring.

	Test_assert(t, "submitIdAdvanced", device->submitId == startSubmit + submits);
	Test_assert(t, "fifIdInRange", device->fifId < fif);

	//Uploads across consecutive frames: each iteration creates a CPU backed texture with a distinct pattern
	//and pulls it back in the same frame, so the staging and readback rings are exercised on every frame
	//index rather than just the first.

	U32 verified = 0;

	for (U32 i = 0; i < (U32) fif * 2; ++i) {

		const U32 pattern = 0xA5000000u | i;

		c::Buffer dat = Buffer_createNull();

		if(!Test_assert(t, "ringAlloc", Buffer_createUninitializedBytes(4 * 4 * 4, alloc, &dat, &t->err)))
			break;

		for(U64 j = 0; j < 4 * 4; ++j)
			((U32*) dat.ptrNonConst)[j] = pattern;

		gfx::DeviceTexture tex;

		Bool ok = Test_assert(t, "ringCreate", dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_CPUBacked,
			4, 4, 1, "Frame ring texture", &dat, tex, nullptr, &t->err
		));

		if(!ok) {
			Buffer_free(&dat, alloc);
			break;
		}

		U32 pulled = 0;

		ok = Test_assert(t, "ringPull", tex.pullRegion(0, 0, 0, 0, 0, 0, pullCompleted, &pulled, &t->err));

		if(ok)
			ok = Test_assert(t, "ringSubmit", dev.submit({ &emptyList }, {}, 0, 0, &t->err));

		if(ok)
			ok = Test_assert(t, "ringWait", dev.wait(&t->err));

		//Verify from cpuData rather than from the callback: the pattern proves this frame's own upload came
		//back, not a leftover from the previous frame index.

		if (ok && pulled == 1) {

			const c::DeviceTexture *texPtr = tex.data();

			if (
				Buffer_length(texPtr->cpuData) >= sizeof(U32) &&
				((const U32*) texPtr->cpuData.ptr)[0] == pattern
			)
				++verified;
		}
	}

	Test_assert(t, "ringRoundTrips", verified == (U32) fif * 2);

	//Readback reservations are idempotent in the shrinking direction and reject a null device; doing this
	//after the ring has wrapped means the reserve hits an already populated readback buffer.

	Test_assert(t, "reserveGrow", dev.reserveReadback(64 * KIBI, &t->err));
	Test_assert(t, "reserveNoShrink", dev.reserveReadback(0, &t->err));
	Test_assert(t, "reserveNullDevice", !GraphicsDeviceRef_reserveReadback(nullptr, 0, nullptr));

	//The ring must be drained by the wait above; nothing should still be pending.

	Test_assert(t, "noPendingPulls", !device->pendingPulls.length);

	//A large pull grows the readback buffer, and frames that read nothing back shrink it again, but not under the
	//most reserved for a frame: 8 MiB here, above the 4 MiB the empty frames alone would shrink it to. The check
	//spans 64 frames, so two spans of quiet frames hold one without the pull in it.

	const U64 floor = 8 * MIBI, bigLen = 24 * MIBI;

	Test_assert(t, "reserveFloor", dev.reserveReadback(floor, &t->err));

	c::Buffer big = Buffer_createNull();

	if(!Test_assert(t, "bigAlloc", Buffer_createUninitializedBytes(bigLen, alloc, &big, &t->err)))
		return;

	for(U64 j = 0; j < bigLen / sizeof(U32); ++j)
		((U32*) big.ptrNonConst)[j] = (U32) j * 2654435761u;

	gfx::DeviceBuffer large;

	if(!Test_assert(t, "bigCreate", dev.createBufferData(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Readback shrink buffer", &big, large,
		nullptr, &t->err
	))) {
		Buffer_free(&big, alloc);
		return;
	}

	U32 pulled = 0;

	Bool ok =
		Test_assert(t, "bigPull", large.pullRegion(0, bigLen, pullCompleted, &pulled, &t->err)) &&
		Test_assert(t, "bigSubmit", dev.submit({ &emptyList }, {}, 0, 0, &t->err)) &&
		Test_assert(t, "bigWait", dev.wait(&t->err));

	const U64 grown = ok ? bufferOf(device->stagingReadback)->resource.size / 3 : 0;
	Test_assert(t, "readbackGrew", ok && pulled == 1 && grown >= bigLen);

	for (U32 i = 0; ok && i < 140; ++i)
		ok = Test_assert(t, "quietSubmit", dev.submit({ &emptyList }, {}, 0, 0, &t->err));

	ok = ok && Test_assert(t, "quietWait", dev.wait(&t->err));

	const U64 shrunk = ok ? bufferOf(device->stagingReadback)->resource.size / 3 : 0;
	Test_assert(t, "readbackShrank", ok && shrunk < grown);
	Test_assert(t, "readbackKeepsFloor", ok && shrunk >= floor);

	//A pull after the swap still lands: cleared on the host first, so only the GPU's copy can bring the data back.

	const c::Buffer cpu = large.data()->cpuData;
	pulled = 0;

	ok = ok &&
		Test_assert(t, "hostCleared", Buffer_setAllToU8(Buffer_createRef((void*) cpu.ptr, 4 * KIBI), 0, &t->err)) &&
		Test_assert(t, "smallPull", large.pullRegion(0, 4 * KIBI, pullCompleted, &pulled, &t->err)) &&
		Test_assert(t, "smallSubmit", dev.submit({ &emptyList }, {}, 0, 0, &t->err)) &&
		Test_assert(t, "smallWait", dev.wait(&t->err));

	Bool same = ok && pulled == 1;

	for(U64 j = 0; same && j < 4 * KIBI / sizeof(U32); ++j)
		same = ((const U32*) cpu.ptr)[j] == (U32) j * 2654435761u;

	Test_assert(t, "pullAfterShrink", same);
}
