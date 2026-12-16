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

//shader_compiler/test_isa/test_shader_compiler_isa_alloc.cpp

//The rows below drive SpvISA_listSupportedTargets() through a deterministic amdllpc stand-in and watch which
// allocator every captured process buffer is released with. Process_spawn() allocates the captured stdout/stderr
// with the platform allocator (Platform_instance->alloc), so those buffers must come back to that allocator too;
//freeing them with the caller allocator is a foreign free.
//
//The suite's executable lives in its own folder (bin/isa_test) that CMake fills with rga/utils/amdllpc: a shell
// script stand-in for the real tool, so the app-dir relative lookup finds it and never touches the installed
// amdllpc. The stand-in appends every gfxip it was asked about to a marker file, which is how the rows prove each
// candidate was really served by the stand-in.

#include "test_shader_compiler_isa_shared.h"

#include "platforms/platform.h"
#include "platforms/file.h"
#include "shader_compiler/spirv_isa.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/buffer.h"
#include "types/container/string.h"
#include "types/base/string_read_helper.h"

#include <stdlib.h>

namespace {

	//State of one tracking caller allocator. Lives on the test's stack and reaches the callbacks through
	// Allocator.ptr, so nothing here is global mutable state.
	struct IsaAllocTracker {

		//Private arena every caller allocation comes from. The arena is never handed back while the rows run, so
		// its address range can't be reused by the platform allocator for a process buffer, and a free inside the
		// range is unambiguously a free of one of this tracker's own allocations.
		U8 *arena;
		U64 arenaCapacity;
		U64 arenaUsed;

		U64 ownFrees;
		U64 foreignFrees;
		Bool overflowed;
	};

	//Same contract as the platform allocator (16-byte aligned, managed buffer), served from the arena instead.
	Bool isaAllocTrack(void *tracker, U64 length, Buffer *output, Error *e_rr) {

		Bool s_uccess = true;
		IsaAllocTracker *t = (IsaAllocTracker*) tracker;
		const U64 aligned = (length + 15) &~ (U64) 15;

		if(!output)
			retError(clean, Error_nullPointer(2, "isaAllocTrack() output is required"));

		if(t->arenaUsed + aligned > t->arenaCapacity) {
			t->overflowed = true;
			retError(clean, Error_outOfBounds(
				0, t->arenaUsed + aligned, t->arenaCapacity, "isaAllocTrack() arena exhausted"
			));
		}

		else {
			const U64 start = t->arenaUsed;
			t->arenaUsed += aligned;
			*output = Buffer_createManagedPtr(t->arena + start, length);
		}

	clean:
		return s_uccess;
	}

	void isaFreeTrack(void *tracker, Buffer buf) {

		IsaAllocTracker *t = (IsaAllocTracker*) tracker;

		const U64 offset = buf.ptr ? (U64) ((const U8*) buf.ptr - t->arena) : (U64) -1;

		if(buf.ptr && offset < t->arenaUsed) {
			//One of this tracker's own allocations: the arena owns its memory, so there is nothing to release.
			++t->ownFrees;
			return;
		}

		//Not handed out by this tracker: a buffer the platform allocator made (captured process output).
		//Hand it back to the allocator that owns it instead of corrupting the arena's bookkeeping.
		++t->foreignFrees;

		const Allocator *platform = Platform_instance->alloc;
		platform->free(platform->ptr, buf);
	}

	const U64 isaFixtureArenaCapacity = 1 << 20;

}

void Test_shaderCompilerIsaAllocator(Test *t) {

	Test_setModule(t, "ShaderCompiler isa allocator");

	const Allocator *platform = Platform_instance->alloc;

	//The arena backing the tracker comes from the platform allocator (16-byte aligned, like every capture);
	//only the blocks handed out from it go through the tracker, so the rows below stay about the code under
	// test rather than the test's own scaffolding.
	IsaAllocTracker tracker = { 0 };
	Buffer arenaBuf = Buffer_createNull();
	Error arenaErr = Error_none();
	const Bool arenaOk = platform->alloc(platform->ptr, isaFixtureArenaCapacity, &arenaBuf, &arenaErr);

	tracker.arena = (U8*) arenaBuf.ptr;
	tracker.arenaCapacity = arenaOk ? isaFixtureArenaCapacity : 0;

	if(!arenaOk) {
		Test_assert(t, "tracker arena allocated", false);
		Test_print(t, arenaErr.errorStr);
		return;
	}

	const Allocator caller = { &tracker, isaAllocTrack, isaFreeTrack };

	//The fixture (rga/utils/amdllpc next to this suite's exe, placed there by CMake) reports every gfxip it was
	// asked about by appending to a marker file. The marker sits in the platform's default directory (the working
	// directory this suite runs from), where the File API can read it back.
	const CharString marker = CharString_createRefCStrConst("called.marker");

	//A leftover marker from an earlier run would confuse the count, so start clean.
	File_remove(&marker, 10 * SECOND, platform, NULL);

	Error err = Error_none();
	CharString markerPath = CharString_createNull();
	const Bool markerPathOk = CharString_format(
		platform, &markerPath, &err, "%.*scalled.marker",
		(int) CharString_length(Platform_instance->defaultDir), Platform_instance->defaultDir.ptr
	);

	Test_assert(t, "marker path built", markerPathOk);
	if(!markerPathOk) {
		Test_print(t, err.errorStr);
		platform->free(platform->ptr, arenaBuf);
		return;
	}

	//The stand-in reads this; without it it would append to /dev/null and every row below would fail on its own.
	setenv("MARKER_FILE", markerPath.ptr, 1);
	CharString_free(&markerPath, platform);

	ListCharString out = {};
	Bool ok = SpvISA_listSupportedTargets(&caller, &out, &err);

	Test_assert(t, "list succeeds", ok);
	if(!ok)
		Test_print(t, err.errorStr);

	//Every candidate has to have gone through the stand-in next to the exe (the marker proves it) rather than
	// some other tool, and the stand-in speaks once per candidate.
	Buffer markerBuf = Buffer_createNull();
	Bool served = File_read(&marker, 10 * SECOND, 0, 0, NULL, &markerBuf, NULL) && Buffer_length(markerBuf);

	if(served) {
		const CharString content = CharString_createRefSizedConst((const C8*) markerBuf.ptr, Buffer_length(markerBuf), false);
		ListCharString lines = {};
		served = CharString_splitLine(content, &caller, &lines, NULL) && lines.length == 17;
		ListCharString_free(&lines, &caller);
	}

	//File_read captures with the platform allocator; hand the capture back to it.
	Buffer_free(&markerBuf, platform);

	Test_assert(t, "fixture served every candidate", served);

	const CharString expected[2] = {
		CharString_createRefCStrConst("gfx1100 (RDNA3)"),
		CharString_createRefCStrConst("gfx1200 (RDNA4)")
	};

	Test_assert(t, "lists two supported targets", out.length == 2);

	Bool linesMatch = out.length == 2;

	for(U64 i = 0; linesMatch && i < 2; ++i) {
		CharString line = CharString_createNull();
		linesMatch = ListCharString_get(out, i, &line, NULL) && CharString_equalsStringSensitive(&expected[i], &line);
		CharString_free(&line, &caller);
	}

	Test_assert(t, "supported target lines", linesMatch);

	ListCharString_free(&out, &caller);

	//The caller-side strings and list storage all went through the tracker; a run that never exercised them
	// would make the row below vacuous.
	Test_assert(t, "caller frees are tracked", tracker.ownFrees > 0 && !tracker.overflowed);

	//Process output was captured for every candidate (the fixture always writes), and every one of those frees
	// has to land on the platform allocator. Pre-fix the caller allocator got them instead, once per loop
	// iteration and again at cleanup.
	Test_assert(t, "no foreign frees", tracker.foreignFrees == 0);

	//Leave the environment and the disk as they were.
	unsetenv("MARKER_FILE");
	File_remove(&marker, 10 * SECOND, platform, NULL);
	platform->free(platform->ptr, arenaBuf);
}
