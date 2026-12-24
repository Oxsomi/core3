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

//types/container/test/test_types_container_hpp.cpp
//
//Exercises the C++ RAII wrappers oxc::List and oxc::JobQueue (the C++ equivalents of the
//test_types_container_list.c and test_types_container_job_queue.c coverage), including
//C++ callables with captures and the shutdown-discard path (which must free their storage).

#include <memory>        //std::make_unique for a move-only callable

#include "types/container/list.hpp"
#include "types/container/job_queue.hpp"

//web: threads can't spawn (no -pthread yet), and JobQueue's inline mode (threadCount 1) runs jobs on the waiting thread.
//All ordering/fan-out/failure semantics still hold, so the suite runs with 1 context there instead of skipping.
//The include is not optional: _PLATFORM_TYPE and PLATFORM_WEB come from platform_types.h,
// and while both are undefined the preprocessor compares 0 == 0 and quietly picks 1 on EVERY platform,
// which turns the whole multi threaded JobQueue suite into a single threaded one without failing anything.

#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
	#define JOBQUEUE_TEST_THREADS 1
#else
	#define JOBQUEUE_TEST_THREADS 4
#endif

//The C test framework carries an extern "C" guard, so include it inside oxc::c (after the wrappers,
// which already pulled its C-header deps into oxc::c).
//Its declarations then live in oxc::c with C linkage, matching the C-compiled framework,
// and share the same oxc::c::Allocator / Error types, so t->alloc is already an oxc::c::Allocator* (no cast, no shim).
namespace oxc { namespace c {
	#include "types/test/test.h"
}}

//Bind the wrappers to the C lists (declared inside oxc::c), at global scope.
OXC_BIND_LIST(ListU32)
OXC_BIND_LIST(ListU64)

//Descending comparator for sortCustom, defined in C in test_types_container_list.c rather than here.
//A definition in this TU would return oxc::c::ECompareResult, since the C headers are included inside that
// namespace above, and the C sort that calls it expects the plain C enum.
//The two are the same type to the linker but not to -fsanitize=function, which reads that as a call through
// an incorrect function type; declaring it here and defining it in C keeps both sides honest.
extern "C" oxc::c::ECompareResult cmpU32Desc(const void *a, const void *b, void *context);

struct alignas(256) AlignedJob {

	oxc::c::AtomicI64 *ran;
	oxc::c::U8 padding[256 - sizeof(ran)];
	oxc::c::Bool operator()(oxc::c::U64) const {

		if((uintptr_t) this % alignof(AlignedJob))
			return false;

		oxc::c::AtomicI64_inc(ran);
		return true;
	}
};

extern "C" void Test_hpp(oxc::c::Test *t) {

	using namespace oxc;

	const c::Allocator &alloc = *t->alloc;
	c::Error *e_rr = &t->err;

	Test_setModule(t, "hpp");

	//========================= oxc::List<ListU32> =========================

	{
		List<c::ListU32> list(alloc);

		c::Bool ok = true;
		for (c::U32 i = 0; i < 16; ++i)
			ok &= list.pushBack(i * 3, e_rr);
		Test_assert(t, "List: pushBack", ok);
		Test_assert(t, "List: size", list.size() == 16);

		c::Bool values = true;
		for (c::U32 i = 0; i < 16; ++i)
			values &= list[i] == i * 3;
		Test_assert(t, "List: indexing", values);

		Test_assert(t, "List: pushFront", list.pushFront(999, e_rr) && list[0] == 999);
		Test_assert(t, "List: insert", list.insert(2, 777, e_rr) && list[2] == 777);

		Test_assert(t, "List: findFirst", list.findFirst(777) == 2);
		Test_assert(t, "List: findFirst missing", list.findFirst(0xDEAD) == (c::U64) -1);   //U64_MAX
		Test_assert(t, "List: contains", list.contains(999) && !list.contains(0xDEAD));

		Test_assert(t, "List: erase", list.erase(2, e_rr) && !list.contains(777));

		Test_assert(t, "List: pushBack duplicate", list.pushBack(999, e_rr));
		Test_assert(t, "List: eraseAll", list.eraseAll(999, e_rr) && !list.contains(999));

		c::U32 popped = 0;
		Test_assert(t, "List: popBack", list.popBack(popped, e_rr) && popped == 45);
		Test_assert(t, "List: popFront", list.popFront(popped, e_rr) && popped == 0);

		Test_assert(t, "List: reserve", list.reserve(128, e_rr));
		Test_assert(t, "List: resize", list.resize(4, e_rr) && list.size() == 4);
		Test_assert(t, "List: resizeUninitialized", list.resizeUninitialized(9, e_rr) && list.size() == 9);
		Test_assert(t, "List: resizeUninitialized shrink", list.resizeUninitialized(4, e_rr) && list.size() == 4);

		List<c::ListU32> raw(alloc);
		Test_assert(t, "List: createUninitialized", raw.createUninitialized(64, e_rr) && raw.size() == 64);
		Test_assert(t, "List: createUninitialized again", raw.createUninitialized(8, e_rr) && raw.size() == 8);
		list.clear();
		Test_assert(t, "List: clear", list.empty());

		//sortCustom (descending) + reverse + swap

		c::Bool ok2 = true;
		const c::U32 vals[5] = { 5, 1, 4, 2, 3 };
		for (int i = 0; i < 5; ++i)
			ok2 &= list.pushBack(vals[i], e_rr);
		Test_assert(t, "List: pushBack for sort", ok2);

		Test_assert(t, "List: sortCustom (descending)", list.sortCustom(cmpU32Desc));
		Test_assert(t, "List: sortCustom result", list[0] == 5 && list[4] == 1);
		Test_assert(t, "List: reverse", list.reverse() && list[0] == 1 && list[4] == 5);
		Test_assert(t, "List: swap", list.swap(0, 4, e_rr) && list[0] == 5 && list[4] == 1);

		//A C++ comparator, captures and all, with no C linkage anywhere in sight.
		//It ranks by a table that lives outside the elements, so the capture is the only thing that can
		// express the order: values 1..5 rank 30, 10, 50, 20, 40, which sorts them 2, 4, 1, 5, 3.

		const c::U32 rank[6] = { 0, 30, 10, 50, 20, 40 };

		Test_assert(t, "List: sortCustom (callable)", list.sortCustom(
			[&rank](const c::U32 &a, const c::U32 &b) {
				return rank[a] < rank[b]
					? c::ECompareResult_Lt
					: (rank[a] > rank[b] ? c::ECompareResult_Gt : c::ECompareResult_Eq);
			}
		));

		Test_assert(
			t, "List: sortCustom callable followed the capture",
			list[0] == 2 && list[1] == 4 && list[2] == 1 && list[3] == 5 && list[4] == 3
		);

		//range-for over begin()/end()

		c::U64 sum = 0;
		for (c::U32 v : list)
			sum += v;
		Test_assert(t, "List: range-for", sum == 15);

		//createRepeated + operator== / operator!=

		List<c::ListU32> rep(alloc), rep2(alloc);
		Test_assert(t, "List: createRepeated", rep.createRepeated(4, 7, e_rr));
		Test_assert(t, "List: createRepeated values", rep.size() == 4 && rep[0] == 7 && rep[3] == 7);
		Test_assert(t, "List: createRepeated 2", rep2.createRepeated(4, 7, e_rr));
		Test_assert(t, "List: operator==", rep == rep2);
		rep2[0] = 8;
		Test_assert(t, "List: operator!=", rep != rep2);
	}

	//========================= List eraseAllIndices with a const indices list =========================

	{
		using namespace oxc::c;

		List<ListU32> list(alloc);

		Bool ok = true;
		const U32 values[3] = { 10, 20, 30 };

		for (U32 i = 0; i < 3; ++i)
			ok &= list.pushBack(values[i], e_rr);
		Test_assert(t, "List: eraseAllIndices setup", ok && list.size() == 3);

		//Owned unsorted indices erase the listed elements and stay as the caller left them.

		List<ListU64> indices(alloc);
		const U64 owned[2] = { 2, 0 };

		ok = true;
		for (U32 i = 0; i < 2; ++i)
			ok &= indices.pushBack(owned[i], e_rr);
		Test_assert(t, "List: eraseAllIndices indices setup", ok && indices.size() == 2);

		const Bool erased = ListU32_eraseAllIndices(&list.handle(), &indices.handle(), e_rr);
		Test_assert(
			t, "List: eraseAllIndices owned indices unchanged",
			erased && indices.size() == 2 && indices[0] == 2 && indices[1] == 0
		);

		Test_assert(t, "List: eraseAllIndices owned result", list.size() == 1 && list[0] == 20);

		//Gaps of different sizes between unsorted indices

		List<ListU32> gaps(alloc);
		List<ListU64> gapIndices(alloc);
		const U64 gapValues[3] = { 4, 0, 1 };

		ok = true;
		for (U32 i = 0; i < 7; ++i)
			ok &= gaps.pushBack(i, e_rr);
		for (U32 i = 0; i < 3; ++i)
			ok &= gapIndices.pushBack(gapValues[i], e_rr);
		Test_assert(t, "List: eraseAllIndices gaps setup", ok);

		const Bool erasedGaps = ListU32_eraseAllIndices(&gaps.handle(), &gapIndices.handle(), e_rr);
		Test_assert(t, "List: eraseAllIndices gaps result",
			erasedGaps && gaps.size() == 4 && gaps[0] == 2 && gaps[1] == 3 && gaps[2] == 5 && gaps[3] == 6
		);

		//A const ref indices list erases too

		List<ListU32> refList(alloc);

		ok = true;
		for (U32 i = 0; i < 3; ++i)
			ok &= refList.pushBack(values[i], e_rr);
		Test_assert(t, "List: eraseAllIndices const setup list", ok && refList.size() == 3);

		const U64 refValues[2] = { 2, 0 };
		ListU64 ref = { { 0 } };

		Test_assert(t, "List: eraseAllIndices const setup", ListU64_createRefConst(refValues, 2, &ref, e_rr));

		const Bool erasedRef = ListU32_eraseAllIndices(&refList.handle(), &ref, e_rr);
		Test_assert(t, "List: eraseAllIndices const ref erases", erasedRef && refList.size() == 1 && refList[0] == 20);

		//Duplicate indices are refused on their own list, where every index is in bounds;
		//the list and the indices both stay as they were.

		List<ListU32> dupList(alloc);

		ok = true;
		for (U32 i = 0; i < 3; ++i)
			ok &= dupList.pushBack(values[i], e_rr);
		Test_assert(t, "List: eraseAllIndices duplicate setup", ok && dupList.size() == 3);

		List<ListU64> duplicates(alloc);
		const U64 dupValues[3] = { 2, 0, 2 };

		ok = true;
		for (U32 i = 0; i < 3; ++i)
			ok &= duplicates.pushBack(dupValues[i], e_rr);
		Test_assert(t, "List: eraseAllIndices duplicate indices setup", ok && duplicates.size() == 3);

		Error err = Error_none();
		const Bool refused = ListU32_eraseAllIndices(&dupList.handle(), &duplicates.handle(), &err);
		Test_assert(
			t, "List: eraseAllIndices duplicate refused",
			!refused && err.genericError == EGenericError_AlreadyDefined &&
			err.paramId == 0 && err.errorSubId == 0
		);

		Test_assert(
			t, "List: eraseAllIndices duplicate leaves inputs",
			dupList.size() == 3 && dupList[0] == 10 && dupList[1] == 20 && dupList[2] == 30 &&
			duplicates.size() == 3 && duplicates[0] == 2 && duplicates[1] == 0 && duplicates[2] == 2
		);

		//Out of range indices are refused during validation, before anything changes; the list stays as it was.

		List<ListU32> oobList(alloc);

		ok = true;
		for (U32 i = 0; i < 3; ++i)
			ok &= oobList.pushBack(values[i], e_rr);
		Test_assert(t, "List: eraseAllIndices out of bounds setup", ok && oobList.size() == 3);

		List<ListU64> outOfRange(alloc);
		const U64 oobValues[2] = { 0, 3 };

		ok = true;
		for (U32 i = 0; i < 2; ++i)
			ok &= outOfRange.pushBack(oobValues[i], e_rr);
		Test_assert(t, "List: eraseAllIndices out of bounds indices setup", ok && outOfRange.size() == 2);

		Error oobErr = Error_none();
		const Bool oobRefused = ListU32_eraseAllIndices(&oobList.handle(), &outOfRange.handle(), &oobErr);
		Test_assert(
			t, "List: eraseAllIndices out of bounds refused",
			!oobRefused && oobErr.genericError == EGenericError_OutOfBounds &&
			oobErr.paramId == 0 && oobErr.paramValue0 == 1 && oobErr.paramValue1 == 3 &&
			oobErr.errorSubId == 0
		);

		Test_assert(
			t, "List: eraseAllIndices out of bounds leaves list",
			oobList.size() == 3 && oobList[0] == 10 && oobList[1] == 20 && oobList[2] == 30
		);
	}

	//========================= oxc::JobQueue =========================

	//Multi threaded: N C++ callables each increment a shared atomic exactly once.

	{
		JobQueue queue;
		Test_assert(t, "JobQueue: init", queue.init(JOBQUEUE_TEST_THREADS, alloc));
		Test_assert(t, "JobQueue: threadCount", queue.threadCount() == JOBQUEUE_TEST_THREADS);

		c::AtomicI64 counter{};
		c::Bool pushed = true;
		for (int i = 0; i < 500; ++i)
			pushed &= queue.push([&counter](c::U64) { c::AtomicI64_inc(&counter); return true; });

		Test_assert(t, "JobQueue: push callables", pushed);
		Test_assert(t, "JobQueue: wait", queue.wait());
		Test_assert(t, "JobQueue: every callable ran once", c::AtomicI64_load(&counter) == 500);
		Test_assert(t, "JobQueue: success", queue.isSuccess());
	}

	//A failing callable marks the queue failed but the rest still run.

	{

		JobQueue queue;

		Test_assert(t, "JobQueue: init for callable storage", queue.init(1, alloc));

		c::AtomicI64 ran{};
		auto callable = [&ran](c::U64) { c::AtomicI64_inc(&ran); return true; };
		const auto constCallable = callable;
		AlignedJob aligned{ &ran, {} };

		Test_assert(t, "JobQueue: copy lvalue callable", queue.push(callable));
		Test_assert(t, "JobQueue: copy const callable", queue.push(constCallable));
		Test_assert(t, "JobQueue: over-aligned callable", queue.push(aligned));
		Test_assert(t, "JobQueue: move-only callable", queue.push([value = std::make_unique<int>(42)](c::U64) {
			return *value == 42;
		}));

		Test_assert(t, "JobQueue: callable storage wait", queue.wait());
		Test_assert(t, "JobQueue: copied callables ran", c::AtomicI64_load(&ran) == 3);
		Test_assert(t, "JobQueue: callable alignment", queue.isSuccess());
	}

	{
		JobQueue queue;
		Test_assert(t, "JobQueue: init for failure", queue.init(JOBQUEUE_TEST_THREADS, alloc));

		c::AtomicI64 ran{};
		c::Bool ok = true;
		for (int i = 0; i < 50; ++i)
			ok &= queue.push([&ran](c::U64) { c::AtomicI64_inc(&ran); return true; });
		ok &= queue.push([&ran](c::U64) { c::AtomicI64_inc(&ran); return false; });
		for (int i = 0; i < 50; ++i)
			ok &= queue.push([&ran](c::U64) { c::AtomicI64_inc(&ran); return true; });

		Test_assert(t, "JobQueue: pushed mixed", ok);
		Test_assert(t, "JobQueue: wait despite failure", queue.wait());
		Test_assert(t, "JobQueue: all 101 ran", c::AtomicI64_load(&ran) == 101);
		Test_assert(t, "JobQueue: isSuccess false", !queue.isSuccess());
	}

	//Fan-out: a callable pushes more callables; wait must drain the whole tree.

	{
		JobQueue queue;
		Test_assert(t, "JobQueue: init for fan-out", queue.init(JOBQUEUE_TEST_THREADS, alloc));

		c::AtomicI64 counter{};
		Test_assert(t, "JobQueue: push parent", queue.push([&counter, &queue](c::U64) {
			c::Bool ok = true;
			for (int i = 0; i < 200; ++i)
				ok &= queue.push([&counter](c::U64) { c::AtomicI64_inc(&counter); return true; });
			return (bool) ok;
		}));

		Test_assert(t, "JobQueue: fan-out wait", queue.wait());
		Test_assert(t, "JobQueue: fan-out children ran", c::AtomicI64_load(&counter) == 200);
		Test_assert(t, "JobQueue: fan-out success", queue.isSuccess());
	}

	//Discard path: push C++ callables, never wait; ~JobQueue must destroy their storage
	//(the suite's leak detector is the real check).

	{
		JobQueue queue;
		Test_assert(t, "JobQueue: init for discard", queue.init(1, alloc));
		for (int i = 0; i < 20; ++i)
			(void) queue.push([](c::U64) { return true; });
	}
	Test_assert(t, "JobQueue: discard path frees storage (see leak check)", true);
}
