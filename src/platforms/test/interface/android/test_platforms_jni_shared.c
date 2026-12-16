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

	#include "platforms/input_device.h"
	#include "platforms/keyboard.h"
	#include "types/container/string.h"
	#include <stddef.h>

	typedef struct TestJni {
		JavaVM vm;
		JNIEnv env;
		I32 lookup, attach;
		U32 attaches, detaches, clears;
		Bool throws, pending;
	} TestJni;

	static TestJni *Test_fromEnv(JNIEnv *env) {
		return (TestJni*) ((U8*) env - offsetof(TestJni, env));
	}

	static jint Test_getEnv(JavaVM *vm, void **out, jint version) {
		TestJni *self = (TestJni*) vm;
		*out = self->lookup == JNI_OK ? &self->env : NULL;
		return version == JNI_VERSION_1_6 ? self->lookup : JNI_EVERSION;
	}

	static jint Test_attach(JavaVM *vm, JNIEnv **out, void *args) {

		(void) args;
		TestJni *self = (TestJni*) vm;
		++self->attaches;
		*out = self->attach == JNI_OK ? &self->env : NULL;
		return self->attach;
	}

	static jint Test_detach(JavaVM *vm) {
		++((TestJni*) vm)->detaches;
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

	static void Test_toggle(JNIEnv *env, jobject obj, jmethodID method, ...) {
		(void) obj;
		(void) method;
		TestJni *self = Test_fromEnv(env);
		self->pending = self->throws;
	}

	static jboolean Test_call(JNIEnv *env, jobject obj, jmethodID method, ...) {
		Test_toggle(env, obj, method);
		return JNI_TRUE;
	}

	static jint Test_int(JNIEnv *env, jobject obj, jmethodID method, ...) {
		Test_toggle(env, obj, method);
		return 65;
	}

	static jfloat Test_float(JNIEnv *env, jobject obj, jmethodID method, ...) {
		Test_toggle(env, obj, method);
		return 90;
	}

	static jboolean Test_check(JNIEnv *env) {
		return Test_fromEnv(env)->pending;
	}

	static void Test_clear(JNIEnv *env) {
		TestJni *self = Test_fromEnv(env);
		self->pending = false;
		++self->clears;
	}

	static void Test_delete(JNIEnv *env, jobject obj) {
		(void) env;
		(void) obj;
	}

	I32 APlatform_getDeviceOrientation(void);
	I32 APlatform_getKeyUnicode(I32 keyCode, I32 metaState, I32 deviceId);
	F32 APlatform_getRefreshRate(void);

	Bool Test_jniPhysical(void) { return Platform_hasPhysicalKeyboard(); }
	Bool Test_jniToggle(void) { return Platform_setKeyboardVisibleForced(true, true); }
	Bool Test_jniOrientation(void) { return APlatform_getDeviceOrientation() == -1; }
	Bool Test_jniUnicode(void) { return !APlatform_getKeyUnicode(1, 0, 0); }
	Bool Test_jniRefresh(void) { return APlatform_getRefreshRate() == 0; }

	Bool Test_jniRemap(void) {
		Keyboard keyboard = (Keyboard) { 0 };
		CharString label = CharString_createNull();
		Error err = Error_none();

		const Bool result = Keyboard_remap(&keyboard, EKey_A, Platform_instance->alloc, &label, &err);
		const Bool refused = !result && err.genericError == EGenericError_InvalidState &&
			!err.paramId && !err.errorSubId && !label.ptr;

		CharString_free(&label, Platform_instance->alloc);
		return refused;
	}

	Bool Test_platformsJniQuery(
		Bool (*query)(void), I32 lookup, I32 attach, Bool throws, U32 *attaches, U32 *detaches, U32 *clears
	) {

		static const struct JNIInvokeInterface vmOps = {
			.GetEnv = Test_getEnv,
			.AttachCurrentThread = Test_attach,
			.DetachCurrentThread = Test_detach
		};

		static const struct JNINativeInterface envOps = {
			.GetObjectClass = Test_getClass,
			.GetMethodID = Test_method,
			.CallBooleanMethod = Test_call,
			.CallVoidMethod = Test_toggle,
			.CallIntMethod = Test_int,
			.CallFloatMethod = Test_float,
			.ExceptionCheck = Test_check,
			.ExceptionClear = Test_clear,
			.DeleteLocalRef = Test_delete
		};

		TestJni state = { .vm = &vmOps, .env = &envOps, .lookup = lookup, .attach = attach, .throws = throws };
		ANativeActivity activity = { .vm = &state.vm, .clazz = &state };
		struct android_app app = { .activity = &activity };
		void *savedData = Platform_instance->data;

		Platform_instance->data = &app;
		const Bool result = query();
		Platform_instance->data = savedData;

		*attaches = state.attaches;
		*detaches = state.detaches;
		*clears = state.clears;
		return result;
	}

#endif
