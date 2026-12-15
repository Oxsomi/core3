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

//formats/json/json_tree.h

#pragma once
#include "formats/json/json_reader.h"
#include "types/container/list.h"
#include "types/container/buffer.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A small tree on top of the pull reader: JsonDoc_read turns a whole text into JsonValues in one allocation

//The tree's own refusals, named in the error's errorSubId, past the reader's; the reader's are EJsonReadError

typedef enum EJsonTreeError {
	EJsonTreeError_DuplicateKey = EJsonReadError_Count,
	EJsonTreeError_NotAString,
	EJsonTreeError_HexOdd,
	EJsonTreeError_HexChar
} EJsonTreeError;

typedef enum EJsonType {
	EJsonType_Null,
	EJsonType_Bool,
	EJsonType_Number,
	EJsonType_String,
	EJsonType_Array,
	EJsonType_Object,
	EJsonType_Count
} EJsonType;

//A value; U32_MAX in first and next is no child; string and key are refs into the document's one buffer and are
// not NUL-terminated; whole and u64 hold a number's exact integer when isWhole

typedef struct JsonValue {

	U8 type;                           //EJsonType
	Bool boolean;
	Bool isWhole;
	Bool isUnsigned;
	Bool hasKey;
	U8 padding[3];
	F64 number;
	I64 whole;
	U64 u64;
	CharString string;
	CharString key;
	U32 first;
	U32 count;
	U32 next;
	U32 start;
	U32 end;
	U32 keyStart;

} JsonValue;

TList(JsonValue);

//values.ptr[0] is the text's value, the root

typedef struct JsonDoc {
	ListJsonValue values;
	Buffer data;
} JsonDoc;

//Reads text (at most 2^32 - 2 bytes) into *doc, which must be empty; maxValues bounds the number of values
// and refuses 0; a refused text leaves *doc empty; options->scratch is ignored, the tree sizes its own

Bool JsonDoc_read(
	CharString text,
	const JsonReadOptions *options,
	U64 maxValues,
	const Allocator *alloc,
	JsonDoc *doc,
	Error *e_rr
);

void JsonDoc_free(JsonDoc *doc, const Allocator *alloc);

//The root; NULL for an empty JsonDoc

const JsonValue *JsonDoc_root(const JsonDoc *doc);

//The children of an array or object in the order of the text; NULL at the end and for a value without children

const JsonValue *JsonDoc_first(const JsonDoc *doc, const JsonValue *value);
const JsonValue *JsonDoc_next(const JsonDoc *doc, const JsonValue *child);

//The member of an object with that name; NULL when object is no object or has no such member; walked linearly

const JsonValue *JsonDoc_member(const JsonDoc *doc, const JsonValue *object, const C8 *key);

//The value's own text in the text it was read from, which must still be there

CharString JsonDoc_raw(CharString text, const JsonValue *value);

//Decodes a String value written as hex bytes (the counterpart of JsonWriter_hex) into out: two characters
// per byte, any case, no 0x. *length is the bytes written; out must hold half the characters or nothing is written

Bool JsonDoc_hex(const JsonValue *value, Buffer out, U64 *length, Error *e_rr);

#ifdef __cplusplus
	}
#endif
