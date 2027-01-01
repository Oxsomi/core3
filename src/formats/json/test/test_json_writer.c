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

//formats/json/test/test_json_writer.c

#include "test_json_shared.h"
#include "formats/json/json_writer.h"
#include "types/base/allocator.h"
#include "types/container/string.h"
#include "types/base/string_read_helper.h"
#include <locale.h>

static Bool jsonFailAlloc(void *ptr, U64 length, Buffer *output, Error *e_rr) {
	(void) ptr;
	(void) length;
	(void) output;
	if(e_rr)
		*e_rr = Error_outOfMemory(0, "test OOM");
	return false;
}

static void jsonFailFree(void *ptr, Buffer buf) {
	(void) ptr;
	(void) buf;
}

//The bytes are pinned exactly: a document is consumed by parsers and by the recording the web frontend
//commits, so a stray space or a moved comma is a change, not a style choice.

static Bool jsonEquals(const CharString *out, const C8 *expected) {
	const CharString ref = CharString_createRefCStrConst(expected);
	return CharString_equalsStringSensitive(out, &ref);
}

void Test_jsonWriter(Test *t) {

	Test_setModule(t, "JsonWriter");

	CharString out = CharString_createNull();

	//Compact: every value kind, escapes, nesting, and empty containers

	{
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		//Half through key then value, half through the key-and-value helpers: both spell the same bytes

		const Bool ok =
			JsonWriter_beginObject(&w, &t->err) &&
			JsonWriter_key(&w, "name", &t->err) && JsonWriter_cstr(&w, "a\"b\\c\n\x01", &t->err) &&
			JsonWriter_keyU64(&w, "n", 42, &t->err) &&
			JsonWriter_keyI64(&w, "neg", -7, &t->err) &&
			JsonWriter_keyF64(&w, "f", 1.5, &t->err) &&
			JsonWriter_keyBool(&w, "t", true, &t->err) &&
			JsonWriter_keyNull(&w, "none", &t->err) &&
			JsonWriter_keyCstr(&w, "blank", NULL, &t->err) &&
			JsonWriter_keyArray(&w, "arr", &t->err) &&
				JsonWriter_u64(&w, 1, &t->err) &&
				JsonWriter_str(&w, CharString_createRefCStrConst("x"), &t->err) &&
				JsonWriter_beginObject(&w, &t->err) && JsonWriter_endObject(&w, &t->err) &&
				JsonWriter_raw(&w, "0x10", &t->err) &&
			JsonWriter_endArray(&w, &t->err) &&
			JsonWriter_keyArray(&w, "empty", &t->err) && JsonWriter_endArray(&w, &t->err) &&
			JsonWriter_endObject(&w, &t->err);

		Test_assert(t, "a compact document builds and completes", ok && JsonWriter_isComplete(&w));

		Test_assert(t, "its bytes are exact", jsonEquals(
			&out,
			"{\"name\":\"a\\\"b\\\\c\\n\\u0001\",\"n\":42,\"neg\":-7,\"f\":1.5,\"t\":true,\"none\":null,\"blank\":\"\","
			"\"arr\":[1,\"x\",{},0x10],\"empty\":[]}"
		));
	}

	//Pretty: a tab per level, a space after the colon, empty containers on their own line, closers at the
	//parent's indent

	CharString_free(&out, t->alloc);

	{
		JsonWriter w = JsonWriter_create(&out, true, t->alloc);

		const Bool ok =
			JsonWriter_beginObject(&w, &t->err) &&
			JsonWriter_key(&w, "a", &t->err) && JsonWriter_u64(&w, 1, &t->err) &&
			JsonWriter_key(&w, "b", &t->err) && JsonWriter_beginArray(&w, &t->err) &&
				JsonWriter_u64(&w, 1, &t->err) && JsonWriter_u64(&w, 2, &t->err) &&
			JsonWriter_endArray(&w, &t->err) &&
			JsonWriter_keyObject(&w, "c", &t->err) && JsonWriter_endObject(&w, &t->err) &&
			JsonWriter_endObject(&w, &t->err);

		Test_assert(t, "a pretty document builds", ok && JsonWriter_isComplete(&w));
		Test_assert(t, "its layout is exact", jsonEquals(
			&out, "{\n\t\"a\": 1,\n\t\"b\": [\n\t\t1,\n\t\t2\n\t],\n\t\"c\": {}\n}"
		));
	}

	//Bytes travel as lowercase hex, two characters each, and an empty buffer is an empty string

	CharString_free(&out, t->alloc);

	{
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);
		static const U8 bytes[4] = { 0x00, 0x0F, 0xA5, 0xFF };

		Test_assert(t, "hex writes", (
			JsonWriter_beginObject(&w, &t->err) &&
			JsonWriter_keyHex(&w, "b", Buffer_createRefConst(bytes, sizeof(bytes)), &t->err) &&
			JsonWriter_keyHex(&w, "empty", Buffer_createNull(), &t->err) &&
			JsonWriter_endObject(&w, &t->err) && JsonWriter_isComplete(&w)
		));

		Test_assert(t, "as two lowercase characters a byte", jsonEquals(&out, "{\"b\":\"000fa5ff\",\"empty\":\"\"}"));
	}

	//Valid UTF-8 is copied as it is; every byte that doesn't start a valid code point becomes \ufffd: a stray
	//continuation byte, an overlong form, a surrogate, a lead byte above U+10FFFF and a code point cut short

	CharString_free(&out, t->alloc);

	{
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		Test_assert(t, "UTF-8 strings write", (
			JsonWriter_beginArray(&w, &t->err) &&
			JsonWriter_cstr(&w, "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80", &t->err) &&
			JsonWriter_cstr(&w, "\x80", &t->err) &&
			JsonWriter_cstr(&w, "\xC0\xAF", &t->err) &&
			JsonWriter_cstr(&w, "\xED\xA0\x80", &t->err) &&
			JsonWriter_cstr(&w, "\xF5", &t->err) &&
			JsonWriter_cstr(&w, "a\xE2\x82", &t->err) &&
			JsonWriter_endArray(&w, &t->err) && JsonWriter_isComplete(&w)
		));

		Test_assert(t, "valid code points stay, each invalid byte becomes U+FFFD", jsonEquals(
			&out,
			"[\"\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\",\"\\ufffd\",\"\\ufffd\\ufffd\",\"\\ufffd\\ufffd\\ufffd\","
			"\"\\ufffd\",\"a\\ufffd\\ufffd\"]"
		));
	}

	//Floats get the fewest digits that read back as the same value: 0.1 stays short, 0.1 + 0.2 needs all 17, and
	//an F32 is shortest as an F32 (0.1f widened to F64 needs 17)

	CharString_free(&out, t->alloc);

	{
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		Test_assert(t, "floats write", (
			JsonWriter_beginArray(&w, &t->err) &&
			JsonWriter_f64(&w, 0.1, &t->err) &&
			JsonWriter_f64(&w, 0.1 + 0.2, &t->err) &&
			JsonWriter_f64(&w, 1.0 / 3, &t->err) &&
			JsonWriter_f64(&w, 100, &t->err) &&
			JsonWriter_f64(&w, 1e21, &t->err) &&
			JsonWriter_f32(&w, 0.1f, &t->err) &&
			JsonWriter_f32(&w, 1.0f / 3, &t->err) &&
			JsonWriter_f64(&w, (F64) 0.1f, &t->err) &&
			JsonWriter_endArray(&w, &t->err) && JsonWriter_isComplete(&w)
		));

		Test_assert(t, "with the fewest digits that round trip", jsonEquals(
			&out,
			"[0.1,0.30000000000000004,0.3333333333333333,100,1e+21,0.1,0.33333334,0.10000000149011612]"
		));
	}

	//Misuse is refused rather than emitted, since a document that is not JSON helps nobody downstream

	CharString_free(&out, t->alloc);

	{
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		Test_assert(t, "a value without a key inside an object is refused",
			JsonWriter_beginObject(&w, &t->err) && !JsonWriter_u64(&w, 1, NULL)
		);

		Test_assert(t, "closing it as an array is refused", !JsonWriter_endArray(&w, NULL));
		Test_assert(t, "a key whose value is still due refuses a second key",
			JsonWriter_key(&w, "k", &t->err) && !JsonWriter_key(&w, "again", NULL)
		);

		Test_assert(t, "and refuses to close", !JsonWriter_endObject(&w, NULL));
		Test_assert(t, "the value closes it", JsonWriter_null(&w, &t->err) && JsonWriter_endObject(&w, &t->err));
		Test_assert(t, "closing with nothing open is refused", !JsonWriter_endObject(&w, NULL));
	}

	CharString_free(&out, t->alloc);

	{
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		Test_assert(t, "a key inside an array is refused",
			JsonWriter_beginArray(&w, &t->err) && !JsonWriter_key(&w, "k", NULL)
		);

		Bool opened = true;

		for (U64 i = 1; i < 64 && opened; ++i)
			opened = JsonWriter_beginArray(&w, &t->err);

		Test_assert(t, "sixty four levels open", opened);
		Test_assert(t, "the sixty fifth is refused", !JsonWriter_beginArray(&w, NULL));
	}

	CharString_free(&out, t->alloc);
	Test_setModule(t, NULL);
}

//A document is exactly one root value: a second one parses as trailing garbage, and nothing written at all is
// not a document.

void Test_jsonSingleRoot(Test *t) {

	Test_setModule(t, "JsonWriter/singleRoot");

	CharString out = CharString_createNull();

	{

		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		Test_assert(t, "an empty document is not complete", !JsonWriter_isComplete(&w));

		Test_assert(t, "one root completes", (
			JsonWriter_beginObject(&w, &t->err) && !JsonWriter_isComplete(&w) &&
			JsonWriter_endObject(&w, &t->err) && JsonWriter_isComplete(&w)
		));

		Test_assert(t, "a second object is refused", !JsonWriter_beginObject(&w, NULL));
		Test_assert(t, "a second scalar is refused", !JsonWriter_u64(&w, 1, NULL));
		Test_assert(t, "a second array is refused", !JsonWriter_beginArray(&w, NULL));
		Test_assert(t, "the first root is all there is", jsonEquals(&out, "{}"));
	}

	CharString_free(&out, t->alloc);

	{

		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		Test_assert(t, "a scalar is a root", JsonWriter_f64(&w, 2.5, &t->err) && JsonWriter_isComplete(&w));
		Test_assert(t, "and refuses a second", !JsonWriter_null(&w, NULL));
		Test_assert(t, "which reads 2.5", jsonEquals(&out, "2.5"));
	}

	CharString_free(&out, t->alloc);

	{
		const Allocator failAlloc = { .ptr = NULL, .alloc = jsonFailAlloc, .free = jsonFailFree };
		JsonWriter w = JsonWriter_create(&out, false, &failAlloc);
		Error err = Error_none();

		Test_assert(t, "fmt preserves OOM", !JsonWriter_u64(&w, 123, &err) && err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "failed root stays incomplete", !JsonWriter_isComplete(&w) && !CharString_length(out));

		w = JsonWriter_create(&out, false, t->alloc);
		err = Error_none();
		const Bool keyOk = JsonWriter_beginObject(&w, &err) && JsonWriter_key(&w, "k", &err);
		const U64 keyLen = CharString_length(out);
		w.alloc = &failAlloc;
		CharString big = CharString_createRefCStrConst("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
		const Bool valFailed = !JsonWriter_str(&w, big, &err) && CharString_length(out) == keyLen;
		w.alloc = t->alloc;
		err = Error_none();
		const Bool closeRefused = !JsonWriter_endObject(&w, &err) && err.genericError == EGenericError_InvalidState &&
			err.errorSubId == 2;

		Test_assert(t, "OOM value keeps key pending", keyOk && valFailed && closeRefused);
	}

	CharString_free(&out, t->alloc);
	Test_setModule(t, NULL);
}

//A number is written with a '.' whatever the locale says, since JSON has no other spelling.

void Test_jsonLocale(Test *t) {

	Test_setModule(t, "JsonWriter/locale");

	static const C8 *locales[] = { "de-DE", "de_DE.UTF-8", "de_DE" };
	CharString out = CharString_createNull();

	Bool commaLocale = false;

	for(U64 l = 0; l < sizeof(locales) / sizeof(locales[0]); ++l) {

		if(!setlocale(LC_NUMERIC, locales[l]))
			continue;

		commaLocale = true;

		JsonWriter w = JsonWriter_create(&out, false, t->alloc);

		const Bool ok =
			JsonWriter_beginArray(&w, &t->err) && JsonWriter_f64(&w, 1.5, &t->err) &&
			JsonWriter_f64(&w, -0.25, &t->err) && JsonWriter_endArray(&w, &t->err);

		setlocale(LC_NUMERIC, "C");

		Test_assert(t, "dot not comma", ok && jsonEquals(&out, "[1.5,-0.25]"));
		break;
	}

	setlocale(LC_NUMERIC, "C");

	if(!commaLocale)
		Test_print(t, "JsonWriter locale test ran in the C locale only (no decimal comma locale installed)");

	CharString_free(&out, t->alloc);
	Test_setModule(t, NULL);
}
