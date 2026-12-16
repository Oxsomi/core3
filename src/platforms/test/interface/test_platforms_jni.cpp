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
//
//The Android JNI environment acquisition rules in aplatform.c, exercised with test owned call results.
//The five rows cover an already attached thread, a newly attached thread, a rejected attachment, an
// unavailable version and a Java call reporting an exception; a detach is required only when this
// operation attached. No real JVM or activity is touched and the public API is unchanged.
//
//jni.h and android_native_app_glue.h come from the NDK, which the android build puts on the include
// path for this target (src/platforms/CMakeLists.txt). Every other configuration compiles this TU to an
// empty translation unit, so the rows only run where a JVM exists; Android CI runs them.

#include <assert.h>

#include "platforms/platform.h"
#include "types/base/error.h"

#if _PLATFORM_TYPE == PLATFORM_ANDROID

	#include <jni.h>
	#include <android_native_app_glue.h>

	//Test owned JNI call results. Every stub reads one of these and records what it was called with, so a row
	// can state the outcome JNI would return and assert what the platform layer did about it.

	static struct TestFakeJNI {

		jint getEnvResult;
		jint attachResult;
		jint detachResult;
		jboolean exceptionCheckResult;
		jboolean callBooleanResult;
		jclass activityClass;
		jmethodID methodId;
		U32 getEnvCalls;
		U32 attachCalls;
		U32 detachCalls;
		U32 clearCalls;
		U32 deleteLocalRefCalls;

	} Test_fake;

	static struct JNINativeInterface_ Test_fakeEnvTable;
	static struct JNIInvokeInterface_ Test_fakeVmTable;
	static JavaVM Test_fakeVm = &Test_fakeVmTable;
	static JNIEnv Test_fakeEnv = &Test_fakeEnvTable;

	static struct android_app Test_fakeApp;
	static ANativeActivity Test_fakeActivity;

	static void Test_installFakeApp() {

		Test_fakeApp.activity = &Test_fakeActivity;
		Test_fakeActivity.vm = &Test_fakeVm;
		Test_fakeActivity.env = &Test_fakeEnv;
		Test_fakeActivity.clazz = (jclass) (uintptr_t) 0x1;
		Platform_instance->data = &Test_fakeApp;
	}

	//The env stubs answer from the recorded results; the ones production calls for a keyboard query are filled.

	static jclass Test_fakeGetObjectClass(JNIEnv *env, jobject obj) {
		(void) env; (void) obj;
		return Test_fake.activityClass;
	}

	static jmethodID Test_fakeGetMethodID(JNIEnv *env, jclass cls, const char *name, const char *sig) {
		(void) env; (void) cls; (void) name; (void) sig;
		return Test_fake.methodId;
	}

	static jboolean Test_fakeCallBooleanMethod(JNIEnv *env, jobject obj, jmethodID methodId, ...) {
		(void) env; (void) obj; (void) methodId;
		return Test_fake.callBooleanResult;
	}

	static jboolean Test_fakeExceptionCheck(JNIEnv *env) {
		(void) env;
		return Test_fake.exceptionCheckResult;
	}

	static void Test_fakeExceptionClear(JNIEnv *env) {
		(void) env;
		Test_fake.clearCalls++;
	}

	static void Test_fakeDeleteLocalRef(JNIEnv *env, jobject obj) {
		(void) env; (void) obj;
		Test_fake.deleteLocalRefCalls++;
	}

	//The vm stubs drive acquisition: GetEnv reports the thread state, AttachCurrentThread only hands out an
	// env when it succeeds, DetachCurrentThread is counted so a row can require no detach unless it attached.

	static jint Test_fakeGetEnv(JavaVM *vm, void **env, jint version) {

		(void) vm; (void) version;
		Test_fake.getEnvCalls++;
		if(Test_fake.getEnvResult != JNI_OK)
			return Test_fake.getEnvResult;
		*env = (void*) &Test_fakeEnvTable;
		return JNI_OK;
	}

	static jint Test_fakeAttachCurrentThread(JavaVM *vm, void **env, void *reserved) {

		(void) vm; (void) reserved;
		Test_fake.attachCalls++;
		if(Test_fake.attachResult != JNI_OK)
			return Test_fake.attachResult;
		*env = (void*) &Test_fakeEnvTable;
		return JNI_OK;
	}

	static jint Test_fakeDetachCurrentThread(JavaVM *vm) {
		(void) vm;
		Test_fake.detachCalls++;
		return Test_fake.detachResult;
	}

	//Reset gives every row a known state: the recorded results are cleared and both tables are wired to the
	// stubs above.

	static void Test_resetFakeJNI() {

		Test_fake = TestFakeJNI{};
		Test_fake.callBooleanResult = JNI_TRUE;
		Test_fake.activityClass = (jclass) (uintptr_t) 0x1;
		Test_fake.methodId = (jmethodID) (uintptr_t) 0x1;

		Test_fakeEnvTable.GetObjectClass = Test_fakeGetObjectClass;
		Test_fakeEnvTable.GetMethodID = Test_fakeGetMethodID;
		Test_fakeEnvTable.CallBooleanMethod = Test_fakeCallBooleanMethod;
		Test_fakeEnvTable.ExceptionCheck = Test_fakeExceptionCheck;
		Test_fakeEnvTable.ExceptionClear = Test_fakeExceptionClear;
		Test_fakeEnvTable.DeleteLocalRef = Test_fakeDeleteLocalRef;

		Test_fakeVmTable.GetEnv = Test_fakeGetEnv;
		Test_fakeVmTable.AttachCurrentThread = Test_fakeAttachCurrentThread;
		Test_fakeVmTable.DetachCurrentThread = Test_fakeDetachCurrentThread;
	}

	//The private acquisition rules under test, declared here rather than in a public header.

	extern "C" Bool APlatform_acquireEnv(JavaVM *vm, JNIEnv **env, Bool *attached, Error *e_rr);
	extern "C" void APlatform_releaseEnv(JavaVM *vm, Bool attached);

#endif

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_platformsJniEnv(Test *t) {

	Test_setModule(t, "Platform/JniEnv");

#if _PLATFORM_TYPE == PLATFORM_ANDROID

	//Row 1: an already attached thread keeps its env; acquire succeeds and records no ownership, so release
	// must not detach a thread this operation did not attach.

	{
		JNIEnv *env = &Test_fakeEnv;
		Bool attached = false;
		Error err = Error_none();
		Test_resetFakeJNI();
		Test_fake.getEnvResult = JNI_OK;
		Bool acquired = APlatform_acquireEnv(&Test_fakeVm, &env, &attached, &err);
		Test_assert(t, "Attached thread acquire succeeds", acquired);
		Test_assert(t, "Attached thread records no ownership", !attached);
		Test_assert(t, "Attached thread is not attached a second time", Test_fake.attachCalls == 0);
		APlatform_releaseEnv(&Test_fakeVm, attached);
		Test_assert(t, "Release leaves a thread it did not attach alone", Test_fake.detachCalls == 0);
	}

	//Row 2: a detached thread is attached by acquire, which records ownership, and release detaches it again.

	{
		JNIEnv *env = &Test_fakeEnv;
		Bool attached = false;
		Error err = Error_none();
		Test_resetFakeJNI();
		Test_fake.getEnvResult = JNI_EDETACHED;
		Bool acquired = APlatform_acquireEnv(&Test_fakeVm, &env, &attached, &err);
		Test_assert(t, "Detached thread acquire succeeds", acquired);
		Test_assert(t, "Newly attached thread records ownership", attached);
		Test_assert(t, "Detached thread is attached exactly once", Test_fake.attachCalls == 1);
		APlatform_releaseEnv(&Test_fakeVm, attached);
		Test_assert(t, "Release detaches the thread this operation attached", Test_fake.detachCalls == 1);
	}

	//Row 3: a refused attachment is attempted but not owned, so release must not detach and the refusal is
	// recorded as an error for the caller's existing failure path.

	{
		JNIEnv *env = &Test_fakeEnv;
		Bool attached = true;
		Error err = Error_none();
		Test_resetFakeJNI();
		Test_fake.getEnvResult = JNI_EDETACHED;
		Test_fake.attachResult = JNI_EINVAL;
		Bool acquired = APlatform_acquireEnv(&Test_fakeVm, &env, &attached, &err);
		Test_assert(t, "Refused attachment fails acquire", !acquired);
		Test_assert(t, "Refused attachment records no ownership", !attached);
		Test_assert(t, "Refused attachment is attempted once", Test_fake.attachCalls == 1);
		Test_assert(t, "Refused attachment is recorded as an error", err.genericError == EGenericError_InvalidState);
		APlatform_releaseEnv(&Test_fakeVm, attached);
		Test_assert(t, "Refused attachment is never detached", Test_fake.detachCalls == 0);
	}

	//Row 4: an unavailable version is refused as itself, not treated as a detached thread, so acquire never
	// reaches the attach step. This is the distinction the shared rules must keep.

	{
		JNIEnv *env = &Test_fakeEnv;
		Bool attached = false;
		Error err = Error_none();
		Test_resetFakeJNI();
		Test_fake.getEnvResult = JNI_EVERSION;
		Bool acquired = APlatform_acquireEnv(&Test_fakeVm, &env, &attached, &err);
		Test_assert(t, "Unavailable version fails acquire", !acquired);
		Test_assert(t, "Unavailable version records no ownership", !attached);
		Test_assert(t, "Unavailable version is not treated as detached", Test_fake.attachCalls == 0);
		Test_assert(t, "Unavailable version is recorded as an error", err.genericError == EGenericError_InvalidState);
		APlatform_releaseEnv(&Test_fakeVm, attached);
		Test_assert(t, "Unavailable version is never detached", Test_fake.detachCalls == 0);
	}

	//Row 5: a Java call that reports an exception leaves the answer unknown, so the keyboard query falls back
	// to none and clears the exception; the attached thread is still not detached by the query.

	{
		void *savedData = Platform_instance->data;
		Test_resetFakeJNI();
		Test_fake.getEnvResult = JNI_OK;
		Test_fake.exceptionCheckResult = JNI_TRUE;
		Test_installFakeApp();
		Bool hasKeyboard = Platform_hasPhysicalKeyboard();
		Test_assert(t, "Java exception in the keyboard query falls back to none", !hasKeyboard);
		Test_assert(t, "The reported exception is cleared", Test_fake.clearCalls == 1);
		Test_assert(t, "A query on the attached thread is not detached", Test_fake.detachCalls == 0);
		Platform_instance->data = savedData;
	}

#else

	Test_print(t, "JNI acquisition rows need the Android JNI tables; skipping");

#endif
}
