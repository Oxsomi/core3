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

//formats/json/json_reader.h

#pragma once
#include "types/base/string_base.h"
#include "types/base/error.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A pull reader over a CharString: JsonReader_create, then JsonReader_next hands out one JSON token at a
// time, refusing anything RFC 8259 does not allow. It allocates nothing.

enum { JsonReader_maxDepth = 64 };       //Nesting levels, the bound the writer uses
static const U32 JsonReader_numberBytes = 400;   //A bound on the number text handed to the parse buffer; longer is refused

//Every reader refusal, named in the error's errorSubId. The tree's own are EJsonTreeError in json_tree.h.
//paramValue0 holds the byte offset the refusal stopped at

typedef enum EJsonReadError {
	EJsonReadError_ValueStart,
	EJsonReadError_Key,
	EJsonReadError_Separator,
	EJsonReadError_Colon,
	EJsonReadError_TrailingComma,
	EJsonReadError_Unclosed,
	EJsonReadError_StringEnd,
	EJsonReadError_Control,
	EJsonReadError_Escape,
	EJsonReadError_Surrogate,
	EJsonReadError_ZeroByte,
	EJsonReadError_Utf8,
	EJsonReadError_Word,
	EJsonReadError_Number,
	EJsonReadError_NumberRange,
	EJsonReadError_NumberLength,
	EJsonReadError_AfterValue,
	EJsonReadError_TextEnds,
	EJsonReadError_Count
} EJsonReadError;

//A NULL scratch counts escapes without writing them, so a pass over the text can size one before filling it

typedef struct JsonReadOptions {
	C8 *scratch;                    //Where unescaped strings land
	U64 scratchLength;
	Bool zeroBytes;                 //Allow \u0000 in strings
	Bool anyNumber;                 //Read a number no F64 holds as 0 instead of refusing
	U8 padding[6];
} JsonReadOptions;

//start and end are byte offsets in the text, the token's own bytes included

typedef struct JsonToken {

	U8 type;                        //EJsonTokenType
	U8 padding[7];
	U64 start;
	U64 end;
	CharString text;                //String, Key or Number bytes; empty for the rest
	Bool isWhole;                   //Number: the text is an integer that fits exactly
	Bool isUnsigned;                //Number: the value fits U64 but not I64, so u64 holds it
	U8 padding2[6];
	I64 whole;
	U64 u64;
	F64 number;
	Bool boolean;
	U8 padding3[7];

} JsonToken;

//The token kinds JsonReader_next hands out

typedef enum EJsonTokenType {
	EJsonTokenType_End,
	EJsonTokenType_BeginObject,
	EJsonTokenType_EndObject,
	EJsonTokenType_BeginArray,
	EJsonTokenType_EndArray,
	EJsonTokenType_Key,
	EJsonTokenType_String,
	EJsonTokenType_Number,
	EJsonTokenType_Bool,
	EJsonTokenType_Null,
	EJsonTokenType_Count
} EJsonTokenType;

typedef struct JsonReader {

	const C8 *text;
	U64 length;
	U64 at;
	const JsonReadOptions *options;
	U8 phase;                       //EJsonReaderPhase, kept in json_reader.c
	U8 depth;                       //Open arrays and objects, at most JsonReader_maxDepth
	Bool done;                      //End has been handed out
	Bool refused;                   //A refusal happened; every later JsonReader_next is refused
	U8 padding[4];
	U64 stackLow;                   //Two bits per open level below 32: an object, and no item yet
	U64 stackHigh;                  //The same two bits for levels 32 through 63

} JsonReader;

//A reader over text with the caller's options, which must outlive it; a leading UTF-8 BOM (EF BB BF) is skipped

JsonReader JsonReader_create(CharString text, const JsonReadOptions *options);

//Hands out the next token, or refuses: false with *e_rr set and token untouched; after End every call hands out
// End again. After a refusal the reader is poisoned: only a new JsonReader_create reads the text again.

Bool JsonReader_next(JsonReader *reader, JsonToken *token, Error *e_rr);

//The 1-based line and column of offset: a CR LF pair is one line ending, columns count bytes. False when text
// is NULL, offset is past its end, or line or column is NULL.

Bool JsonReader_position(CharString text, U64 offset, U64 *line, U64 *column);

#ifdef __cplusplus
	}
#endif
