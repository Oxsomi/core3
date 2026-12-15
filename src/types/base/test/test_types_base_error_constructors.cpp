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

//types/base/test/test_types_base_error_constructors.cpp
//Tests the 18 Error constructors and Error_fillStackTrace: the genericError code and stored fields.

//error.hpp is the C++ wrapper for error.h; it goes first at global scope so the system
// headers it needs (stdbool/stdint/assert) land outside any namespace.
#include "types/base/error.hpp"

#include <errno.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

//The enum-order check lives in an anonymous namespace: internal linkage keeps the names from colliding
// with any other TU; the extern "C" entry below is the only exported symbol.
namespace {

using namespace oxc::c;

//EGenericError declaration order is the code: the struct crosses FFI and the printer indexes
// EGenericError_TO_STRING by value, so one static_assert per member pins codes 0 to 23.
static_assert((U32) EGenericError_None == 0, "EGenericError_None must be code 0");
static_assert((U32) EGenericError_OutOfMemory == 1, "EGenericError_OutOfMemory must be code 1");
static_assert((U32) EGenericError_OutOfBounds == 2, "EGenericError_OutOfBounds must be code 2");
static_assert((U32) EGenericError_NullPointer == 3, "EGenericError_NullPointer must be code 3");
static_assert((U32) EGenericError_Unauthorized == 4, "EGenericError_Unauthorized must be code 4");
static_assert((U32) EGenericError_NotFound == 5, "EGenericError_NotFound must be code 5");
static_assert((U32) EGenericError_DivideByZero == 6, "EGenericError_DivideByZero must be code 6");
static_assert((U32) EGenericError_Overflow == 7, "EGenericError_Overflow must be code 7");
static_assert((U32) EGenericError_Underflow == 8, "EGenericError_Underflow must be code 8");
static_assert((U32) EGenericError_NaN == 9, "EGenericError_NaN must be code 9");
static_assert((U32) EGenericError_InvalidEnum == 10, "EGenericError_InvalidEnum must be code 10");
static_assert((U32) EGenericError_InvalidParameter == 11, "EGenericError_InvalidParameter must be code 11");
static_assert((U32) EGenericError_InvalidOperation == 12, "EGenericError_InvalidOperation must be code 12");
static_assert((U32) EGenericError_InvalidCast == 13, "EGenericError_InvalidCast must be code 13");
static_assert((U32) EGenericError_InvalidState == 14, "EGenericError_InvalidState must be code 14");
static_assert((U32) EGenericError_RateLimit == 15, "EGenericError_RateLimit must be code 15");
static_assert((U32) EGenericError_LoopLimit == 16, "EGenericError_LoopLimit must be code 16");
static_assert((U32) EGenericError_AlreadyDefined == 17, "EGenericError_AlreadyDefined must be code 17");
static_assert((U32) EGenericError_UnsupportedOperation == 18, "EGenericError_UnsupportedOperation must be code 18");
static_assert((U32) EGenericError_TimedOut == 19, "EGenericError_TimedOut must be code 19");
static_assert((U32) EGenericError_ConstData == 20, "EGenericError_ConstData must be code 20");
static_assert((U32) EGenericError_PlatformError == 21, "EGenericError_PlatformError must be code 21");
static_assert((U32) EGenericError_Unimplemented == 22, "EGenericError_Unimplemented must be code 22");
static_assert((U32) EGenericError_Stderr == 23, "EGenericError_Stderr must be code 23");

} // namespace

extern "C" void Test_errorConstructors(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_setModule(test, "Error constructors");

	//Trace rows exist only when the full trace is on (_OXC3_ERROR_STACKTRACE > 1, Debug) and the platform
	// yields frames; when it does not (Windows ARM64 clang-cl Debug) they are skipped with one line.
#if _OXC3_ERROR_STACKTRACE > 1
	Error traceCalibration = Error_none();
	Error_fillStackTrace(&traceCalibration);
	const Bool tracesAvailable = traceCalibration.stackTrace[0] != NULL;

	if(!tracesAvailable)
		Test_print(test, "Error constructors: this platform captures no stack frames; skipping the stack-trace rows");
#endif

	//Every result below is truthy: genericError equals a non-None member, which is the truthiness the
	// harness itself tests against (Test_assert2 in src/types/base/test/shared/shared.c).
	{
		const C8 msgPlatform[]             = "Error_platformError()::subId platformError";
		const C8 msgUnauthorized[]         = "Error_unauthorized()::subId";
		const C8 msgNotFound[]             = "Error_notFound()::subId paramId";
		const C8 msgDivideByZero[]         = "Error_divideByZero()::subId a b";
		const C8 msgOverflow[]             = "Error_overflow()::paramId a b";
		const C8 msgUnderflow[]            = "Error_underflow()::paramId a b";
		const C8 msgInvalidEnum[]          = "Error_invalidEnum()::paramId value maxValue";
		const C8 msgInvalidParameter[]     = "Error_invalidParameter()::paramId subId";
		const C8 msgInvalidOperation[]     = "Error_invalidOperation()::subId";
		const C8 msgInvalidCast[]          = "Error_invalidCast()::subId typeId castTypeId";
		const C8 msgRateLimit[]            = "Error_rateLimit()::subId limit";
		const C8 msgLoopLimit[]            = "Error_loopLimit()::subId limit";
		const C8 msgAlreadyDefined[]       = "Error_alreadyDefined()::subId";
		const C8 msgUnimplemented[]        = "Error_unimplemented()::subId";
		const C8 msgUnsupportedOperation[] = "Error_unsupportedOperation()::subId";
		const C8 msgTimedOut[]             = "Error_timedOut()::subId limit";
		const C8 msgConstData[]            = "Error_constData()::paramId subId";
		const C8 msgStderr[]               = "Error_stderr()::subId errno";

	//One row per constructor: the name, the Error it builds and the fields it must store.
	struct ErrorRow {
		const C8 *name;
		Error e;
		EGenericError kind;
		U32 subId;
		U32 paramId;
		U64 value0;
		U64 value1;
		const C8 *str;
	};

	const int savedErrno = errno;
	errno = 42;
	const Error stderrSample = Error_stderr(118, msgStderr);
	errno = savedErrno;

	const ErrorRow rows[] = {
		{
			"Error_platformError", Error_platformError(101, 0xDEADBEEFCAFEBABEull, msgPlatform),
			EGenericError_PlatformError, 101, 0, 0xDEADBEEFCAFEBABEull, 0, msgPlatform
		},
		{
			"Error_unauthorized", Error_unauthorized(102, msgUnauthorized),
			EGenericError_Unauthorized, 102, 0, 0, 0, msgUnauthorized
		},
		{
			"Error_notFound", Error_notFound(103, 203, msgNotFound),
			EGenericError_NotFound, 103, 203, 0, 0, msgNotFound
		},
		{
			"Error_divideByZero", Error_divideByZero(104, 0x1111111111ull, 0x2222222222ull, msgDivideByZero),
			EGenericError_DivideByZero, 104, 0, 0x1111111111ull, 0x2222222222ull, msgDivideByZero
		},
		{
			"Error_overflow", Error_overflow(205, 0x3333333333ull, 0x4444444444ull, msgOverflow),
			EGenericError_Overflow, 0, 205, 0x3333333333ull, 0x4444444444ull, msgOverflow
		},
		{
			"Error_underflow", Error_underflow(206, 0x5555555555ull, 0x6666666666ull, msgUnderflow),
			EGenericError_Underflow, 0, 206, 0x5555555555ull, 0x6666666666ull, msgUnderflow
		},
		{
			"Error_invalidEnum", Error_invalidEnum(207, 0x7777777777ull, 0x8888888888ull, msgInvalidEnum),
			EGenericError_InvalidEnum, 0, 207, 0x7777777777ull, 0x8888888888ull, msgInvalidEnum
		},
		{
			"Error_invalidParameter", Error_invalidParameter(208, 108, msgInvalidParameter),
			EGenericError_InvalidParameter, 108, 208, 0, 0, msgInvalidParameter
		},
		{
			"Error_invalidOperation", Error_invalidOperation(109, msgInvalidOperation),
			EGenericError_InvalidOperation, 109, 0, 0, 0, msgInvalidOperation
		},
		{
			"Error_invalidCast", Error_invalidCast(110, 310, 410, msgInvalidCast),
			EGenericError_InvalidCast, 110, 0, 310, 410, msgInvalidCast
		},
		{
			"Error_rateLimit", Error_rateLimit(111, 0x9999999999999999ull, msgRateLimit),
			EGenericError_RateLimit, 111, 0, 0x9999999999999999ull, 0, msgRateLimit
		},
		{
			"Error_loopLimit", Error_loopLimit(112, 0x1234567890ABCDEFull, msgLoopLimit),
			EGenericError_LoopLimit, 112, 0, 0x1234567890ABCDEFull, 0, msgLoopLimit
		},
		{
			"Error_alreadyDefined", Error_alreadyDefined(113, msgAlreadyDefined),
			EGenericError_AlreadyDefined, 113, 0, 0, 0, msgAlreadyDefined
		},
		{
			"Error_unimplemented", Error_unimplemented(114, msgUnimplemented),
			EGenericError_Unimplemented, 114, 0, 0, 0, msgUnimplemented
		},
		{
			"Error_unsupportedOperation", Error_unsupportedOperation(115, msgUnsupportedOperation),
			EGenericError_UnsupportedOperation, 115, 0, 0, 0, msgUnsupportedOperation
		},
		{
			"Error_timedOut", Error_timedOut(116, 0xFEDCBA9876543210ull, msgTimedOut),
			EGenericError_TimedOut, 116, 0, 0xFEDCBA9876543210ull, 0, msgTimedOut
		},
		{
			"Error_constData", Error_constData(217, 117, msgConstData),
			EGenericError_ConstData, 117, 217, 0, 0, msgConstData
		},
		{
			"Error_stderr", stderrSample,
			EGenericError_Stderr, 118, 0, 42, 0, msgStderr
		}
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
		const ErrorRow &row = rows[i];
		const C8 *want = row.str;
		Test_assert(test, row.name, row.e.genericError == row.kind && row.e.errorSubId == row.subId &&
			row.e.paramId == row.paramId && row.e.paramValue0 == row.value0 && row.e.paramValue1 == row.value1 &&
			(row.e.errorStr == want)
		);
	}
	}

#if _OXC3_ERROR_STACKTRACE > 1
	if(tracesAvailable) {
		//Every constructor fills the trace through Error_fillStackTrace, so each must yield a frame once
		// calibration proved the platform does; one assert covers the table.
		Bool allFilled = true;
		allFilled = allFilled && Error_platformError(101, 0xDEADBEEFCAFEBABEull, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_unauthorized(102, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_notFound(103, 203, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_divideByZero(104, 1, 2, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_overflow(205, 3, 4, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_underflow(206, 5, 6, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_invalidEnum(207, 7, 8, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_invalidParameter(208, 108, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_invalidOperation(109, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_invalidCast(110, 310, 410, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_rateLimit(111, 999, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_loopLimit(112, 999, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_alreadyDefined(113, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_unimplemented(114, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_unsupportedOperation(115, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_timedOut(116, 999, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_constData(217, 117, NULL).stackTrace[0] != NULL;
		allFilled = allFilled && Error_stderr(118, NULL).stackTrace[0] != NULL;
		Test_assert(test, "Error constructors::stackTrace", allFilled);
	}
#endif

	Test_setModule(test, "Error_none");

	//Error_none() is the falsy value: genericError == EGenericError_None, what the harness tests
	// truthiness against (Test_assert2); every constructor row above is a non-None member.
	{
		Error e = Error_none();
		Test_assert(test, "Error_none::falsy", e.genericError == EGenericError_None && e.errorSubId == 0 && e.paramId == 0 &&
			e.paramValue0 == 0 && e.paramValue1 == 0 && e.stackTrace[0] == NULL &&
			(e.errorStr == NULL)
		);
	}

	Test_setModule(test, "Error constructors::NULL errorStr");

	//NULL is accepted for errorStr: the struct stores the pointer as passed, no copy and no check.
	//One row covers all constructors: Error_base stores the argument the same way in every one of them.
	Test_assert(test, "Error_platformError::nullStr", Error_platformError(101, 7, NULL).errorStr == NULL);

	Test_setModule(test, "Error_stderr::errno");

	{
		const C8 msgErrno[] = "Error_stderr()::errno";
		Error e;

		//paramValue0 stores (U64) (U32) errno. The -1 row is the bite row: (U32) -1 must stay 32 bits
		// wide in the U64; a sign-extending cast would store 0xFFFFFFFFFFFFFFFF instead.
		errno = 0x7FFFFFFF;
		e = Error_stderr(119, msgErrno);
		Test_assert(test, "Error_stderr::errno max", e.paramValue0 == 0x7FFFFFFF && e.errorSubId == 119);

		errno = -1;
		e = Error_stderr(119, msgErrno);
		Test_assert(test, "Error_stderr::errno -1", e.paramValue0 == 0xFFFFFFFFull);
	}
}
