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

//types/base/test/test_types_base_log.c

#include "test_types_base_shared.h"
#include "types/base/log_write.h"
#include "types/base/buffer_base.h"
#include "types/base/thread.h"
#include "types/base/platform_types.h"

//Log is driven through a redirected stdout, which is also where it writes when a test runner has captured it.
//Android, web and iOS have no capture, so there the module has nothing to check.

#if _PLATFORM_TYPE == PLATFORM_WINDOWS || _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_OSX

	#define LOG_CAPTURE_SIZE 4096

	typedef struct LogCall {
		ELogLevel lvl;
		ELogOptions options;
		CharString msg;
		Bool format;
	} LogCall;

	static void Test_logRun(void *ctx) {

		const LogCall *call = (const LogCall*) ctx;

		if(call->format)
			Log_writeFormat(call->lvl, call->options, "%.*s", (int) CharString_length(call->msg), call->msg.ptr);

		else Log_write(call->lvl, call->options, call->msg);
	}

	static Bool Test_logCapture(Test *test, const C8 *section, LogCall *call, C8 *out, U64 *length) {
		return Test_assert(test, section, Test_captureStdout(Test_logRun, call, out, LOG_CAPTURE_SIZE, length));
	}

	static Bool Test_logIs(const C8 *out, U64 length, const C8 *expected) {
		return Buffer_eq(Buffer_createRefConst(out, length), CharString_bufferConst(CharString_createRefCStrConst(expected)));
	}

	//The text at the end of what was captured

	static Bool Test_logEndsWith(const C8 *out, U64 length, const C8 *suffix) {
		const U64 suffixLength = CharString_calcStrLen(suffix, U64_MAX);
		return length >= suffixLength && Test_logIs(out + length - suffixLength, suffixLength, suffix);
	}

	static U64 Test_logReadNumber(const C8 *out, U64 length, U64 *i) {

		U64 value = 0;

		while(*i < length && out[*i] >= '0' && out[*i] <= '9')
			value = value * 10 + (U64) (out[(*i)++] - '0');

		return value;
	}

	//The local time Time_format gives without a Z: 0000-00-00T00:00:00.000000000

	#define LOG_TIME_LENGTH 29

	static Bool Test_logIsTime(const C8 *time) {

		for(U64 i = 0; i < LOG_TIME_LENGTH; ++i) {

			const Bool separator = i == 4 || i == 7 || i == 10 || i == 13 || i == 16 || i == 19;
			const C8 expected = (i == 4 || i == 7) ? '-' : (i == 10 ? 'T' : (i == 19 ? '.' : ':'));

			if(separator ? time[i] != expected : (time[i] < '0' || time[i] > '9'))
				return false;
		}

		return true;
	}

	void Test_log(Test *test) {

		Test_setModule(test, "Log: write, format and flush");

		C8 out[LOG_CAPTURE_SIZE];
		U64 length = 0;

		const ELogOptions plain = ELogOptions_NoColor | ELogOptions_NewLine;
		const CharString hello = CharString_createRefCStrConst("hello");
		LogCall call = { ELogLevel_Debug, ELogOptions_NoColor, hello, false };

		//Without a newline nothing but a flush delivers the line to a file, so this is also what Log_flush is for

		if(Test_logCapture(test, "capture without newline", &call, out, &length))
			Test_assert(test, "text without newline", Test_logIs(out, length, "hello"));

		call.options = plain;

		if(Test_logCapture(test, "capture plain", &call, out, &length))
			Test_assert(test, "plain line is the text and a newline", Test_logIs(out, length, "hello\n"));

		call.msg = CharString_createNull();

		if(Test_logCapture(test, "capture null", &call, out, &length))
			Test_assert(test, "null message is empty", Test_logIs(out, length, "\n"));

		call.msg = hello;
		call.lvl = ELogLevel_Count;

		if(Test_logCapture(test, "capture bad level", &call, out, &length))
			Test_assert(test, "level out of range writes nothing", !length);

		//Head: [<thread>]: , [<time>]: and [<thread> <time>]:

		call.lvl = ELogLevel_Debug;
		call.options = plain | ELogOptions_Thread;

		if(Test_logCapture(test, "capture thread", &call, out, &length)) {

			U64 i = 1;
			const U64 id = Test_logReadNumber(out, length, &i);

			Test_assert(test, "thread head opens", out[0] == '[');
			Test_assert(test, "thread head names this thread", i > 1 && id == Thread_getId());
			Test_assert(test, "thread head closes", Test_logIs(out + i, length - i, "]: hello\n"));
		}

		call.options = plain | ELogOptions_Timestamp;

		if(Test_logCapture(test, "capture time", &call, out, &length)) {
			Test_assert(test, "time head is exact", length == 1 + LOG_TIME_LENGTH + 9 && out[0] == '[');
			Test_assert(test, "time head is a time", length > LOG_TIME_LENGTH && Test_logIsTime(out + 1));
			Test_assert(test, "time head closes", Test_logEndsWith(out, length, "]: hello\n"));
		}

		call.options = plain | ELogOptions_Default;

		if(Test_logCapture(test, "capture both", &call, out, &length)) {

			U64 i = 1;
			const U64 id = Test_logReadNumber(out, length, &i);

			Test_assert(test, "both head names this thread", out[0] == '[' && i > 1 && id == Thread_getId());
			Test_assert(test, "both head separates with a space", i < length && out[i] == ' ');
			Test_assert(test, "both head has a time", length > i + LOG_TIME_LENGTH && Test_logIsTime(out + i + 1));
			Test_assert(test, "both head closes", Test_logEndsWith(out, length, "]: hello\n"));
			Test_assert(test, "both head is exact", length == i + 1 + LOG_TIME_LENGTH + 9);
		}

		//Color is on a console and on POSIX, and a file redirected on Windows gets the text as it is

		call.lvl = ELogLevel_Warn;
		call.options = ELogOptions_NewLine;

		if(Test_logCapture(test, "capture color", &call, out, &length)) {

			#if _PLATFORM_TYPE == PLATFORM_WINDOWS
				Test_assert(test, "redirected output has no escapes", Test_logIs(out, length, "hello\n"));
			#else
				Test_assert(test, "warn is yellow", Test_logIs(out, length, "\x1b[1;33mhello\n\x1b[1;0m"));
			#endif
		}

		//Log_writeFormat cuts at 1 KiB

		C8 big[LOG_CAPTURE_SIZE];

		for(U64 i = 0; i < sizeof(big) - 1; ++i)
			big[i] = 'x';

		big[sizeof(big) - 1] = '\0';

		call = (LogCall) { ELogLevel_Debug, plain, CharString_createRefCStrConst(big), true };

		if(Test_logCapture(test, "capture long format", &call, out, &length)) {
			Test_assert(test, "long format is cut at 1 KiB", length == 1024);
			Test_assert(test, "long format keeps its start", out[0] == 'x' && out[1022] == 'x');
			Test_assert(test, "long format still ends the line", out[1023] == '\n');
		}

		//A message of 1 to 4 byte code points (a, a with a diaeresis, euro sign, grinning face) comes back byte for byte

		C8 multi[1000];
		const U8 pattern[10] = { 'a', 0xC3, 0xA4, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80 };

		for(U64 i = 0; i < sizeof(multi); ++i)
			multi[i] = (C8) pattern[i % sizeof(pattern)];

		call = (LogCall) {
			ELogLevel_Debug, ELogOptions_NoColor, CharString_createRefSizedConst(multi, sizeof(multi), false), false
		};

		if(Test_logCapture(test, "capture multi byte", &call, out, &length))
			Test_assert(
				test, "multi byte text is written as is",
				Buffer_eq(Buffer_createRefConst(out, length), Buffer_createRefConst(multi, sizeof(multi)))
			);
	}

#else

	void Test_log(Test *test) {
		Test_setModule(test, "Log: write, format and flush");
	}

#endif
