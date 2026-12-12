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

//formats/json/test/test_json_tree.cpp

#include "types/container/string.hpp"

//The C headers wrap their declarations in extern "C", so they are included inside oxc::c

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/json/json_tree.h"
	#include "formats/json/json_writer.h"
	#include "types/base/string_read.h"
	#include "types/container/test/basic_alloc.h"
	#include "test_json_shared.hpp"
}}

using namespace oxc::c;

//An allocator that counts allocations, records the bytes of each and can be made to fail at a chosen one,
// handing the work to BasicAllocator_instance so the suite's leak check still sees every block

typedef struct TrackedAlloc {
	const Allocator *base;
	U64 count;
	U64 bytes;
	U64 failAt;
} TrackedAlloc;

static Bool trackedAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	TrackedAlloc *tracked = (TrackedAlloc *) allocator;

	if(tracked->failAt == tracked->count) {
		if(e_rr)
			*e_rr = Error_outOfMemory(0, "trackedAlloc()::made to fail");
		return false;
	}

	++tracked->count;
	tracked->bytes += length;
	return tracked->base->alloc(tracked->base->ptr, length, output, e_rr);
}

static void trackedFree(void *allocator, Buffer buf) {
	((TrackedAlloc *) allocator)->base->free(((TrackedAlloc *) allocator)->base->ptr, buf);
}

static Allocator trackedAllocator(TrackedAlloc *tracked, const Allocator *base, U64 failAt) {

	tracked->base = base;
	tracked->count = 0;
	tracked->bytes = 0;
	tracked->failAt = failAt;

	Allocator alloc = { .ptr = tracked, .alloc = trackedAlloc, .free = trackedFree };
	return alloc;
}

//An object with memberCount members named "0" .. memberCount - 1, each with value 0, closed unless the
// caller appends members of its own

static Bool objectDoc(CharString *out, U64 memberCount, Bool close, const Allocator *alloc, Error *e_rr) {

	JsonWriter w = JsonWriter_create(out, false, alloc);
	Bool ok = JsonWriter_beginObject(&w, e_rr);

	for(U64 i = 0; i < memberCount && ok; ++i) {

		CharString key = CharString_createNull();
		ok = CharString_appendFormat(alloc, &key, e_rr, "%llu", (unsigned long long) i) &&
			JsonWriter_keyString(&w, key, e_rr) && JsonWriter_u64(&w, 0, e_rr);
		CharString_free(&key, alloc);
	}

	return ok && (!close || JsonWriter_endObject(&w, e_rr));
}

//The 18-member object with two duplicate pairs: objectDoc's 15 members, then a named twice and 9 named a
// second time. The second a comes first in the text but sorts last, so the refusal names that byte, not the 9's.

static Bool duplicateObject(CharString *out, Bool escaped, U64 *duplicateAt, const Allocator *alloc, Error *e_rr) {
	Bool ok = objectDoc(out, 15, false, alloc, e_rr) && CharString_appendFormat(alloc, out, e_rr, ",\"a\":0,");
	*duplicateAt = CharString_length(*out);
	return ok && CharString_appendFormat(alloc, out, e_rr, escaped ? "\"\\u0061\":0,\"9\":0}" : "\"a\":0,\"9\":0}");
}

//The tree refuses and leaves doc empty

static void refusedDoc(Test *t, const C8 *name, CharString text, U32 subId, U64 offset) {

	JsonReadOptions options = {};
	JsonDoc doc = {};
	Error err = Error_none();
	refused(t, name, !JsonDoc_read(text, &options, 64, t->alloc, &doc, &err) && doc.values.length == 0,
		&err, EGenericError_InvalidParameter, 0, subId, offset
	);
}

//A String value whose text is exactly this

static Bool isText(const JsonValue *value, const C8 *text) {
	return value != NULL && value->type == EJsonType_String &&
		CharString_equalsCString(&value->string, text, EStringCase_Sensitive);
}

//Reads with the options this test does not care about, so a row's assert stays short

static Bool readDoc(CharString text, U64 maxValues, const Allocator *alloc, JsonDoc *doc, Error *e_rr) {
	JsonReadOptions options = {};
	return JsonDoc_read(text, &options, maxValues, alloc, doc, e_rr);
}

//One argument row of JsonDoc_read: reads "[1]" with the arguments as given and checks the error they earn

static void refusedArg(Test *t, const C8 *name, const JsonReadOptions *options, U64 maxValues, const Allocator *alloc,
	JsonDoc *doc, EGenericError genericError, U32 paramId
) {

	Error err = Error_none();
	refused(t, name, !JsonDoc_read(CharString_createRefCStrConst("[1]"), options, maxValues, alloc, doc, &err), &err,
		genericError, paramId, 0, 0
	);
}

//One refusal row of JsonDoc_hex: err is reset here, so the row below only names what it expects

static void refusedHex(Test *t, const C8 *name, const JsonValue *value, Buffer out, U64 *length, Error *err,
	U32 subId, U64 offset
) {
	*err = Error_none();
	refused(t, name, !JsonDoc_hex(value, out, length, err), err, EGenericError_InvalidParameter, 0, subId, offset);
}

extern "C" void Test_jsonTree(oxc::c::Test *t) {

	Test_setModule(t, "JsonTree");

	//A document with every kind of value, reached through the tree's own walks, the walks a value cannot
	// answer included

	{
		static const C8 walkText[] =
			"{\"name\":\"hi\",\"age\":30,\"tags\":[\"a\",\"b\"],\"ok\":true,\"no\":false,\"gone\":null,"
			"\"big\":18446744073709551615}";
		CharString text = CharString_createRefCStrConst(walkText);
		JsonDoc doc = {};
		Error err = Error_none();
		Test_assert(t, "reads", readDoc(text, 16, t->alloc, &doc, &err));
		const JsonValue *root = JsonDoc_root(&doc);
		const JsonValue *name = JsonDoc_member(&doc, root, "name");
		const JsonValue *age = JsonDoc_member(&doc, root, "age");
		const JsonValue *tags = JsonDoc_member(&doc, root, "tags");
		const JsonValue *tag0 = tags != NULL ? JsonDoc_first(&doc, tags) : NULL;
		const JsonValue *tag1 = tag0 != NULL ? JsonDoc_next(&doc, tag0) : NULL;
		const JsonValue *ok = JsonDoc_member(&doc, root, "ok");
		const JsonValue *no = JsonDoc_member(&doc, root, "no");
		const JsonValue *gone = JsonDoc_member(&doc, root, "gone");
		const JsonValue *big = JsonDoc_member(&doc, root, "big");
		const CharString raw = age != NULL ? JsonDoc_raw(text, age) : CharString_createNull();
		Test_assert(t, "root object of seven", root != NULL && root->type == EJsonType_Object && root->count == 7);
		Test_assert(t, "name text and key", isText(name, "hi") && name->hasKey);
		Test_assert(t, "age whole", age != NULL && age->type == EJsonType_Number && age->isWhole && age->whole == 30);
		Test_assert(t, "tags array walked", tags != NULL && tags->type == EJsonType_Array && tags->count == 2);
		Test_assert(t, "tags first and next", isText(tag0, "a") && tag1 != NULL);
		Test_assert(t, "tags end", tag1 != NULL && JsonDoc_next(&doc, tag1) == NULL);
		Test_assert(t, "ok true and no false", ok != NULL && ok->boolean && no != NULL && !no->boolean);
		Test_assert(t, "gone null", gone != NULL && gone->type == EJsonType_Null);
		Test_assert(t, "no missing member", JsonDoc_member(&doc, root, "missing") == NULL);
		Test_assert(t, "big unsigned", big != NULL && big->isUnsigned && big->u64 == U64_MAX);
		Test_assert(t, "a string is not NUL-terminated",
			tag0 != NULL && CharString_length(tag0->string) == 1 && tag0->string.ptr[1] != 0
		);

		Test_assert(t, "raw text", CharString_equalsCString(&raw, "30", EStringCase_Sensitive));
		Test_assert(t, "no first on a scalar", JsonDoc_first(&doc, name) == NULL);
		Test_assert(t, "no member on an array", JsonDoc_member(&doc, tags, "a") == NULL);
		Test_assert(t, "no raw outside", CharString_length(JsonDoc_raw(CharString_createRefCStrConst("x"), name)) == 0);
		Test_assert(t, "no first without a doc", JsonDoc_first(NULL, root) == NULL);
		Test_assert(t, "no next without a child", JsonDoc_next(&doc, NULL) == NULL);
		Test_assert(t, "no member without a key", JsonDoc_member(&doc, root, NULL) == NULL);
		Test_assert(t, "no raw without a value", CharString_length(JsonDoc_raw(text, NULL)) == 0);
		JsonDoc_free(&doc, t->alloc);
	}

	//Every refusal the tree itself or the reader underneath it produces

	static const RefusalRow refusals[] = {
		{"no text at all", "", EJsonReadError_TextEnds, 0},
		{"a value that is not a value", "@", EJsonReadError_ValueStart, 0},
		{"a member named twice", "{\"a\":1,\"a\":2}", EJsonTreeError_DuplicateKey, 7},
		{"the same member named twice with an escape", "{\"a\":\"b\",\"\\u0061\":2}", EJsonTreeError_DuplicateKey, 9}
	};

	for(U64 i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i)
		refusedDoc(t, refusals[i].name, CharString_createRefCStrConst(refusals[i].text), refusals[i].subId, refusals[i].offset);

	//Past the 16 members the tree compares linearly, so duplicates are caught by sorting the names once

	{
		CharString plain = CharString_createNull();
		CharString escaped = CharString_createNull();
		CharString distinct = CharString_createNull();
		U64 plainAt = 0;
		U64 escapedAt = 0;
		TrackedAlloc tracked;
		Allocator alloc = trackedAllocator(&tracked, &BasicAllocator_instance, U64_MAX);
		JsonDoc doc = {};
		Error err = Error_none();
		Test_assert(t, "a plain duplicate built", duplicateObject(&plain, false, &plainAt, t->alloc, &err));
		Test_assert(t, "an escaped duplicate built", duplicateObject(&escaped, true, &escapedAt, t->alloc, &err));
		Test_assert(t, "18 distinct members built", objectDoc(&distinct, 18, true, t->alloc, &err));
		refusedDoc(t, "the duplicate that comes first in the text", plain, EJsonTreeError_DuplicateKey, plainAt);

		//The escaped second name is raw text: the writer escapes the backslash of a name away
		refusedDoc(t, "that duplicate spelled with an escape", escaped, EJsonTreeError_DuplicateKey, escapedAt);
		readDoc(distinct, 32, &alloc, &doc, &err);
		Test_assert(t, "the distinct object holds 18 members", JsonDoc_root(&doc) != NULL && JsonDoc_root(&doc)->count == 18);
		JsonDoc_free(&doc, &alloc);
		CharString_free(&plain, t->alloc);
		CharString_free(&escaped, t->alloc);
		CharString_free(&distinct, t->alloc);
	}

	{
		CharString sixteen = CharString_createNull();
		CharString seventeen = CharString_createNull();
		Error err = Error_none();
		Test_assert(t, "a 16th member named twice built", objectDoc(&sixteen, 15, false, t->alloc, &err) &&
			CharString_appendFormat(t->alloc, &sixteen, &err, ",\"0\":0}")
		);

		Test_assert(t, "a 17th member named twice built", objectDoc(&seventeen, 16, false, t->alloc, &err) &&
			CharString_appendFormat(t->alloc, &seventeen, &err, ",\"0\":0}")
		);

		refusedDoc(t, "a duplicate on the 16th member", sixteen, EJsonTreeError_DuplicateKey, CharString_length(sixteen) - 6);
		refusedDoc(t, "a duplicate on the 17th member", seventeen, EJsonTreeError_DuplicateKey,
			CharString_length(seventeen) - 6
		);

		CharString_free(&sixteen, t->alloc);
		CharString_free(&seventeen, t->alloc);
	}

	//The arguments are checked before anything is read, and an empty document has no root

	{
		JsonDoc doc = {};
		JsonReadOptions options = {};
		const CharString text = CharString_createRefCStrConst("[1]");
		Error err = Error_none();
		Test_assert(t, "an empty doc has no root", JsonDoc_root(&doc) == NULL);
		refusedArg(t, "NULL options", NULL, 8, t->alloc, &doc, EGenericError_NullPointer, 1);
		refusedArg(t, "NULL alloc", &options, 8, NULL, &doc, EGenericError_NullPointer, 3);
		refusedArg(t, "NULL doc", &options, 8, t->alloc, NULL, EGenericError_NullPointer, 4);
		err = Error_none();
		refusedBounds(t, "maxValues 0", !JsonDoc_read(text, &options, 0, t->alloc, &doc, &err), &err, 2, 1, 0);
		Test_assert(t, "reads so a second read is not empty", JsonDoc_read(text, &options, 8, t->alloc, &doc, &err));
		refusedArg(t, "a non-empty doc", &options, 8, t->alloc, &doc, EGenericError_InvalidOperation, 0);
		JsonDoc_free(&doc, t->alloc);
	}

	//A thousand values is one allocation; past maxValues the count pass refuses before it allocates

	{
		CharString text = CharString_createNull();
		Error err = Error_none();
		Test_assert(t, "999 members built", objectDoc(&text, 999, true, t->alloc, &err));
		TrackedAlloc tracked;
		Allocator alloc = trackedAllocator(&tracked, &BasicAllocator_instance, U64_MAX);
		JsonDoc doc = {};
		Bool many = readDoc(text, 1000, &alloc, &doc, &err);
		Test_assert(t, "a thousand values read in one allocation", many && tracked.count == 1);
		Test_assert(t, "the object holds all 999 members", JsonDoc_root(&doc) != NULL && JsonDoc_root(&doc)->count == 999);
		JsonDoc_free(&doc, &alloc);
		alloc = trackedAllocator(&tracked, &BasicAllocator_instance, 0);
		err = Error_none();
		Bool oom = !readDoc(text, 1000, &alloc, &doc, &err);
		Test_assert(t, "the failed allocation reads as out of memory", oom && err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "the failed allocation leaves the doc empty", doc.values.length == 0);
		alloc = trackedAllocator(&tracked, &BasicAllocator_instance, U64_MAX);
		err = Error_none();
		Bool over = !readDoc(CharString_createRefCStrConst("[1,2,3]"), 2, &alloc, &doc, &err);
		Test_assert(t, "past maxValues nothing is allocated", over && tracked.count == 0);
		refusedBounds(t, "past maxValues the count is over the bound", over, &err, 2, 3, 2);
		CharString_free(&text, t->alloc);
	}

	//JsonDoc_hex decodes a String value written as hex bytes; every refusal names its own reason

	{
		static const C8 hexText[] =
			"{\"good\":\"48656c6c6f\",\"odd\":\"486\",\"bad\":\"4g\",\"num\":1,\"longer\":\"48656c6c6f21\"}";
		CharString text = CharString_createRefCStrConst(hexText);
		JsonDoc doc = {};
		Error err = Error_none();
		Test_assert(t, "reads the hex doc", readDoc(text, 8, t->alloc, &doc, &err));
		const JsonValue *root = JsonDoc_root(&doc);
		const JsonValue *good = JsonDoc_member(&doc, root, "good");
		const JsonValue *odd = JsonDoc_member(&doc, root, "odd");
		const JsonValue *bad = JsonDoc_member(&doc, root, "bad");
		const JsonValue *num = JsonDoc_member(&doc, root, "num");
		const JsonValue *longer = JsonDoc_member(&doc, root, "longer");
		const Buffer hello = Buffer_createRefConst("Hello", 5);
		Buffer out = {};
		U64 length = 0;
		Test_assert(t, "out made", Buffer_createEmptyBytes(5, t->alloc, &out, &err));
		Test_assert(t, "decodes", JsonDoc_hex(good, out, &length, &err) && length == 5 && Buffer_eq(out, hello));
		Test_assert(t, "decodes with no length out", JsonDoc_hex(good, out, NULL, &err));
		out.ptrNonConst[0] = 0xAA;
		err = Error_none();
		refused(t, "no value at all", !JsonDoc_hex(NULL, out, &length, &err), &err, EGenericError_NullPointer, 0, 0, 0);
		refusedHex(t, "an odd number of characters", odd, out, &length, &err, EJsonTreeError_HexOdd, odd ? odd->start : 0);
		refusedHex(t, "a non-hex character", bad, out, &length, &err, EJsonTreeError_HexChar, bad ? bad->start : 0);
		refusedHex(t, "a value that is no string", num, out, &length, &err, EJsonTreeError_NotAString, num ? num->start : 0);
		refused(t, "a const out", !JsonDoc_hex(good, hello, &length, &err), &err, EGenericError_ConstData, 1, 0, 0);
		err = Error_none();
		refusedBounds(t, "out too small", !JsonDoc_hex(longer, out, &length, &err), &err, 1, 6, 5);
		Test_assert(t, "a refusal writes nothing", out.ptr[0] == 0xAA);
		Buffer_free(&out, t->alloc);
		JsonDoc_free(&doc, t->alloc);
	}

	//A long string reads in one allocation: the size is the layout (values, offsets and decoded bytes) plus a
	// scratch region only as large as the longest string the reader had to unescape, so the plain one has none

	{
		CharString plain = CharString_createNull();
		CharString escaped = CharString_createNull();
		Error err = Error_none();
		CharString_appendFormat(t->alloc, &plain, &err, "\"");
		CharString_resize(&plain, 100001, 'a', t->alloc, &err);
		CharString_appendFormat(t->alloc, &plain, &err, "\"");
		CharString_appendFormat(t->alloc, &escaped, &err, "[\"\\u0000");
		CharString_resize(&escaped, 4209, 'a', t->alloc, &err);
		CharString_appendFormat(t->alloc, &escaped, &err, "\\n\"]");
		JsonReadOptions options = { .zeroBytes = true };
		TrackedAlloc tracked;
		Allocator alloc = trackedAllocator(&tracked, &BasicAllocator_instance, U64_MAX);
		JsonDoc doc = {};
		Bool ok = JsonDoc_read(plain, &options, 4, &alloc, &doc, &err);
		const JsonValue *root = JsonDoc_root(&doc);
		Test_assert(t, "100000 characters read in one allocation",
			ok && root != NULL && root->type == EJsonType_String && tracked.count == 1
		);

		Test_assert(t, "the plain string is whole", root != NULL && CharString_length(root->string) == 100000);
		Test_assert(t, "no scratch for a string with no escapes", tracked.bytes == sizeof(JsonValue) + sizeof(U32) + 100002);
		JsonDoc_free(&doc, &alloc);
		alloc = trackedAllocator(&tracked, &BasicAllocator_instance, U64_MAX);
		ok = JsonDoc_read(escaped, &options, 4, &alloc, &doc, &err);
		const JsonValue *str = JsonDoc_first(&doc, JsonDoc_root(&doc));
		Test_assert(t, "the escaped string reads with the nul kept", ok && str != NULL && str->string.ptr[0] == 0);
		Test_assert(t, "the escaped string length", str != NULL && CharString_length(str->string) == 4203);
		Test_assert(t, "the escaped layout plus its scratch",
			tracked.bytes == 2 * (sizeof(JsonValue) + sizeof(U32)) + 4203 + 4211
		);

		Test_assert(t, "the escaped bytes at the tail",
			str != NULL && str->string.ptr[4201] == 'a' && str->string.ptr[4202] == '\n'
		);

		JsonDoc_free(&doc, &alloc);
		CharString_free(&plain, t->alloc);
		CharString_free(&escaped, t->alloc);
	}
}
