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

//platforms/test/interface/test_platforms_jni.cpp

#include <assert.h>
#include "types/base/platform_types.h"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#if _PLATFORM_TYPE == PLATFORM_ANDROID

	#include <jni.h>

	extern "C" {
		Bool Test_jniPhysical(void);
		Bool Test_jniToggle(void);
		Bool Test_jniRemap(void);
		Bool Test_jniOrientation(void);
		Bool Test_jniUnicode(void);
		Bool Test_jniRefresh(void);

		Bool Test_platformsJniQuery(
			Bool (*query)(void), I32 lookup, I32 attach, Bool throws, U32 *attaches, U32 *detaches, U32 *clears
		);
	}

#endif

extern "C" void Test_platformsJniEnv(Test *t) {

	Test_setModule(t, "Platform/JniEnv");

	#if _PLATFORM_TYPE == PLATFORM_ANDROID

		const struct {
			const C8 *name;
			Bool (*query)(void);
			jint lookup, attach;
			Bool throws, expected;
			U32 attaches, detaches, clears;
		} cases[] = {
			{ "alreadyAttached", Test_jniPhysical, JNI_OK, JNI_OK, false, true, 0, 0, 0 },
			{ "attachHere", Test_jniPhysical, JNI_EDETACHED, JNI_OK, false, true, 1, 1, 0 },
			{ "refused", Test_jniPhysical, JNI_EDETACHED, JNI_EINVAL, false, false, 1, 0, 0 },
			{ "version", Test_jniPhysical, JNI_EVERSION, JNI_OK, false, false, 0, 0, 0 },
			{ "exception", Test_jniPhysical, JNI_OK, JNI_OK, true, false, 0, 0, 1 },
			{ "exceptionAfterAttach", Test_jniPhysical, JNI_EDETACHED, JNI_OK, true, false, 1, 1, 1 },
			{ "toggleThrows", Test_jniToggle, JNI_EDETACHED, JNI_OK, true, false, 1, 1, 1 },
			{ "remapAttachRefused", Test_jniRemap, JNI_EDETACHED, JNI_EINVAL, false, true, 1, 0, 0 },
			{ "orientationThrows", Test_jniOrientation, JNI_OK, JNI_OK, true, true, 0, 0, 1 },
			{ "unicodeThrows", Test_jniUnicode, JNI_OK, JNI_OK, true, true, 0, 0, 1 },
			{ "refreshThrows", Test_jniRefresh, JNI_EDETACHED, JNI_OK, true, true, 1, 1, 1 }
		};

		for(const auto &row : cases) {

			U32 attaches = 0, detaches = 0, clears = 0;
			const Bool result = Test_platformsJniQuery(
				row.query, row.lookup, row.attach, row.throws, &attaches, &detaches, &clears
			);

			Test_assert(t, row.name,
				result == row.expected && attaches == row.attaches && detaches == row.detaches && clears == row.clears
			);
		}

	#else
		Test_print(t, "JNI acquisition rows need the Android JNI tables, skipping");
	#endif
}
