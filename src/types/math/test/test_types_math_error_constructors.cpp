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

//types/math/test/test_types_math_error_constructors.cpp
//Migrated from .c to .cpp 12-06 (cpp_famC): same rows/asserts; C++ TU per CPP_MIGRATION.md.

//error.hpp is the C++ wrapper for error.h; it goes first at global scope so the system
//headers it needs (stdbool/stdint/assert) land outside any namespace.
#include "types/base/error.hpp"

//System header at global scope (CPP_MIGRATION.md): never let one land inside a namespace.
#include <errno.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
}}

//Direct field-wise tests for the 18 Error constructors and Error_fillStackTrace listed in the task
//brief. Expected codes come from the EGenericError enum, never from calling the constructors: the
//table below is pasted from the oracle script in the task folder (python3 -I, stdlib only), which
//parses include/types/base/error.h and cross-checks EGenericError_TO_STRING in src/types/base/error.c.
//The constructors take no e_rr and no Allocator, never fail and never allocate, so there is no
//failing path, no NULL e_rr variant and no failing-allocator run to test; the rows below are the
//whole contract. "A constructor never allocates" is a signature fact: no Allocator parameter exists
//and the trace array is inline in the struct, so no runtime row can prove more than that.
//No machine dependence: no time zone, no GPU, no network, no files.

//The expected-code table lives in an anonymous namespace: internal linkage keeps the name from
//colliding with any other TU; the extern "C" entry below is the only exported symbol.
namespace {

using namespace oxc::c;

//EGenericError declaration order is the code: the Error struct crosses FFI and the printer indexes
//EGenericError_TO_STRING by value. Pasted verbatim from the oracle output, values 0 to 23.
static const struct { EGenericError member; U32 value; } s_expectedErrorCodes[] = {
	{ EGenericError_None, 0 },    //None
	{ EGenericError_OutOfMemory, 1 },    //Out of memory
	{ EGenericError_OutOfBounds, 2 },    //Out of bounds
	{ EGenericError_NullPointer, 3 },    //Null pointer
	{ EGenericError_Unauthorized, 4 },    //Unauthorized
	{ EGenericError_NotFound, 5 },    //Not found
	{ EGenericError_DivideByZero, 6 },    //Divide by zero
	{ EGenericError_Overflow, 7 },    //Overflow
	{ EGenericError_Underflow, 8 },    //Underflow
	{ EGenericError_NaN, 9 },    //NaN
	{ EGenericError_InvalidEnum, 10 },    //Invalid enum
	{ EGenericError_InvalidParameter, 11 },    //Invalid parameter
	{ EGenericError_InvalidOperation, 12 },    //Invalid operator
	{ EGenericError_InvalidCast, 13 },    //Invalid cast
	{ EGenericError_InvalidState, 14 },    //Invalid state
	{ EGenericError_RateLimit, 15 },    //Rate limit
	{ EGenericError_LoopLimit, 16 },    //Loop limit
	{ EGenericError_AlreadyDefined, 17 },    //Already defined
	{ EGenericError_UnsupportedOperation, 18 },    //Unsupported operation
	{ EGenericError_TimedOut, 19 },    //Timed out
	{ EGenericError_ConstData, 20 },    //Const data
	{ EGenericError_PlatformError, 21 },    //Platform error
	{ EGenericError_Unimplemented, 22 },    //Unimplemented
	{ EGenericError_Stderr, 23 },    //Std error
};

} // namespace

//Debug fills the full trace (ERROR_STACKTRACE = _OXC3_ERROR_STACKTRACE frames); Release keeps one
//frame and the brief asks for no assert there, so the filled rows exist only when the trace is full.
#if _OXC3_ERROR_STACKTRACE > 1
	#define _Test_stackTraceFilled(e, name) Test_assert(test, name "::stackTrace", (e).stackTrace[0] != NULL)
#else
	#define _Test_stackTraceFilled(e, name) ((void) 0)
#endif

extern "C" void Test_errorConstructors(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_setModule(test, "EGenericError order");

	//Declaration order is the code; one row per member.
	for (U64 i = 0; i < sizeof(s_expectedErrorCodes) / sizeof(s_expectedErrorCodes[0]); ++i)
		Test_assert(test, "EGenericError::order", (U32) s_expectedErrorCodes[i].member == s_expectedErrorCodes[i].value);

	Test_setModule(test, "Error constructors");

	//Every result below is truthy: genericError equals a non-None member, which is the truthiness the
	//harness itself tests against (Test_assert2 in src/types/base/test/shared/shared.c).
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
		_Test_stackTraceFilled(e, "Error_platformError");
		e = Error_unauthorized(102, msgUnauthorized);
		Test_assert(test, "Error_unauthorized::code", e.genericError == EGenericError_Unauthorized);
		Test_assert(test, "Error_unauthorized::fields", e.errorSubId == 102 && e.paramId == 0);
		Test_assert(test, "Error_unauthorized::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_unauthorized::fields", e.errorStr == msgUnauthorized);
		_Test_stackTraceFilled(e, "Error_unauthorized");
		e = Error_notFound(103, 203, msgNotFound);
		Test_assert(test, "Error_notFound::code", e.genericError == EGenericError_NotFound);
		Test_assert(test, "Error_notFound::fields", e.errorSubId == 103 && e.paramId == 203);
		Test_assert(test, "Error_notFound::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_notFound::fields", e.errorStr == msgNotFound);
		_Test_stackTraceFilled(e, "Error_notFound");
		e = Error_divideByZero(104, 0x1111111111ull, 0x2222222222ull, msgDivideByZero);
		Test_assert(test, "Error_divideByZero::code", e.genericError == EGenericError_DivideByZero);
		Test_assert(test, "Error_divideByZero::fields", e.errorSubId == 104 && e.paramId == 0);
		Test_assert(test, "Error_divideByZero::fields", e.paramValue0 == 0x1111111111ull && e.paramValue1 == 0x2222222222ull);
		Test_assert(test, "Error_divideByZero::fields", e.errorStr == msgDivideByZero);
		_Test_stackTraceFilled(e, "Error_divideByZero");
		e = Error_overflow(205, 0x3333333333ull, 0x4444444444ull, msgOverflow);
		Test_assert(test, "Error_overflow::code", e.genericError == EGenericError_Overflow);
		Test_assert(test, "Error_overflow::fields", e.errorSubId == 0 && e.paramId == 205);
		Test_assert(test, "Error_overflow::fields", e.paramValue0 == 0x3333333333ull && e.paramValue1 == 0x4444444444ull);
		Test_assert(test, "Error_overflow::fields", e.errorStr == msgOverflow);
		_Test_stackTraceFilled(e, "Error_overflow");
		e = Error_underflow(206, 0x5555555555ull, 0x6666666666ull, msgUnderflow);
		Test_assert(test, "Error_underflow::code", e.genericError == EGenericError_Underflow);
		Test_assert(test, "Error_underflow::fields", e.errorSubId == 0 && e.paramId == 206);
		Test_assert(test, "Error_underflow::fields", e.paramValue0 == 0x5555555555ull && e.paramValue1 == 0x6666666666ull);
		Test_assert(test, "Error_underflow::fields", e.errorStr == msgUnderflow);
		_Test_stackTraceFilled(e, "Error_underflow");
		e = Error_invalidEnum(207, 0x7777777777ull, 0x8888888888ull, msgInvalidEnum);
		Test_assert(test, "Error_invalidEnum::code", e.genericError == EGenericError_InvalidEnum);
		Test_assert(test, "Error_invalidEnum::fields", e.errorSubId == 0 && e.paramId == 207);
		Test_assert(test, "Error_invalidEnum::fields", e.paramValue0 == 0x7777777777ull && e.paramValue1 == 0x8888888888ull);
		Test_assert(test, "Error_invalidEnum::fields", e.errorStr == msgInvalidEnum);
		_Test_stackTraceFilled(e, "Error_invalidEnum");
		e = Error_invalidParameter(208, 108, msgInvalidParameter);
		Test_assert(test, "Error_invalidParameter::code", e.genericError == EGenericError_InvalidParameter);
		Test_assert(test, "Error_invalidParameter::fields", e.errorSubId == 108 && e.paramId == 208);
		Test_assert(test, "Error_invalidParameter::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_invalidParameter::fields", e.errorStr == msgInvalidParameter);
		_Test_stackTraceFilled(e, "Error_invalidParameter");
		e = Error_invalidOperation(109, msgInvalidOperation);
		Test_assert(test, "Error_invalidOperation::code", e.genericError == EGenericError_InvalidOperation);
		Test_assert(test, "Error_invalidOperation::fields", e.errorSubId == 109 && e.paramId == 0);
		Test_assert(test, "Error_invalidOperation::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_invalidOperation::fields", e.errorStr == msgInvalidOperation);
		_Test_stackTraceFilled(e, "Error_invalidOperation");
		e = Error_invalidCast(110, 310, 410, msgInvalidCast);
		Test_assert(test, "Error_invalidCast::code", e.genericError == EGenericError_InvalidCast);
		Test_assert(test, "Error_invalidCast::fields", e.errorSubId == 110 && e.paramId == 0);
		Test_assert(test, "Error_invalidCast::fields", e.paramValue0 == 310 && e.paramValue1 == 410);
		Test_assert(test, "Error_invalidCast::fields", e.errorStr == msgInvalidCast);
		_Test_stackTraceFilled(e, "Error_invalidCast");
		e = Error_rateLimit(111, 0x9999999999999999ull, msgRateLimit);
		Test_assert(test, "Error_rateLimit::code", e.genericError == EGenericError_RateLimit);
		Test_assert(test, "Error_rateLimit::fields", e.errorSubId == 111 && e.paramId == 0);
		Test_assert(test, "Error_rateLimit::fields", e.paramValue0 == 0x9999999999999999ull && e.paramValue1 == 0);
		Test_assert(test, "Error_rateLimit::fields", e.errorStr == msgRateLimit);
		_Test_stackTraceFilled(e, "Error_rateLimit");
		e = Error_loopLimit(112, 0x1234567890ABCDEFull, msgLoopLimit);
		Test_assert(test, "Error_loopLimit::code", e.genericError == EGenericError_LoopLimit);
		Test_assert(test, "Error_loopLimit::fields", e.errorSubId == 112 && e.paramId == 0);
		Test_assert(test, "Error_loopLimit::fields", e.paramValue0 == 0x1234567890ABCDEFull && e.paramValue1 == 0);
		Test_assert(test, "Error_loopLimit::fields", e.errorStr == msgLoopLimit);
		_Test_stackTraceFilled(e, "Error_loopLimit");
		e = Error_alreadyDefined(113, msgAlreadyDefined);
		Test_assert(test, "Error_alreadyDefined::code", e.genericError == EGenericError_AlreadyDefined);
		Test_assert(test, "Error_alreadyDefined::fields", e.errorSubId == 113 && e.paramId == 0);
		Test_assert(test, "Error_alreadyDefined::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_alreadyDefined::fields", e.errorStr == msgAlreadyDefined);
		_Test_stackTraceFilled(e, "Error_alreadyDefined");
		e = Error_unimplemented(114, msgUnimplemented);
		Test_assert(test, "Error_unimplemented::code", e.genericError == EGenericError_Unimplemented);
		Test_assert(test, "Error_unimplemented::fields", e.errorSubId == 114 && e.paramId == 0);
		Test_assert(test, "Error_unimplemented::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_unimplemented::fields", e.errorStr == msgUnimplemented);
		_Test_stackTraceFilled(e, "Error_unimplemented");
		e = Error_unsupportedOperation(115, msgUnsupportedOperation);
		Test_assert(test, "Error_unsupportedOperation::code", e.genericError == EGenericError_UnsupportedOperation);
		Test_assert(test, "Error_unsupportedOperation::fields", e.errorSubId == 115 && e.paramId == 0);
		Test_assert(test, "Error_unsupportedOperation::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_unsupportedOperation::fields", e.errorStr == msgUnsupportedOperation);
		_Test_stackTraceFilled(e, "Error_unsupportedOperation");
		e = Error_timedOut(116, 0xFEDCBA9876543210ull, msgTimedOut);
		Test_assert(test, "Error_timedOut::code", e.genericError == EGenericError_TimedOut);
		Test_assert(test, "Error_timedOut::fields", e.errorSubId == 116 && e.paramId == 0);
		Test_assert(test, "Error_timedOut::fields", e.paramValue0 == 0xFEDCBA9876543210ull && e.paramValue1 == 0);
		Test_assert(test, "Error_timedOut::fields", e.errorStr == msgTimedOut);
		_Test_stackTraceFilled(e, "Error_timedOut");
		e = Error_constData(217, 117, msgConstData);
		Test_assert(test, "Error_constData::code", e.genericError == EGenericError_ConstData);
		Test_assert(test, "Error_constData::fields", e.errorSubId == 117 && e.paramId == 217);
		Test_assert(test, "Error_constData::fields", e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_constData::fields", e.errorStr == msgConstData);
		_Test_stackTraceFilled(e, "Error_constData");

		errno = 42;
		e = Error_stderr(118, msgStderr);
		Test_assert(test, "Error_stderr::code", e.genericError == EGenericError_Stderr);
		Test_assert(test, "Error_stderr::fields", e.errorSubId == 118 && e.paramId == 0);
		Test_assert(test, "Error_stderr::fields", e.paramValue0 == 42 && e.paramValue1 == 0);
		Test_assert(test, "Error_stderr::fields", e.errorStr == msgStderr);
		_Test_stackTraceFilled(e, "Error_stderr");
	}

	Test_setModule(test, "Error_none");

	//Error_none() is the falsy value: genericError == EGenericError_None, which is exactly what the
	//harness tests truthiness against (Test_assert2). Every constructor row above equals a non-None
	//member, so every constructor result is truthy by the same test.
	{
		Error e = Error_none();
		Test_assert(test, "Error_none::falsy", e.genericError == EGenericError_None);
		Test_assert(test, "Error_none::falsy", e.errorSubId == 0 && e.paramId == 0 && e.paramValue0 == 0 && e.paramValue1 == 0);
		Test_assert(test, "Error_none::falsy", e.errorStr == NULL && e.stackTrace[0] == NULL);
	}

	Test_setModule(test, "Error_fillStackTrace");

	{
		Error e = Error_none();
		Error_fillStackTrace(&e);
		_Test_stackTraceFilled(e, "Error_fillStackTrace");

		//error.c checks err before capturing the trace, so Error_fillStackTrace(NULL) must not crash.
		//The call writes into no argument the test can observe, so it carries no assert: a missing
		//NULL check fails as a crash of this process, not as a Failed row.
		Error_fillStackTrace(NULL);
	}

	Test_setModule(test, "Error constructors::NULL errorStr");

	//NULL is accepted for errorStr: the struct stores the pointer as passed, no copy and no check.
	//One row per distinct argument shape; constructors of one shape behave identically.
	Test_assert(test, "Error_platformError::nullStr", Error_platformError(101, 7, NULL).errorStr == NULL);
	Test_assert(test, "Error_unauthorized::nullStr", Error_unauthorized(102, NULL).errorStr == NULL);
	Test_assert(test, "Error_notFound::nullStr", Error_notFound(103, 203, NULL).errorStr == NULL);
	Test_assert(test, "Error_divideByZero::nullStr", Error_divideByZero(104, 1, 0, NULL).errorStr == NULL);
	Test_assert(test, "Error_invalidEnum::nullStr", Error_invalidEnum(207, 5, 6, NULL).errorStr == NULL);
	Test_assert(test, "Error_invalidParameter::nullStr", Error_invalidParameter(208, 108, NULL).errorStr == NULL);
	Test_assert(test, "Error_invalidCast::nullStr", Error_invalidCast(110, 310, 410, NULL).errorStr == NULL);
	Test_assert(test, "Error_rateLimit::nullStr", Error_rateLimit(111, 999, NULL).errorStr == NULL);

	Test_setModule(test, "Error constructors::edge values");

	//Edge sizes through the stored fields: 0, 1, 2^63, U64_MAX - 1, U64_MAX and U32_MAX. The parameters
	//are plain U32/U64 values, so max + 1 cannot be expressed and no argument can overflow.
	{
		const C8 msgEdge[] = "Error constructors::edge";
		Error e;

		e = Error_alreadyDefined(0, msgEdge);
		Test_assert(test, "Error_alreadyDefined::edge", e.errorSubId == 0);

		e = Error_rateLimit(1, 1, msgEdge);
		Test_assert(test, "Error_rateLimit::edge", e.errorSubId == 1 && e.paramValue0 == 1);

		e = Error_divideByZero(0, 0x8000000000000000ull, 1, msgEdge);
		Test_assert(test, "Error_divideByZero::edge", e.paramValue0 == 0x8000000000000000ull && e.paramValue1 == 1);

		e = Error_overflow(0, U64_MAX - 1, 0, msgEdge);
		Test_assert(test, "Error_overflow::edge", e.paramValue0 == U64_MAX - 1);

		e = Error_underflow(0, U64_MAX, U64_MAX, msgEdge);
		Test_assert(test, "Error_underflow::edge", e.paramValue0 == U64_MAX && e.paramValue1 == U64_MAX);

		e = Error_notFound(U32_MAX, U32_MAX, msgEdge);
		Test_assert(test, "Error_notFound::edge", e.errorSubId == U32_MAX && e.paramId == U32_MAX);
	}

	Test_setModule(test, "Error_stderr::errno");

	{
		const C8 msgErrno[] = "Error_stderr()::errno";
		Error e;

		//paramValue0 stores (U64) (U32) errno: set the sentinel right before the call so the initializer
		//reads it back before Error_fillStackTrace runs. Two rows pin the zero-extension: 0x7FFFFFFF and
		//-1. The -1 row is the bite row: (U32) -1 is 0xFFFFFFFF, which must stay 32 bits wide in the U64;
		//a sign-extending cast would store 0xFFFFFFFFFFFFFFFF instead.
		errno = 0x7FFFFFFF;
		e = Error_stderr(119, msgErrno);
		Test_assert(test, "Error_stderr::errno", e.paramValue0 == 0x7FFFFFFF && e.errorSubId == 119);

		errno = -1;
		e = Error_stderr(119, msgErrno);
		Test_assert(test, "Error_stderr::errno", e.paramValue0 == 0xFFFFFFFFull);
	}
}
