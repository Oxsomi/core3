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

//System header at global scope: never let one land inside a namespace.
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

		Error e = Error_platformError(101, 0xDEADBEEFCAFEBABEull, msgPlatform);
		Test_assert(test, "Error_platformError::code", e.genericError == EGenericError_PlatformError);
		Test_assert(test, "Error_platformError::fields", e.errorSubId == 101 && e.paramId == 0);
		Test_assert(test, "Error_platformError::fields", e.paramValue0 == 0xDEADBEEFCAFEBABEull && e.paramValue1 == 0);
		Test_assert(test, "Error_platformError::fields", e.errorStr == msgPlatform);
		e = Error_unauthorized(102, msgUnauthorized);
		Test_assert(test, "Error_unauthorized::code", e.genericError == EGenericError_Unauthorized);
		Test_assert(test, "Error_unauthorized::fields", e.errorSubId == 102 && e.paramId == 0);
		Test_assert(test, "Error_unauthorized::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_unauthorized::fields", e.errorStr == msgUnauthorized);
		e = Error_notFound(103, 203, msgNotFound);
		Test_assert(test, "Error_notFound::code", e.genericError == EGenericError_NotFound);
		Test_assert(test, "Error_notFound::fields", e.errorSubId == 103 && e.paramId == 203);
		Test_assert(test, "Error_notFound::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_notFound::fields", e.errorStr == msgNotFound);
		e = Error_divideByZero(104, 0x1111111111ull, 0x2222222222ull, msgDivideByZero);
		Test_assert(test, "Error_divideByZero::code", e.genericError == EGenericError_DivideByZero);
		Test_assert(test, "Error_divideByZero::fields", e.errorSubId == 104 && e.paramId == 0);
		Test_assert(test, "Error_divideByZero::fields", e.paramValue0 == 0x1111111111ull && e.paramValue1 == 0x2222222222ull);
		Test_assert(test, "Error_divideByZero::fields", e.errorStr == msgDivideByZero);
		e = Error_overflow(205, 0x3333333333ull, 0x4444444444ull, msgOverflow);
		Test_assert(test, "Error_overflow::code", e.genericError == EGenericError_Overflow);
		Test_assert(test, "Error_overflow::fields", e.errorSubId == 0 && e.paramId == 205);
		Test_assert(test, "Error_overflow::fields", e.paramValue0 == 0x3333333333ull && e.paramValue1 == 0x4444444444ull);
		Test_assert(test, "Error_overflow::fields", e.errorStr == msgOverflow);
		e = Error_underflow(206, 0x5555555555ull, 0x6666666666ull, msgUnderflow);
		Test_assert(test, "Error_underflow::code", e.genericError == EGenericError_Underflow);
		Test_assert(test, "Error_underflow::fields", e.errorSubId == 0 && e.paramId == 206);
		Test_assert(test, "Error_underflow::fields", e.paramValue0 == 0x5555555555ull && e.paramValue1 == 0x6666666666ull);
		Test_assert(test, "Error_underflow::fields", e.errorStr == msgUnderflow);
		e = Error_invalidEnum(207, 0x7777777777ull, 0x8888888888ull, msgInvalidEnum);
		Test_assert(test, "Error_invalidEnum::code", e.genericError == EGenericError_InvalidEnum);
		Test_assert(test, "Error_invalidEnum::fields", e.errorSubId == 0 && e.paramId == 207);
		Test_assert(test, "Error_invalidEnum::fields", e.paramValue0 == 0x7777777777ull && e.paramValue1 == 0x8888888888ull);
		Test_assert(test, "Error_invalidEnum::fields", e.errorStr == msgInvalidEnum);
		e = Error_invalidParameter(208, 108, msgInvalidParameter);
		Test_assert(test, "Error_invalidParameter::code", e.genericError == EGenericError_InvalidParameter);
		Test_assert(test, "Error_invalidParameter::fields", e.errorSubId == 108 && e.paramId == 208);
		Test_assert(test, "Error_invalidParameter::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_invalidParameter::fields", e.errorStr == msgInvalidParameter);
		e = Error_invalidOperation(109, msgInvalidOperation);
		Test_assert(test, "Error_invalidOperation::code", e.genericError == EGenericError_InvalidOperation);
		Test_assert(test, "Error_invalidOperation::fields", e.errorSubId == 109 && e.paramId == 0);
		Test_assert(test, "Error_invalidOperation::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_invalidOperation::fields", e.errorStr == msgInvalidOperation);
		e = Error_invalidCast(110, 310, 410, msgInvalidCast);
		Test_assert(test, "Error_invalidCast::code", e.genericError == EGenericError_InvalidCast);
		Test_assert(test, "Error_invalidCast::fields", e.errorSubId == 110 && e.paramId == 0);
		Test_assert(test, "Error_invalidCast::fields", e.paramValue0 == 310 && e.paramValue1 == 410);
		Test_assert(test, "Error_invalidCast::fields", e.errorStr == msgInvalidCast);
		e = Error_rateLimit(111, 0x9999999999999999ull, msgRateLimit);
		Test_assert(test, "Error_rateLimit::code", e.genericError == EGenericError_RateLimit);
		Test_assert(test, "Error_rateLimit::fields", e.errorSubId == 111 && e.paramId == 0);
		Test_assert(test, "Error_rateLimit::fields", e.paramValue0 == 0x9999999999999999ull && e.paramValue1 == 0);
		Test_assert(test, "Error_rateLimit::fields", e.errorStr == msgRateLimit);
		e = Error_loopLimit(112, 0x1234567890ABCDEFull, msgLoopLimit);
		Test_assert(test, "Error_loopLimit::code", e.genericError == EGenericError_LoopLimit);
		Test_assert(test, "Error_loopLimit::fields", e.errorSubId == 112 && e.paramId == 0);
		Test_assert(test, "Error_loopLimit::fields", e.paramValue0 == 0x1234567890ABCDEFull && e.paramValue1 == 0);
		Test_assert(test, "Error_loopLimit::fields", e.errorStr == msgLoopLimit);
		e = Error_alreadyDefined(113, msgAlreadyDefined);
		Test_assert(test, "Error_alreadyDefined::code", e.genericError == EGenericError_AlreadyDefined);
		Test_assert(test, "Error_alreadyDefined::fields", e.errorSubId == 113 && e.paramId == 0);
		Test_assert(test, "Error_alreadyDefined::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_alreadyDefined::fields", e.errorStr == msgAlreadyDefined);
		e = Error_unimplemented(114, msgUnimplemented);
		Test_assert(test, "Error_unimplemented::code", e.genericError == EGenericError_Unimplemented);
		Test_assert(test, "Error_unimplemented::fields", e.errorSubId == 114 && e.paramId == 0);
		Test_assert(test, "Error_unimplemented::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_unimplemented::fields", e.errorStr == msgUnimplemented);
		e = Error_unsupportedOperation(115, msgUnsupportedOperation);
		Test_assert(test, "Error_unsupportedOperation::code", e.genericError == EGenericError_UnsupportedOperation);
		Test_assert(test, "Error_unsupportedOperation::fields", e.errorSubId == 115 && e.paramId == 0);
		Test_assert(test, "Error_unsupportedOperation::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_unsupportedOperation::fields", e.errorStr == msgUnsupportedOperation);
		e = Error_timedOut(116, 0xFEDCBA9876543210ull, msgTimedOut);
		Test_assert(test, "Error_timedOut::code", e.genericError == EGenericError_TimedOut);
		Test_assert(test, "Error_timedOut::fields", e.errorSubId == 116 && e.paramId == 0);
		Test_assert(test, "Error_timedOut::fields", e.paramValue0 == 0xFEDCBA9876543210ull && e.paramValue1 == 0);
		Test_assert(test, "Error_timedOut::fields", e.errorStr == msgTimedOut);
		e = Error_constData(217, 117, msgConstData);
		Test_assert(test, "Error_constData::code", e.genericError == EGenericError_ConstData);
		Test_assert(test, "Error_constData::fields", e.errorSubId == 117 && e.paramId == 217);
		Test_assert(test, "Error_constData::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_constData::fields", e.errorStr == msgConstData);

		errno = 42;
		e = Error_stderr(118, msgStderr);
		Test_assert(test, "Error_stderr::code", e.genericError == EGenericError_Stderr);
		Test_assert(test, "Error_stderr::fields", e.errorSubId == 118 && e.paramId == 0);
		Test_assert(test, "Error_stderr::fields", e.paramValue0 == 42 && e.paramValue1 == 0);
		Test_assert(test, "Error_stderr::fields", e.errorStr == msgStderr);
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
		Test_assert(test, "Error_none::falsy", e.genericError == EGenericError_None);
		Test_assert(test, "Error_none::falsy", e.errorSubId == 0 && e.paramId == 0 && e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_none::falsy", e.errorStr == NULL);
		Test_assert(test, "Error_none::falsy", e.stackTrace[0] == NULL);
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
		Test_assert(test, "Error_stderr::errno", e.paramValue0 == 0x7FFFFFFF && e.errorSubId == 119);

		errno = -1;
		e = Error_stderr(119, msgErrno);
		Test_assert(test, "Error_stderr::errno", e.paramValue0 == 0xFFFFFFFFull);
	}
}
