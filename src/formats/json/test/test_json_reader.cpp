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

//formats/json/test/test_json_reader.cpp

#include "types/container/string.hpp"

//The C headers wrap their declarations in extern "C", so they are included inside oxc::c

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/json/json_reader.h"
	#include "types/base/string_read.h"
	#include "types/math/type_cast.h"
	#include "test_json_shared.hpp"
}}

using namespace oxc::c;

static Bool drain(CharString text, const JsonReadOptions *options, Error *err) {

	JsonReader reader = JsonReader_create(text, options);

	for(;;) {

		JsonToken token = {};

		if(!JsonReader_next(&reader, &token, err))
			return false;
		if(token.type == EJsonTokenType_End)
			return true;
	}
}

static void refusedRow(Test *t, const RefusalRow *row) {

	JsonReadOptions options = {};
	Error err = Error_none();
	refused(t, row->name, !drain(CharString_createRefCStrConst(row->text), &options, &err), &err,
		EGenericError_InvalidParameter, 0, row->subId, row->offset
	);
}

//The bytes a string needs once its escapes are written, against the scratch the caller gave

static void scratchRefusal(Test *t, const C8 *name, const C8 *text, U64 scratchLength, U64 needed) {

	C8 scratch[8] = {};
	JsonReadOptions options = {};
	options.scratch = scratch;
	options.scratchLength = scratchLength;

	JsonReader reader = JsonReader_create(CharString_createRefCStrConst(text), &options);
	JsonToken token = {};
	Error err = Error_none();
	refusedBounds(t, name,
		JsonReader_next(&reader, &token, &err) && !JsonReader_next(&reader, &token, &err),
		&err, 0, needed, scratchLength
	);
}

static Bool stringToken(const C8 *json, C8 *scratch, U64 scratchLength, Bool zeroBytes, CharString *text) {

	JsonReadOptions options = {};
	options.scratch = scratch;
	options.scratchLength = scratchLength;
	options.zeroBytes = zeroBytes;

	JsonReader reader = JsonReader_create(CharString_createRefCStrConst(json), &options);
	JsonToken token = {};
	Error err = Error_none();

	if(!JsonReader_next(&reader, &token, &err) || token.type != EJsonTokenType_BeginArray)
		return false;

	if(!JsonReader_next(&reader, &token, &err) || token.type != EJsonTokenType_String)
		return false;

	*text = token.text;
	return true;
}

static Bool numberIsZero(CharString text, const JsonReadOptions *options) {

	JsonReader reader = JsonReader_create(text, options);
	JsonToken token = {};
	Error err = Error_none();

	return JsonReader_next(&reader, &token, &err) && token.type == EJsonTokenType_Number &&
		U64_fromF64Bits(token.number) == 0x0000000000000000;
}

static Bool nestedText(CharString *out, U64 levels, const C8 *tail, U64 closes, const Allocator *alloc, Error *e_rr) {

	for(U64 level = 0; level < levels; ++level) {
		if(!CharString_appendFormat(alloc, out, e_rr, level % 2 == 0 ? "{\"a\":" : "["))
			return false;
	}

	if(!CharString_appendFormat(alloc, out, e_rr, "%s", tail))
		return false;

	for(U64 level = levels; level > levels - closes; ) {
		--level;
		if(!CharString_appendFormat(alloc, out, e_rr, "%c", (C8) (level % 2 == 0 ? '}' : ']')))
			return false;
	}

	return true;
}

static void numberCase(Test *t, const C8 *text, U64 bits, Bool isWhole, Bool isUnsigned, I64 whole, U64 u64) {

	JsonReadOptions options = {};
	JsonReader reader = JsonReader_create(CharString_createRefCStrConst(text), &options);

	JsonToken token = {};
	Error err = Error_none();
	Test_assert(t, text, JsonReader_next(&reader, &token, &err) &&
		token.type == EJsonTokenType_Number && U64_fromF64Bits(token.number) == bits &&
		token.isWhole == isWhole && token.isUnsigned == isUnsigned &&
		(!isWhole || isUnsigned || token.whole == whole) && (!isUnsigned || token.u64 == u64)
	);
}

extern "C" void Test_jsonReader(oxc::c::Test *t) {

	Test_setModule(t, "JsonReader");

	static const RefusalRow refusals[] = {

		{"not a value", "@", EJsonReadError_ValueStart, 0},
		{"an array slot that is not a value", "[,]", EJsonReadError_ValueStart, 1},
		{"a member name that is not a string", "{1:2}", EJsonReadError_Key, 1},
		{"items without a comma", "[1 2]", EJsonReadError_Separator, 3},
		{"no colon after a key", "{\"a\" 1}", EJsonReadError_Colon, 5},
		{"the text ends after a key", "{\"a\"", EJsonReadError_Colon, 4},
		{"a trailing comma", "[1,]", EJsonReadError_TrailingComma, 3},
		{"the text ends inside a container", "[1", EJsonReadError_Unclosed, 2},
		{"the text ends inside a string", "[\"abc", EJsonReadError_StringEnd, 5},
		{"the text ends on a backslash", "[\"a\\", EJsonReadError_StringEnd, 3},
		{"the text ends where a value is due", "{\"a\":", EJsonReadError_TextEnds, 5},
		{"a word that is not true", "[tru]", EJsonReadError_Word, 4},
		{"an escape json does not know", "[\"\\x\"]", EJsonReadError_Escape, 3},
		{"four hex digits that are not hex", "[\"\\u12\"]", EJsonReadError_Escape, 6},
		{"the text ends inside an escape", "[\"\\u12", EJsonReadError_Escape, 4},
		{"a lone low surrogate", "[\"\\uDC00\"]", EJsonReadError_Surrogate, 8},
		{"a lone high surrogate", "[\"\\uD800\"]", EJsonReadError_Surrogate, 8},
		{"a high surrogate that is not followed by a low one", "[\"\\uD800\\u0041\"]", EJsonReadError_Surrogate, 14},
		{"a nul escape the caller did not allow", "[\"\\u0000\"]", EJsonReadError_ZeroByte, 8},
		{"a control byte in a string", "[\"a\x01\"]", EJsonReadError_Control, 3},
		{"not utf-8", "[\"\xFF\"]", EJsonReadError_Utf8, 2},
		{"a utf-8 sequence cut off by the string end", "[\"a\xC3\"]", EJsonReadError_Utf8, 2},
		{"a utf-8 sequence cut off by an escape", "[\"a\xC3\\n\"]", EJsonReadError_Utf8, 2},
		{"no digit after the point", "1.", EJsonReadError_Number, 2},
		{"no digit after the exponent", "1e", EJsonReadError_Number, 2},
		{"a lone minus", "-", EJsonReadError_Number, 1},
		{"a number below the f64 range", "1e-400", EJsonReadError_NumberRange, 0},
		{"a number above the f64 range", "1e400", EJsonReadError_NumberRange, 0},
		{"a second root value", "1 2", EJsonReadError_AfterValue, 2},
		{"a zero stands alone", "01", EJsonReadError_AfterValue, 1},
		{"an empty text", "", EJsonReadError_TextEnds, 0},
		{"a closer that does not match the object", "{\"a\":1]", EJsonReadError_Separator, 6}
	};

	for(U64 i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i)
		refusedRow(t, &refusals[i]);

	//Every token kind of one text, white space before, between and after them

	{
		typedef struct TokenRow {
			const C8 *name;
			EJsonTokenType type;
			U64 start;
			U64 end;
			Bool boolean;
		} TokenRow;

		static const TokenRow order[] = {
			{"{ first", EJsonTokenType_BeginObject, 0, 1, false},
			{"then the key a", EJsonTokenType_Key, 1, 4, false},
			{"then [", EJsonTokenType_BeginArray, 5, 6, false},
			{"then true", EJsonTokenType_Bool, 7, 11, true},
			{"then false", EJsonTokenType_Bool, 13, 18, false},
			{"then null", EJsonTokenType_Null, 20, 24, false},
			{"then ]", EJsonTokenType_EndArray, 25, 26, false},
			{"then }", EJsonTokenType_EndObject, 27, 28, false}
		};

		JsonReadOptions options = {};
		JsonReader reader = JsonReader_create(CharString_createRefCStrConst("{\"a\":[ true ,false, null ] }"), &options);
		Error err = Error_none();

		for(U64 i = 0; i < sizeof(order) / sizeof(order[0]); ++i) {

			JsonToken token = {};
			Test_assert(t, order[i].name, JsonReader_next(&reader, &token, &err) && token.type == order[i].type &&
				token.start == order[i].start && token.end == order[i].end &&
				(order[i].type != EJsonTokenType_Bool || token.boolean == order[i].boolean) &&
				(order[i].type != EJsonTokenType_Key || CharString_equalsCString(&token.text, "a", EStringCase_Sensitive))
			);
		}

		JsonToken token = {};
		Test_assert(t, "end", JsonReader_next(&reader, &token, NULL) && token.type == EJsonTokenType_End);
		Test_assert(t, "end again, parked at the length", JsonReader_next(&reader, &token, &err) &&
			token.type == EJsonTokenType_End && token.start == 28 && token.end == 28
		);
	}

	{
		C8 scratch[16];
		CharString value = {};

		Test_assert(t, "no escapes refs the text", stringToken("[\"abc\"]", NULL, 0, false, &value) &&
			CharString_length(value) == 3 && CharString_equalsCString(&value, "abc", EStringCase_Sensitive)
		);

		Test_assert(t, "escapes go to the scratch",
			stringToken("[\"a\\nb\"]", scratch, sizeof(scratch), false, &value) &&
			value.ptr == scratch && CharString_equalsCString(&value, "a\nb", EStringCase_Sensitive)
		);

		Test_assert(t, "a surrogate pair is four bytes",
			stringToken("[\"\\uD83D\\uDE00\"]", scratch, sizeof(scratch), false, &value) &&
			CharString_length(value) == 4 && CharString_equalsCString(&value, "\xF0\x9F\x98\x80", EStringCase_Sensitive)
		);

		Test_assert(t, "a raw 0x7F survives",
			stringToken("[\"\x7F\"]", NULL, 0, false, &value) &&
			CharString_length(value) == 1 && value.ptr[0] == 0x7F
		);

		Test_assert(t, "a nul escape once the caller allows it",
			stringToken("[\"\\u0000\"]", scratch, sizeof(scratch), true, &value) &&
			CharString_length(value) == 1 && value.ptr[0] == 0
		);
	}

	{
		const U8 bomText[] = { 0xEF, 0xBB, 0xBF, '1', 0 };
		JsonReadOptions options = {};
		JsonReader reader = JsonReader_create(CharString_createRefSizedConst((const C8 *) bomText, 4, false), &options);

		JsonToken token = {};
		Error err = Error_none();
		Test_assert(t, "reads past the BOM", JsonReader_next(&reader, &token, &err) &&
			token.type == EJsonTokenType_Number && token.whole == 1 && token.start == 3
		);
	}

	{
		const U8 bomOnly[] = { 0xEF, 0xBB, 0xBF, 0 };
		JsonReadOptions options = {};
		JsonReader reader = JsonReader_create(CharString_createRefSizedConst((const C8 *) bomOnly, 3, false), &options);

		JsonToken token = {};
		Error err = Error_none();
		refused(t, "a BOM alone is refused", !JsonReader_next(&reader, &token, &err), &err,
			EGenericError_InvalidParameter, 0, EJsonReadError_TextEnds, 3
		);
	}

	{
		const CharString text = CharString_createRefCStrConst("[1]");
		JsonReadOptions options = {};
		JsonToken token = {};
		Error err = Error_none();
		refused(t, "NULL reader", !JsonReader_next(NULL, &token, &err), &err, EGenericError_NullPointer, 0, 0, 0);

		err = Error_none();
		JsonReader reader = JsonReader_create(text, NULL);
		refused(t, "NULL options", !JsonReader_next(&reader, &token, &err), &err, EGenericError_NullPointer, 0, 0, 0);

		reader = JsonReader_create(text, &options);
		err = Error_none();
		refused(t, "NULL token", !JsonReader_next(&reader, NULL, &err), &err, EGenericError_NullPointer, 1, 0, 0);

		JsonReader poisoned = JsonReader_create(CharString_createRefCStrConst("\"x"), &options);
		err = Error_none();
		refused(t, "the string refuses", !JsonReader_next(&poisoned, &token, &err), &err,
			EGenericError_InvalidParameter, 0, EJsonReadError_StringEnd, 2
		);

		err = Error_none();
		refused(t, "a poisoned reader refuses again", !JsonReader_next(&poisoned, &token, &err), &err,
			EGenericError_InvalidState, 0, 0, 0
		);
	}

	numberCase(t, "0", 0x0000000000000000, true, false, 0, 0);
	numberCase(t, "-0", 0x8000000000000000, true, false, 0, 0);   //negative zero keeps its sign in the F64
	numberCase(t, "9223372036854775807", 0x43E0000000000000, true, false, I64_MAX, 0);
	numberCase(t, "-9223372036854775808", 0xC3E0000000000000, true, false, I64_MIN, 0);
	numberCase(t, "9223372036854775808", 0x43E0000000000000, true, true, 0, (U64) I64_MAX + 1);
	numberCase(t, "18446744073709551615", 0x43F0000000000000, true, true, 0, U64_MAX);
	numberCase(t, "0.1", 0x3FB999999999999A, false, false, 0, 0);
	numberCase(t, "1E+5", 0x40F86A0000000000, false, false, 0, 0);
	numberCase(t, "0.0e-999", 0x0000000000000000, false, false, 0, 0);   //a zero mantissa, whatever the exponent
	numberCase(t, "-0.0e1", 0x8000000000000000, false, false, 0, 0);
	numberCase(t, "18446744073709551616", 0x43F0000000000000, false, false, 0, 0);   //2^64, past U64
	numberCase(t, "-9223372036854775809", 0xC3E0000000000000, false, false, 0, 0);   //-2^63 - 1

	{
		CharString fit = CharString_createNull();
		CharString tooLong = CharString_createNull();
		JsonReadOptions options = {};
		Error err = Error_none();
		Test_assert(t, "the exact number bound built",
			CharString_appendFormat(t->alloc, &fit, &err, "1.%0*u", JSON_READER_NUMBER_BYTES - 2, 0) &&
			CharString_length(fit) == JSON_READER_NUMBER_BYTES &&
			CharString_resize(&tooLong, JSON_READER_NUMBER_BYTES + 1, '9', t->alloc, &err)
		);

		Test_assert(t, "the exact fit reads", drain(fit, &options, &err));

		err = Error_none();
		refused(t, "one character more is too long", !drain(tooLong, &options, &err), &err,
			EGenericError_InvalidParameter, 0, EJsonReadError_NumberLength, 0
		);

		options.anyNumber = true;
		Test_assert(t, "1e400 reads as 0", numberIsZero(CharString_createRefCStrConst("1e400"), &options));
		Test_assert(t, "401 digits read as 0", numberIsZero(tooLong, &options));

		CharString_free(&fit, t->alloc);
		CharString_free(&tooLong, t->alloc);
	}

	//Nesting to the bound reads, one level past it is refused

	{
		CharString deep = CharString_createNull();
		CharString tooDeep = CharString_createNull();
		JsonReadOptions options = {};
		Error err = Error_none();
		Test_assert(t, "64 levels built", nestedText(&deep, JSON_READER_MAX_DEPTH, "", JSON_READER_MAX_DEPTH, t->alloc, &err));
		Test_assert(t, "64 alternating levels open and close again", drain(deep, &options, &err));
		Test_assert(t, "one level more built", nestedText(&tooDeep, JSON_READER_MAX_DEPTH, "{", 0, t->alloc, &err));

		err = Error_none();
		refusedBounds(t, "one level too deep", !drain(tooDeep, &options, &err), &err,
			0, JSON_READER_MAX_DEPTH + 1, JSON_READER_MAX_DEPTH
		);

		CharString_free(&deep, t->alloc);
		CharString_free(&tooDeep, t->alloc);
	}

	{
		CharString commaText = CharString_createNull();
		JsonReadOptions options = {};
		Error err = Error_none();
		Test_assert(t, "the trailing comma text built", nestedText(&commaText, 40, "1,]", 0, t->alloc, &err));

		err = Error_none();
		refused(t, "a closer after a trailing comma", !drain(commaText, &options, &err), &err,
			EGenericError_InvalidParameter, 0, EJsonReadError_TrailingComma, CharString_length(commaText) - 1
		);

		CharString_free(&commaText, t->alloc);
	}

	scratchRefusal(t, "putByte runs out", "[\"\\n\\n\"]", 1, 2);
	scratchRefusal(t, "putCode runs out", "[\"\\u00e9\\u00e9\"]", 3, 4);
	scratchRefusal(t, "putRun runs out", "[\"\\naaaa\"]", 4, 5);

	{
		C8 scratch[2];
		CharString value = {};

		Test_assert(t, "the exact scratch fit holds",
			stringToken("[\"\\n\\n\"]", scratch, sizeof(scratch), false, &value) && CharString_length(value) == 2
		);
	}

	{
		const CharString text = CharString_createRefCStrConst("ab\r\ncd\tefg");
		U64 line = 0;
		U64 column = 0;

		Test_assert(t, "crlf is one line ending", JsonReader_position(text, 4, &line, &column) && line == 2 && column == 1);
		Test_assert(t, "a lone cr is a line ending",
			JsonReader_position(CharString_createRefCStrConst("a\rb"), 2, &line, &column) && line == 2 && column == 1
		);

		Test_assert(t, "a cr at the stop offset",
			JsonReader_position(CharString_createRefCStrConst("a\r\nb"), 2, &line, &column) && line == 2 && column == 1
		);

		Test_assert(t, "lfs alone count", JsonReader_position(CharString_createRefCStrConst("a\n\nb"), 3, &line, &column) &&
			line == 3 && column == 1
		);

		Test_assert(t, "the length is in range",
			JsonReader_position(text, CharString_length(text), &line, &column) && line == 2 && column == 7
		);

		Test_assert(t, "past the length refuses", !JsonReader_position(text, CharString_length(text) + 1, &line, &column));
		Test_assert(t, "no bytes refuses", !JsonReader_position(CharString_createNull(), 0, &line, &column));
		Test_assert(t, "NULL line refuses", !JsonReader_position(text, 0, NULL, &column));
		Test_assert(t, "NULL column refuses", !JsonReader_position(text, 0, &line, NULL));
	}
}
