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

//types/test/test.h

#pragma once
#include "types/base/error.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;

typedef struct Test {
	U64 tests, succeeded;
	U64 totalTests, totalSucceeded;
	const Allocator *alloc;
	const C8 *currentModule;
	Error err;
} Test;

Bool Test_assert2(Test *test, const C8 *section, Bool value, const C8 *file, U64 line, const C8 *source);

#define Test_assert(test, section, ...) Test_assert2(test, section, (__VA_ARGS__), __FILE__, __LINE__, #__VA_ARGS__)

void Test_print(Test *test, const C8 *str);

//For suite entries whose Platform_create fails, which used to exit 1 before the suite printed anything at all.
//On a device that shows up as an instant FAIL with zero context.
//So name the reason on stdout first, which needs no platform to work.
void Test_printPlatformCreateFail(const Error *e);

void Test_setModule(Test *test, const C8 *moduleName);

//Whether reading, or writing, the byte at ptr takes an access fault, caught here instead of ending the suite.
//A write stores the byte's own value. Web has no protected memory, so nothing faults there.
Bool Test_readFaults(const void *ptr);
Bool Test_writeFaults(void *ptr);

//Runs fn(ctx, page) with page inaccessible and captures the stack from the fault's context, as the crash report does.
//False when nothing faulted.

typedef void (*TestFaultFunc)(void *ctx, volatile U8 *page);
Bool Test_captureFault(TestFaultFunc fn, void *ctx, StackTrace stack);

//The floats from a to b, -0 and +0 counting as one. Two NaNs are 0 apart, a NaN and a number the largest U32.
//A result a compiler may fuse a multiply and an add in is held to a count of these rather than to its bits.

static inline U32 Test_ulps(F32 a, F32 b) {

	if(a != a || b != b)
		return a != a && b != b ? 0 : UINT32_MAX;

	const union { F32 f; U32 u; } ua = { a }, ub = { b };
	const I64 ka = ua.u >> 31 ? -(I64) (ua.u & 0x7FFFFFFF) : (I64) ua.u;
	const I64 kb = ub.u >> 31 ? -(I64) (ub.u & 0x7FFFFFFF) : (I64) ub.u;

	return (U32) (ka < kb ? kb - ka : ka - kb);
}

int Test_end(Test *test);

//Runs fn with stdout pointed at a temp file, then copies what it wrote (cut to outSize) into out and its size into length.
//False where the platform can't (android, web, iOS) or the file can't be had, leaving out and length alone.

typedef void (*TestCaptureFunc)(void *ctx);
Bool Test_captureStdout(TestCaptureFunc fn, void *ctx, C8 *out, U64 outSize, U64 *length);

//Every suite is its own executable on desktop. Android has no exec, so the whole set runs as one .so inside an
// APK, and the web build bundles the same way rather than shipping a wasm module per suite.
//Under _OXC3_TEST_BUNDLED each "main" becomes a named int (*)(void*) that the bundle's own entry point calls in
// turn; otherwise it's the entry point it has always been.
//OXC3_TEST_MAIN is for suites that only need an allocator,
//OXC3_TEST_ENTRY for the ones that bring up a Platform and therefore need the entry argument android_native_app_glue hands us.

#ifdef _OXC3_TEST_BUNDLED

	//A MAIN suite is written without the entry argument, so it gets a trampoline that forwards it under the same
	// name the ENTRY suites use.
	//It has to reach the body rather than be discarded: every suite here brackets itself with Platform_create and
	// Platform_cleanup, so one running after another has no platform left, and on android Platform_getData() is the
	// entry argument - it's the only way back to the android_app.
	//Marked unused because most suites never look at it, and the bundle builds with -Wextra -Werror.
	//Every target that defines _OXC3_TEST_BUNDLED is clang or gcc, which is what makes the attribute safe.

	//Each bundle's suite table is C and holds these as plain int (*)(void*), so the
	//definition has to keep C linkage even when the suite itself is a C++ translation unit: the macro expands
	//at global scope in the suite's own file, outside the extern "C" this header wraps its declarations in,
	//so a .cpp would otherwise define a mangled symbol the table can never resolve.

	#ifdef __cplusplus
		#define OXC3_TEST_LINKAGE extern "C"
	#else
		#define OXC3_TEST_LINKAGE
	#endif

	#define OXC3_TEST_MAIN(name)                                                                      \
		static int OxC3_testBody_##name(void *state);                                                 \
		OXC3_TEST_LINKAGE int OxC3_test_##name(void *state) { return OxC3_testBody_##name(state); }   \
		static int OxC3_testBody_##name(void *state __attribute__((unused)))

	#define OXC3_TEST_ENTRY(name) OXC3_TEST_LINKAGE int OxC3_test_##name(void *state)

#else
	#define OXC3_TEST_MAIN(name) int main()
	#define OXC3_TEST_ENTRY(name) Platform_defineEntrypoint()
#endif

#ifdef __cplusplus
	}
#endif
