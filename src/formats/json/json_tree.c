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

//formats/json/json_tree.c

#include "formats/json/json_tree.h"
#include "json_internal.h"
#include "types/base/c8.h"
#include "types/base/constants.h"
#include "types/base/string_read.h"
#include "types/container/buffer.h"
#include "types/container/list_impl.h"

TListImpl(JsonValue);

typedef struct JsonDocFrame {
	U32 value;
	U32 last;
} JsonDocFrame;

static const C8 *const JsonDoc_duplicateKeyStr = "JsonDoc_read()::the object names the same member twice";

static void JsonDoc_copyText(Buffer strings, U64 *copyAt, CharString text, CharString *out) {

	const U64 len = CharString_length(text);

	if(len)
		Buffer_memcpy(Buffer_createRef(strings.ptrNonConst + *copyAt, len), CharString_bufferConst(text));

	*out = (CharString) {
		.ptr = (const C8 *) (strings.ptrNonConst + *copyAt),
		.lenAndNullTerminated = len,
		.capacityAndRefInfo = U64_MAX
	};

	*copyAt += len;
}

//Orders two member indices by name and then by place in the text

static ECompareResult JsonDoc_indexCmp(const void *aRaw, const void *bRaw, void *context) {

	const JsonValue *values = context;
	const U32 a = *(const U32 *) aRaw;
	const U32 b = *(const U32 *) bRaw;

	const ECompareResult byKey = CharString_compareSensitive(&values[a].key, &values[b].key);

	if(byKey != ECompareResult_Eq)
		return byKey;

	if(values[a].keyStart < values[b].keyStart)
		return ECompareResult_Lt;

	return values[a].keyStart > values[b].keyStart ? ECompareResult_Gt : ECompareResult_Eq;
}

//At the close of an object with more than 16 members: sorted names, and the earliest byte where a name repeats

static Bool JsonDoc_checkDuplicates(
	JsonValue *values,
	const JsonValue *object,
	U32 *indices,
	Error *e_rr
) {

	U64 count = 0;
	U32 child = object->first;

	while(child != U32_MAX) {
		indices[count++] = child;
		child = values[child].next;
	}

	GenericList list = (GenericList) { 0 };

	if(!GenericList_createRef(indices, count, sizeof(U32), &list, e_rr))
		return false;

	GenericList_sortCustom(list, JsonDoc_indexCmp, values);

	U32 duplicateAt = U32_MAX;

	for(U64 i = 1; i < count; ++i) {

		const U32 a = indices[i - 1];
		const U32 b = indices[i];

		if(CharString_equalsString(&values[a].key, &values[b].key, EStringCase_Sensitive)) {
			const U32 later = values[a].keyStart >= values[b].keyStart ? values[a].keyStart : values[b].keyStart;

			if(later < duplicateAt)
				duplicateAt = later;
		}
	}

	if(duplicateAt != U32_MAX)
		return Json_refuse(duplicateAt, (U32) EJsonTreeError_DuplicateKey, JsonDoc_duplicateKeyStr, e_rr);

	return true;
}

static Bool JsonDoc_count(
	CharString text,
	const JsonReadOptions *options,
	U64 maxValues,
	U64 *valueCount,
	U64 *bytesNeeded,
	U64 *longest,
	Error *e_rr
) {

	Bool s_uccess = true;
	JsonReadOptions countOptions = *options;
	countOptions.scratch = NULL;
	countOptions.scratchLength = 0;

	JsonReader reader = JsonReader_create(text, &countOptions);
	JsonToken token;

	*valueCount = 0;
	*bytesNeeded = 0;
	*longest = 0;

	for(;;) {

		gotoIfError3(clean, JsonReader_next(&reader, &token, e_rr));

		if(token.type == EJsonTokenType_End)
			break;

		if(token.type == EJsonTokenType_Number)
			*bytesNeeded += token.end - token.start;

		else if(token.type == EJsonTokenType_String || token.type == EJsonTokenType_Key) {

			*bytesNeeded += token.end - token.start;

			//Only a string the reader unescaped into a scratch needs one: the rest are refs into the text

			if(!token.text.ptr && CharString_length(token.text) > *longest)
				*longest = CharString_length(token.text);
		}

		//Every token but a Key and a closing bracket is one value; the cap is checked here

		if (
			token.type != EJsonTokenType_Key &&
			token.type != EJsonTokenType_EndObject &&
			token.type != EJsonTokenType_EndArray
		) {

			if(*valueCount == maxValues)
				retError(clean, Error_outOfBounds(
					2, *valueCount + 1, maxValues, "JsonDoc_read()::the text holds more values than maxValues allows"
				));

			++*valueCount;
		}
	}

clean:
	return s_uccess;
}

//The fill pass: the reader runs again, with its scratch in the allocation the count pass sized

static Bool JsonDoc_fill(
	CharString text,
	const JsonReadOptions *options,
	Buffer strings,
	U64 scratchLength,
	U64 valueCount,
	JsonDoc *doc,
	Error *e_rr
) {

	const U64 valuesLength = valueCount * sizeof(JsonValue);
	const U64 indicesLength = valueCount * sizeof(U32);

	JsonReadOptions fillOptions = *options;
	fillOptions.scratch = (C8 *) strings.ptrNonConst + valuesLength + indicesLength;
	fillOptions.scratchLength = scratchLength;

	JsonReader reader = JsonReader_create(text, &fillOptions);
	JsonValue *values = (JsonValue *) strings.ptrNonConst;
	U32 *indices = (U32 *) (strings.ptrNonConst + valuesLength);

	JsonDocFrame frames[JSON_READER_MAX_DEPTH];
	U32 depth = 0;
	U64 written = 0;
	U64 copyAt = valuesLength + indicesLength + scratchLength;
	CharString pendingKey = (CharString) { 0 };
	U32 pendingKeyStart = 0;
	Bool pendingHasKey = false;

	for(;;) {

		JsonToken token;

		if(!JsonReader_next(&reader, &token, e_rr))
			return false;

		if(token.type == EJsonTokenType_End)
			break;

		if(token.type == EJsonTokenType_Key) {

			const JsonValue *parent = &values[frames[depth - 1].value];

			if(parent->count < 16) {

				U32 child = parent->first;

				while(child != U32_MAX) {
					if(CharString_equalsString(&values[child].key, &token.text, EStringCase_Sensitive))
						return Json_refuse(token.start, (U32) EJsonTreeError_DuplicateKey, JsonDoc_duplicateKeyStr, e_rr);
					child = values[child].next;
				}
			}

			JsonDoc_copyText(strings, &copyAt, token.text, &pendingKey);
			pendingKeyStart = (U32) token.start;
			pendingHasKey = true;
			continue;
		}

		if(token.type == EJsonTokenType_EndObject || token.type == EJsonTokenType_EndArray) {

			JsonValue *container = &values[frames[depth - 1].value];

			if (
				token.type == EJsonTokenType_EndObject && container->count > 16 &&
				!JsonDoc_checkDuplicates(values, container, indices, e_rr)
			)
				return false;

			container->end = (U32) token.end;
			--depth;
			continue;
		}

		JsonValue value = (JsonValue) { .first = U32_MAX, .next = U32_MAX };
		value.start = (U32) token.start;
		value.end = (U32) token.end;

		switch(token.type) {

			case EJsonTokenType_String:
				value.type = EJsonType_String;
				JsonDoc_copyText(strings, &copyAt, token.text, &value.string);
				break;

			case EJsonTokenType_Number:
				value.type = EJsonType_Number;
				JsonDoc_copyText(strings, &copyAt, token.text, &value.string);
				value.isWhole = token.isWhole;
				value.isUnsigned = token.isUnsigned;
				value.whole = token.whole;
				value.u64 = token.u64;
				value.number = token.number;
				break;

			case EJsonTokenType_Bool:
				value.type = EJsonType_Bool;
				value.boolean = token.boolean;
				break;

			case EJsonTokenType_BeginObject:
				value.type = EJsonType_Object;
				break;

			case EJsonTokenType_BeginArray:
				value.type = EJsonType_Array;
				break;

			case EJsonTokenType_Null:
				value.type = EJsonType_Null;
				break;

			default: break;
		}

		if(pendingHasKey) {

			value.key = pendingKey;
			value.keyStart = pendingKeyStart;
			value.hasKey = true;
			pendingHasKey = false;
		}

		const U32 index = (U32) written;
		values[index] = value;
		++written;

		if(depth > 0) {

			JsonDocFrame *fr = &frames[depth - 1];
			JsonValue *parent = &values[fr->value];

			if(fr->last == U32_MAX)
				parent->first = index;
			else values[fr->last].next = index;

			fr->last = index;
			++parent->count;
		}

		if(token.type == EJsonTokenType_BeginObject || token.type == EJsonTokenType_BeginArray) {
			frames[depth].value = index;
			frames[depth].last = U32_MAX;
			++depth;
		}
	}

	return ListJsonValue_createRef(values, written, &doc->values, e_rr);
}

Bool JsonDoc_read(
	CharString text,
	const JsonReadOptions *options,
	U64 maxValues,
	const Allocator *alloc,
	JsonDoc *doc,
	Error *e_rr
) {

	Bool s_uccess = true;
	const U64 textLength = CharString_length(text);

	if(!options)
		retError(clean, Error_nullPointer(1, "JsonDoc_read()::options is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(3, "JsonDoc_read()::alloc is required"));

	if(!doc)
		retError(clean, Error_nullPointer(4, "JsonDoc_read()::doc is required"));

	if(doc->values.length != 0 || doc->data.ptr != NULL)
		retError(clean, Error_invalidOperation(0, "JsonDoc_read()::doc isn't empty, might indicate memleak"));

	if(!maxValues)
		retError(clean, Error_outOfBounds(2, 1, maxValues, "JsonDoc_read()::maxValues must allow at least one value"));

	//A value's start and end are U32

	if(textLength >= U32_MAX)
		retError(clean, Error_outOfBounds(0, textLength, U32_MAX, "JsonDoc_read()::the text is too long for a tree"));

	U64 valueCount = 0;
	U64 bytesNeeded = 0;
	U64 scratchLength = 0;

	gotoIfError3(clean, JsonDoc_count(text, options, maxValues, &valueCount, &bytesNeeded, &scratchLength, e_rr));

	//The one allocation: the JsonValues, the U32 sort indices, the scratch and the copy region

	const U64 stringsLength = valueCount * (sizeof(JsonValue) + sizeof(U32)) + scratchLength + bytesNeeded;

	gotoIfError3(clean, Buffer_createEmptyBytes(stringsLength, alloc, &doc->data, e_rr));

	if(!JsonDoc_fill(text, options, doc->data, scratchLength, valueCount, doc, e_rr)) {
		JsonDoc_free(doc, alloc);
		s_uccess = false;
		goto clean;
	}

clean:
	return s_uccess;
}

//Frees everything the document took and leaves doc empty

void JsonDoc_free(JsonDoc *doc, const Allocator *alloc) {

	if(!doc)
		return;

	ListJsonValue_free(&doc->values, alloc);
	Buffer_free(&doc->data, alloc);

	*doc = (JsonDoc) { 0 };
}

const JsonValue *JsonDoc_root(const JsonDoc *doc) {
	if(!doc || doc->values.length == 0)
		return NULL;
	return &doc->values.ptr[0];
}

const JsonValue *JsonDoc_first(const JsonDoc *doc, const JsonValue *value) {
	if(!doc || !value || value->first == U32_MAX)
		return NULL;
	return &doc->values.ptr[value->first];
}

const JsonValue *JsonDoc_next(const JsonDoc *doc, const JsonValue *child) {
	if(!doc || !child || child->next == U32_MAX)
		return NULL;
	return &doc->values.ptr[child->next];
}

const JsonValue *JsonDoc_member(const JsonDoc *doc, const JsonValue *object, const C8 *key) {

	if(!doc || !object || !key || object->type != EJsonType_Object)
		return NULL;

	U32 child = object->first;

	while(child != U32_MAX) {

		const JsonValue *cur = &doc->values.ptr[child];

		if(CharString_equalsCString(&cur->key, key, EStringCase_Sensitive))
			return cur;

		child = cur->next;
	}

	return NULL;
}

//A ref into text, which must still be there

CharString JsonDoc_raw(CharString text, const JsonValue *value) {
	if(!value || !text.ptr || value->end > CharString_length(text))
		return CharString_createNull();
	return CharString_createRefSizedConst(text.ptr + value->start, value->end - value->start, false);
}

//Decodes a String value written as hex bytes into out, the counterpart of JsonWriter_hex

Bool JsonDoc_hex(const JsonValue *value, Buffer out, U64 *length, Error *e_rr) {

	Bool s_uccess = true;

	if(!value)
		retError(clean, Error_nullPointer(0, "JsonDoc_hex()::value is required"));

	if(value->type != EJsonType_String)
		return Json_refuse(value->start, (U32) EJsonTreeError_NotAString, "JsonDoc_hex()::the value is no string", e_rr);

	if(Buffer_isConstRef(out))
		retError(clean, Error_constData(1, 0, "JsonDoc_hex()::out has to be writable"));

	const CharString text = value->string;
	const U64 chars = CharString_length(text);

	if(chars % 2 != 0)
		return Json_refuse(
			value->start, (U32) EJsonTreeError_HexOdd, "JsonDoc_hex()::an odd number of characters", e_rr
		);

	if(chars / 2 > Buffer_length(out))
		retError(clean, Error_outOfBounds(1, chars / 2, Buffer_length(out),
			"JsonDoc_hex()::out is too small for the hex bytes"
		));

	for(U64 i = 0; i < chars; i += 2) {

		if(!C8_isHex(text.ptr[i]) || !C8_isHex(text.ptr[i + 1]))
			return Json_refuse(
				value->start, (U32) EJsonTreeError_HexChar, "JsonDoc_hex()::a character that is no hex digit", e_rr
			);
	}

	for(U64 i = 0; i < chars; i += 2)
		out.ptrNonConst[i / 2] = (U8) ((C8_hex(text.ptr[i]) << 4) | C8_hex(text.ptr[i + 1]));

	if(length)
		*length = chars / 2;

clean:
	return s_uccess;
}
