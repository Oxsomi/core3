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

//platforms/test/interface/android/test_platforms_jni_shared.c
//In C because JNI callbacks from C take different types for JavaVM and JNIEnv than C++ uses.

#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_ANDROID

	#include "platforms/platform.h"
	#include <android_native_app_glue.h>

	typedef struct TestJniEnv {
		JNIEnv env;
		Bool throws;
		U32 *clears;
	} TestJniEnv;

	typedef struct TestJniVm {
		JavaVM vm;
		JNIEnv *env;
		I32 lookup, attach;
		U32 *attaches, *detaches;
	} TestJniVm;

	static jint Test_getEnv(JavaVM *vm, void **out, jint version) {
		TestJniVm *self = (TestJniVm*) vm;
		*out = self->lookup == JNI_OK ? self->env : NULL;
		return version == JNI_VERSION_1_6 ? self->lookup : JNI_EVERSION;
	}

	static jint Test_attach(JavaVM *vm, JNIEnv **out, void *args) {

		(void) args;
		TestJniVm *self = (TestJniVm*) vm;
		++*self->attaches;
		*out = self->attach == JNI_OK ? self->env : NULL;
		return self->attach;
	}

	static jint Test_detach(JavaVM *vm) {
		++*((TestJniVm*) vm)->detaches;
		return JNI_OK;
	}

	static jclass Test_getClass(JNIEnv *env, jobject obj) {
		(void) env;
		return obj;
	}

	static jmethodID Test_method(JNIEnv *env, jclass cls, const char *name, const char *sig) {
		(void) cls;
		(void) name;
		(void) sig;
		return (jmethodID) env;
	}

	static jboolean Test_call(JNIEnv *env, jobject obj, jmethodID method, ...) {
		(void) env;
		(void) obj;
		(void) method;
		return JNI_TRUE;
	}

	static jboolean Test_check(JNIEnv *env) {
		return ((TestJniEnv*) env)->throws;
	}

	static void Test_clear(JNIEnv *env) {
		TestJniEnv *self = (TestJniEnv*) env;
		self->throws = false;
		++*self->clears;
	}

	static void Test_delete(JNIEnv *env, jobject obj) {
		(void) env;
		(void) obj;
	}

	Bool Test_platformsJniKeyboard(I32 lookup, I32 attach, Bool throws, U32 *attaches, U32 *detaches, U32 *clears) {

		static const struct JNIInvokeInterface vmOps = {
			.GetEnv = Test_getEnv,
			.AttachCurrentThread = Test_attach,
			.DetachCurrentThread = Test_detach
		};

		static const struct JNINativeInterface envOps = {
			.GetObjectClass = Test_getClass,
			.GetMethodID = Test_method,
			.CallBooleanMethod = Test_call,
			.ExceptionCheck = Test_check,
			.ExceptionClear = Test_clear,
			.DeleteLocalRef = Test_delete
		};

		TestJniEnv env = { &envOps, throws, clears };
		TestJniVm vm = { &vmOps, &env.env, lookup, attach, attaches, detaches };
		ANativeActivity activity = { .vm = &vm.vm, .clazz = &vm };
		struct android_app app = { .activity = &activity };
		void *savedData = Platform_instance->data;

		Platform_instance->data = &app;
		const Bool result = Platform_hasPhysicalKeyboard();
		Platform_instance->data = savedData;
		return result;
	}

#endif
