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

//graphics/test/interface/test_graphics_refused_buffer.c
//
//GraphicsDevice/refusedBuffer: a buffer create that fails gives back everything it took.
//A buffer the device refuses (bigger than its largest buffer) must not keep the device alive.
//The second half fails one allocation at a time inside the create, which reaches the failures an argument check cannot:
// the device has to be released again after each, whichever allocation was the one that failed,
// and the memory block that was set aside for the buffer or the render texture has to be given back.
//That half runs on a device of its own, whose instance allocates through FailingAllocator; the suite's device is untouched.
//GraphicsDevice/refusedReadback runs on that device too: a readback over a third of the largest buffer is refused, and the
// device reads back what is queued after it.
//GraphicsDevice/refusedReplay runs on that device too: a submit of a replayable list fails at each of its allocations in
// turn, and leaves the state of the list's buffers as it was.
//GraphicsDevice/refusedListFlags runs on the suite's device: a command list flag the device doesn't know is refused.

#include "test_graphics_shared.h"
#include "graphics/generic/instance.h"
#include "graphics/generic/commands.h"
#include "graphics/generic/render_texture.h"
#include "types/container/buffer.h"
#include "types/base/allocator.h"
#include "types/base/atomic.h"
#include "types/base/error.h"
#include "types/base/thread.h"
#include "types/base/constants.h"
#include "platforms/platform.h"

//Forwards to the platform allocator, except that while armed the Nth allocation of the arming thread fails.
//Only that thread counts: the device's workers allocate on their own schedule.

typedef struct FailingAllocator {

	Allocator alloc;
	const Allocator *inner;

	U64 thread;
	U64 failAt;        //1 based; 0 is disarmed
	U64 count;
	Bool hit;
	U8 padding[7];

} FailingAllocator;

static Bool FailingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	FailingAllocator *failing = (FailingAllocator*) allocator;

	if(failing->failAt && Thread_getId() == failing->thread && ++failing->count == failing->failAt) {
		failing->hit = true;
		retError(clean, Error_outOfMemory(0, "FailingAllocator_alloc() fails this allocation on purpose"));
	}

	gotoIfError3(clean, failing->inner->alloc(failing->inner->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void FailingAllocator_free(void *allocator, Buffer buf) {
	const FailingAllocator *failing = (const FailingAllocator*) allocator;
	failing->inner->free(failing->inner->ptr, buf);
}

//The blocks the device's allocator holds and how many of them are active
// (a dedicated block that nothing owns stays active, and a block freed from the end of the list is gone)

static void TestGraphics_blocks(GraphicsDeviceRef *deviceRef, U64 *length, U64 *active) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	*length = device->allocator.blocks.length;
	*active = 0;

	for(U64 i = 0; i < device->allocator.blocks.length; ++i)
		*active += !!device->allocator.blocks.ptr[i].isActive;
}

static void FailingAllocator_arm(FailingAllocator *failing, U64 failAt) {
	failing->thread = Thread_getId();
	failing->failAt = failAt;
	failing->count = 0;
	failing->hit = false;
}

//A device on the same adapter as the suite's, whose instance allocates through failing

static Bool TestGraphics_failingDevice(
	Test *t,
	GraphicsDeviceRef *suiteDevice,
	FailingAllocator *failing,
	RefPtrType *instanceType,
	GraphicsInstanceRef **instanceRef,
	GraphicsDeviceRef **deviceRef
) {

	const GraphicsDevice *suite = GraphicsDeviceRef_ptr(suiteDevice);
	const GraphicsInstance *suiteInstance = GraphicsInstanceRef_ptr(suite->instance);
	Bool created = false;

	failing->inner = Platform_instance->alloc;
	failing->alloc = (Allocator) { .ptr = failing, .alloc = FailingAllocator_alloc, .free = FailingAllocator_free };

	const GraphicsApplicationInfo appInfo = (GraphicsApplicationInfo) {
		.name = CharString_createRefCStrConst("OxC3 refused buffer test"),
		.version = 1
	};

	*instanceType = GraphicsInstance_makeType(suiteInstance->api, &failing->alloc);

	if(!Test_assert(t, "failingInstance", GraphicsInstance_create(
		&appInfo, suiteInstance->api, suiteInstance->flags | EGraphicsInstanceFlags_DisableGPUBV, &failing->alloc,
		instanceType, instanceRef, &t->err
	)))
		return false;

	//The same adapter as the suite's, matched by name

	ListGraphicsDeviceInfo infos = (ListGraphicsDeviceInfo) { 0 };

	if(Test_assert(t, "failingInfos", GraphicsInstance_getDeviceInfos(
		GraphicsInstanceRef_ptr(*instanceRef), &infos, NULL, &t->err
	))) {

		for(U64 i = 0; i < infos.length; ++i)
			if(Buffer_eq(
				Buffer_createRefConst(infos.ptr[i].name, sizeof(infos.ptr[i].name)),
				Buffer_createRefConst(suite->info.name, sizeof(suite->info.name))
			)) {

				created = Test_assert(t, "failingDevice", GraphicsDeviceRef_create(
					*instanceRef, &infos.ptr[i], EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default,
					NULL, NULL, deviceRef, &t->err
				));

				break;
			}
	}

	ListGraphicsDeviceInfo_free(&infos, Platform_instance->alloc);

	if(!created)
		RefPtr_dec(instanceRef);

	return created;
}

//Fails one allocation at a time inside the create of a buffer or a render texture of a size that gets a memory block of
// its own, where the device has one to give, until a create goes through.
//Every refused create has to leave the device's reference count and its memory blocks as they were.

static void TestGraphics_sweepCreate(Test *t, FailingAllocator *failing, GraphicsDeviceRef *failingDevice, Bool texture) {

	const CharString name = CharString_createRefCStrConst("refusedBuffer");
	Error err = Error_none();

	const U64 size = 64 * MIBI;        //A 4096 x 4096 RGBA8 texture is the same size
	const I64 before = AtomicI64_load(&failingDevice->refCount);

	U64 blocksBefore, activeBefore;
	TestGraphics_blocks(failingDevice, &blocksBefore, &activeBefore);

	Bool swept = false;

	for(U64 failAt = 1; failAt <= 512; ++failAt) {

		RefPtr *resource = NULL;

		FailingAllocator_arm(failing, failAt);

		const Bool created = texture ?
			GraphicsDeviceRef_createRenderTexture(
				failingDevice, ETextureType_2D, 4096, 4096, 1, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
				EMSAASamples_Off, NULL, &name, &resource, &err
			) :
			GraphicsDeviceRef_createBuffer(
				failingDevice, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, NULL, &name, size, &resource, &err
			);

		const Bool hit = failing->hit;
		FailingAllocator_arm(failing, 0);
		err = Error_none();

		//Fewer allocations than failAt: the sweep has covered every one and the create went through

		if(!hit) {
			swept = Test_assert(t, texture ? "sweepTextureCreated" : "sweepCreated", created && resource);
			RefPtr_dec(&resource);
			break;
		}

		Test_assert(t, texture ? "sweepTextureRefused" : "sweepRefused", !created && !resource);
		Test_assert(
			t, texture ? "sweepTextureReference" : "sweepReference", AtomicI64_load(&failingDevice->refCount) == before
		);

		U64 blocks, active;
		TestGraphics_blocks(failingDevice, &blocks, &active);
		Test_assert(t, texture ? "sweepTextureBlocks" : "sweepBlocks", blocks == blocksBefore && active == activeBefore);
	}

	Test_assert(t, texture ? "sweepTextureComplete" : "sweepComplete", swept);

	Test_assert(
		t, texture ? "sweepTextureReferenceAfter" : "sweepReferenceAfter", AtomicI64_load(&failingDevice->refCount) == before
	);

	U64 blocksAfter, activeAfter;
	TestGraphics_blocks(failingDevice, &blocksAfter, &activeAfter);

	Test_assert(
		t, texture ? "sweepTextureBlocksAfter" : "sweepBlocksAfter", blocksAfter == blocksBefore && activeAfter == activeBefore
	);
}

static void TestGraphics_countPull(void *resource, void *context) {
	(void) resource;
	++*(U32*) context;
}

//Submits one recorded empty list, which is what moves the queued uploads and pulls, and waits for it

static Bool TestGraphics_submitEmpty(GraphicsDeviceRef *deviceRef, CommandListRef *list, Error *e_rr) {

	CommandListRef *lists[1] = { list };
	ListCommandListRef refs = (ListCommandListRef) { 0 };

	return
		ListCommandListRef_createRefConst(lists, 1, &refs, e_rr) &&
		GraphicsDeviceRef_submitCommands(deviceRef, &refs, NULL, -1, 0, e_rr) &&
		GraphicsDeviceRef_wait(deviceRef, e_rr);
}

//A readback that needs more than a third of the largest buffer is refused by the submit that records it, with an out of
// bounds error, and the device still reads back what is queued after that.
//The device's largest buffer is lowered so the refused pull is a few MiB.
//The upload sites cannot be reached the same way: a transfer of a quarter of the staging buffer or more bypasses it,
// and the staging buffer never passes the cap.

static void TestGraphics_refusedReadback(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/refusedReadback");

	const CharString name = CharString_createRefCStrConst("refusedReadback");
	Error err = Error_none();

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	device->info.capabilities.maxBufferSize = 48 * MIBI;        //Thirds of 16 MiB, so a pull over 16 MiB is refused

	CommandListRef *list = NULL;
	DeviceBufferRef *small = NULL;
	DeviceBufferRef *large = NULL;
	U32 pulled = 0;

	const EGraphicsResourceFlag flags = EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked;

	if (
		!Test_assert(t, "readbackList", GraphicsDeviceRef_createCommandList(
			deviceRef, KIBI, 16, 8, ECommandListFlags_AllowResize, &list, &err
		)) ||
		!Test_assert(t, "readbackListBegin", CommandListRef_begin(list, true, U64_MAX, &err)) ||
		!Test_assert(t, "readbackListEnd", CommandListRef_end(list, &err)) ||
		!Test_assert(t, "readbackSmall", GraphicsDeviceRef_createBuffer(
			deviceRef, EDeviceBufferUsage_None, flags, NULL, &name, 4096, &small, &err
		)) ||
		!Test_assert(t, "readbackLarge", GraphicsDeviceRef_createBuffer(
			deviceRef, EDeviceBufferUsage_None, flags, NULL, &name, 20 * MIBI, &large, &err
		)) ||
		!Test_assert(t, "readbackUpload", TestGraphics_submitEmpty(deviceRef, list, &err))
	)
		goto clean;

	//The first pull creates the readback staging buffer at the size it needs, which is far below the large pull

	Test_assert(t, "readbackSmallPull", DeviceBufferRef_pullRegion(small, 0, 0, TestGraphics_countPull, &pulled, &err));
	Test_assert(t, "readbackSmallSubmit", TestGraphics_submitEmpty(deviceRef, list, &err));
	Test_assert(t, "readbackSmallPulled", pulled == 1);

	err = Error_none();

	Test_assert(t, "readbackLargePull", DeviceBufferRef_pullRegion(large, 0, 0, TestGraphics_countPull, &pulled, &err));

	const Bool refused = !TestGraphics_submitEmpty(deviceRef, list, &err);

	Test_assert(t, "readbackRefused", refused);
	Test_assert(t, "readbackOutOfBounds", err.genericError == EGenericError_OutOfBounds);
	Test_assert(t, "readbackNotCalled", pulled == 1);

	err = Error_none();

	//Nothing of the refused pull stays queued, so the next one is read back as usual

	Test_assert(t, "readbackAfterPull", DeviceBufferRef_pullRegion(small, 0, 0, TestGraphics_countPull, &pulled, &err));
	Test_assert(t, "readbackAfterSubmit", TestGraphics_submitEmpty(deviceRef, list, &err));
	Test_assert(t, "readbackAfterPulled", pulled == 2);

clean:

	GraphicsDeviceRef_wait(deviceRef, NULL);
	RefPtr_dec(&large);
	RefPtr_dec(&small);
	RefPtr_dec(&list);
}

//Records list as one copy of len bytes from src to dst

static Bool TestGraphics_recordCopy(
	CommandListRef *list, DeviceBufferRef *src, DeviceBufferRef *dst, U64 len, Error *e_rr
) {
	return
		CommandListRef_begin(list, true, U64_MAX, e_rr) &&
		CommandListRef_startScope(list, NULL, 1, NULL, ECommandScopeFlags_None, NULL, NULL, 0, e_rr) &&
		CommandListRef_copyBuffer(list, src, dst, (CopyBufferRegion) { .length = len }, e_rr) &&
		CommandListRef_endScope(list, e_rr) &&
		CommandListRef_end(list, e_rr);
}

//Submits one recorded list without waiting for it

static Bool TestGraphics_submitList(GraphicsDeviceRef *deviceRef, CommandListRef *list, Error *e_rr) {

	CommandListRef *lists[1] = { list };
	ListCommandListRef refs = (ListCommandListRef) { 0 };

	return
		ListCommandListRef_createRefConst(lists, 1, &refs, e_rr) &&
		GraphicsDeviceRef_submitCommands(deviceRef, &refs, NULL, -1, 0, e_rr);
}

//GraphicsDevice/refusedReplay: a submit of a replayable list that fails at one of its allocations, whichever one, leaves
// the device's state of the list's buffers as it was, and nothing that the next submits trip over.
//Before each failing submit a plain list writes the replayable list's source without a wait, so that write may still run
// when the failure happens; a plain list reading the source next has to be ordered after that write by the source's
// state, which the validation layer checks under OXC3_TEST_VALIDATION=1.
//The replayable list is recorded again before every failing submit, so each of them translates it anew.

static void TestGraphics_refusedReplay(Test *t, FailingAllocator *failing, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/refusedReplay");

	const CharString name = CharString_createRefCStrConst("refusedReplay");
	Error err = Error_none();

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const ECommandListFlags flags = (ECommandListFlags) (ECommandListFlags_AllowResize | ECommandListFlags_Replayable);
	const U64 len = 16 * sizeof(U32);

	GraphicsInstance *instance = GraphicsInstanceRef_ptr(device->instance);
	const U64 errorsBefore = GraphicsInstance_getValidationErrors(instance);
	const U64 warningsBefore = GraphicsInstance_getValidationWarnings(instance);

	CommandListRef *replay = NULL;
	CommandListRef *writer = NULL;
	CommandListRef *reader = NULL;
	DeviceBufferRef *seed = NULL;
	DeviceBufferRef *source = NULL;
	DeviceBufferRef *target = NULL;
	U32 pulled = 0;

	if (
		!Test_assert(t, "replaySeed", GraphicsDeviceRef_createBuffer(
			deviceRef, EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, NULL, &name, len, &seed, &err
		)) ||
		!Test_assert(t, "replaySource", GraphicsDeviceRef_createBuffer(
			deviceRef, EDeviceBufferUsage_None, EGraphicsResourceFlag_None, NULL, &name, len, &source, &err
		)) ||
		!Test_assert(t, "replayTarget", GraphicsDeviceRef_createBuffer(
			deviceRef, EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, NULL, &name, len, &target, &err
		)) ||
		!Test_assert(t, "replayList", GraphicsDeviceRef_createCommandList(deviceRef, KIBI, 16, 8, flags, &replay, &err)) ||
		!Test_assert(t, "replayWriter", GraphicsDeviceRef_createCommandList(
			deviceRef, KIBI, 16, 8, ECommandListFlags_AllowResize, &writer, &err
		)) ||
		!Test_assert(t, "replayReader", GraphicsDeviceRef_createCommandList(
			deviceRef, KIBI, 16, 8, ECommandListFlags_AllowResize, &reader, &err
		)) ||
		!Test_assert(t, "replayWriterRecord", TestGraphics_recordCopy(writer, seed, source, len, &err)) ||
		!Test_assert(t, "replayReaderRecord", TestGraphics_recordCopy(reader, source, target, len, &err))
	)
		goto clean;

	U32 *seedWords = (U32*) DeviceBufferRef_ptr(seed)->cpuData.ptrNonConst;
	const U32 *targetWords = (const U32*) DeviceBufferRef_ptr(target)->cpuData.ptr;
	Bool swept = false;

	for(U32 failAt = 1; failAt <= 512; ++failAt) {

		//New words go through the seed into the source, by a write that isn't waited for

		for(U32 i = 0; i < 16; ++i)
			seedWords[i] = (failAt << 8) | i;

		if (
			!Test_assert(t, "replayRecord", TestGraphics_recordCopy(replay, source, target, len, &err)) ||
			!Test_assert(t, "replayDirty", DeviceBufferRef_markDirty(seed, 0, 0, &err)) ||
			!Test_assert(t, "replayWrite", TestGraphics_submitList(deviceRef, writer, &err))
		)
			break;

		const U64 misses = device->replayMisses;

		FailingAllocator_arm(failing, failAt);

		const Bool submitted = TestGraphics_submitList(deviceRef, replay, &err);
		const Bool hit = failing->hit;

		FailingAllocator_arm(failing, 0);
		err = Error_none();

		//Fewer allocations than failAt: the sweep has covered every one and the submit translated it

		if(!hit) {
			swept = Test_assert(t, "replaySwept", submitted && (device->breadcrumbs || device->replayMisses == misses + 1));
			break;
		}

		Test_assert(t, "replayRefused", !submitted);

		//The reader copies what the writer put in the source, ordered after that write by the source's state

		const U32 before = pulled;

		Test_assert(t, "replayAfterPull", DeviceBufferRef_pullRegion(target, 0, 0, TestGraphics_countPull, &pulled, &err));
		Test_assert(t, "replayAfterSubmit", TestGraphics_submitEmpty(deviceRef, reader, &err));
		Test_assert(t, "replayAfterPulled", pulled == before + 1);

		Bool copied = true;

		for(U32 i = 0; i < 16; ++i)
			copied = copied && targetWords[i] == ((failAt << 8) | i);

		Test_assert(t, "replayAfterCopied", copied);
		err = Error_none();
	}

	Test_assert(t, "replaySweepComplete", swept);

	//Only counts under OXC3_TEST_VALIDATION=1; this device's instance is not the one the suite checks at its end

	Test_assert(t, "replayValidationClean",
		GraphicsInstance_getValidationErrors(instance) == errorsBefore &&
		GraphicsInstance_getValidationWarnings(instance) == warningsBefore
	);

clean:

	FailingAllocator_arm(failing, 0);
	GraphicsDeviceRef_wait(deviceRef, NULL);
	RefPtr_dec(&reader);
	RefPtr_dec(&writer);
	RefPtr_dec(&replay);
	RefPtr_dec(&target);
	RefPtr_dec(&source);
	RefPtr_dec(&seed);
}

//GraphicsDevice/refusedListFlags: a command list keeps the ECommandListFlags it was created with, and a flag the device
// doesn't know is refused before anything is created or referenced.
//In C, since a C++ enum can't hold a value outside its enumerators' bits.

static void TestGraphics_refusedListFlags(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/refusedListFlags");

	Error err = Error_none();
	const I64 before = AtomicI64_load(&deviceRef->refCount);

	const ECommandListFlags known[4] = {
		ECommandListFlags_None,
		ECommandListFlags_AllowResize,
		ECommandListFlags_Replayable,
		ECommandListFlags_All
	};

	for(U64 i = 0; i < 4; ++i) {

		CommandListRef *list = NULL;
		err = Error_none();

		const Bool created = GraphicsDeviceRef_createCommandList(deviceRef, KIBI, 16, 8, known[i], &list, &err);

		Test_assert(t, "flagsCreated", created && list && !err.genericError);
		Test_assert(t, "flagsKept", list && CommandListRef_ptr(list)->flags == known[i]);
		Test_assert(t, "flagsNotRecorded", list && !CommandListRef_ptr(list)->recordId);

		RefPtr_dec(&list);
	}

	{
		CommandListRef *list = NULL;
		Test_assert(t, "flagsNoErrorCreated", GraphicsDeviceRef_createCommandList(
			deviceRef, KIBI, 16, 8, ECommandListFlags_All, &list, NULL
		) && list);
		RefPtr_dec(&list);
	}

	//The first bit past the known ones, the known ones with it, and a far one

	const ECommandListFlags unknown[3] = {
		(ECommandListFlags) (ECommandListFlags_All + 1),
		(ECommandListFlags) (ECommandListFlags_All | (ECommandListFlags_All + 1)),
		(ECommandListFlags) (1 << 30)
	};

	for(U64 i = 0; i < 3; ++i) {

		CommandListRef *list = NULL;
		err = Error_none();

		const Bool created = GraphicsDeviceRef_createCommandList(deviceRef, KIBI, 16, 8, unknown[i], &list, &err);

		Test_assert(t, "flagsRefused", !created && !list);
		Test_assert(t, "flagsInvalid", err.genericError == EGenericError_InvalidParameter && err.paramId == 4);

		//An out of its own: if the row above created a list by mistake, its out would be refused for not being empty

		CommandListRef *quiet = NULL;
		err = Error_none();

		Test_assert(t, "flagsNoErrorRefused", !GraphicsDeviceRef_createCommandList(
			deviceRef, KIBI, 16, 8, unknown[i], &quiet, NULL
		) && !quiet);

		RefPtr_dec(&list);
		RefPtr_dec(&quiet);
	}

	Test_assert(t, "flagsReference", AtomicI64_load(&deviceRef->refCount) == before);
}

void Test_graphicsRefusedBuffer(Test *t, GraphicsDeviceRef *deviceRef) {

	TestGraphics_refusedListFlags(t, deviceRef);

	Test_setModule(t, "GraphicsDevice/refusedBuffer");

	const CharString name = CharString_createRefCStrConst("refusedBuffer");
	Error err = Error_none();

	//Refused for its size: the argument checks run after the device is referenced

	{
		const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
		const I64 before = AtomicI64_load(&deviceRef->refCount);

		for(U64 i = 0; i < 4; ++i) {

			DeviceBufferRef *buffer = NULL;

			const Bool created = GraphicsDeviceRef_createBuffer(
				deviceRef, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, NULL, &name,
				device->info.capabilities.maxBufferSize + 1, &buffer, &err
			);

			Test_assert(t, "refusedSize", !created && !buffer);
			err = Error_none();
		}

		Test_assert(t, "refusedReference", AtomicI64_load(&deviceRef->refCount) == before);
	}

	//An allocation that fails inside the create, whichever one it is

	FailingAllocator failing = (FailingAllocator) { 0 };
	RefPtrType instanceType = (RefPtrType) { 0 };
	GraphicsInstanceRef *instanceRef = NULL;
	GraphicsDeviceRef *failingDevice = NULL;

	if(!TestGraphics_failingDevice(t, deviceRef, &failing, &instanceType, &instanceRef, &failingDevice))
		return;

	TestGraphics_sweepCreate(t, &failing, failingDevice, false);
	TestGraphics_sweepCreate(t, &failing, failingDevice, true);
	TestGraphics_refusedReadback(t, failingDevice);
	TestGraphics_refusedReplay(t, &failing, failingDevice);

	RefPtr_dec(&failingDevice);
	RefPtr_dec(&instanceRef);
}
