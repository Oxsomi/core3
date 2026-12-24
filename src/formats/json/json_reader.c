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

//formats/json/json_reader.c

#include "formats/json/json_reader.h"
#include "json_internal.h"
#include "types/base/c8.h"
#include "types/base/constants.h"
#include "types/base/unicode.h"
#include "types/base/string_read.h"
#include "types/container/buffer.h"
#include "types/container/string_unicode.h"

//What JsonReader_next expects at the byte it looks at

typedef enum EJsonReaderPhase {
	EJsonReaderPhase_Root,
	EJsonReaderPhase_Item,
	EJsonReaderPhase_AfterValue,
	EJsonReaderPhase_Key,
	EJsonReaderPhase_Value,
	EJsonReaderPhase_RootDone
} EJsonReaderPhase;

static const C8 *JsonReader_errorStrs[EJsonReadError_Count] = {
	[EJsonReadError_ValueStart] = "JsonReader_next()::a character no JSON value starts with sits where a value is due",
	[EJsonReadError_Key] = "JsonReader_next()::an object member needs a name in quotes",
	[EJsonReadError_Separator] = "JsonReader_next()::a comma or the closing bracket is due",
	[EJsonReadError_Colon] = "JsonReader_next()::a member's name needs a colon after it",
	[EJsonReadError_TrailingComma] = "JsonReader_next()::a comma sits before a closing bracket",
	[EJsonReadError_Unclosed] = "JsonReader_next()::the text ends with a container open",
	[EJsonReadError_StringEnd] = "JsonReader_next()::a string ends before its closing quote",
	[EJsonReadError_Control] = "JsonReader_next()::a control character sits raw in a string",
	[EJsonReadError_Escape] = "JsonReader_next()::an incomplete or unknown backslash escape",
	[EJsonReadError_Surrogate] = "JsonReader_next()::a lone or misordered surrogate escape",
	[EJsonReadError_ZeroByte] = "JsonReader_next()::a NUL byte in a string, without the zeroBytes option",
	[EJsonReadError_Utf8] = "JsonReader_next()::bytes in a string that are not valid UTF-8",
	[EJsonReadError_Word] = "JsonReader_next()::a misspelled true, false or null",
	[EJsonReadError_Number] = "JsonReader_next()::a number that breaks JSON's grammar",
	[EJsonReadError_NumberRange] = "JsonReader_next()::a number an F64 cannot hold, without the anyNumber option",
	[EJsonReadError_NumberLength] = "JsonReader_next()::a number longer than JsonReader_numberBytes bytes",
	[EJsonReadError_AfterValue] = "JsonReader_next()::something follows the text's one value",
	[EJsonReadError_TextEnds] = "JsonReader_next()::the text ends where a value is due"
};

static U64 JsonReader_stackWord(const JsonReader *r, U64 level) {
	return level < 32 ? r->stackLow : r->stackHigh;
}

static U64 JsonReader_stackShift(U64 level) {
	return (level < 32 ? level : level - 32) * 2;
}

static Bool JsonReader_isObject(const JsonReader *r, U64 level) {
	return JsonReader_stackWord(r, level) >> JsonReader_stackShift(level) & 1;
}

static Bool JsonReader_isEmpty(const JsonReader *r, U64 level) {
	return JsonReader_stackWord(r, level) >> (JsonReader_stackShift(level) + 1) & 1;
}

static void JsonReader_setNotEmpty(JsonReader *r, U64 level) {

	const U64 shift = JsonReader_stackShift(level);
	const U64 mask = ~((U64) 1 << (shift + 1));

	if(level < 32)
		r->stackLow &= mask;
	else r->stackHigh &= mask;
}

static Bool JsonReader_push(JsonReader *r, Bool object, Error *e_rr) {

	Bool s_uccess = true;

	if(r->depth >= JsonReader_maxDepth)
		retError(clean, Error_outOfBounds(
			0, r->depth + 1, JsonReader_maxDepth,
			"JsonReader_next()::the text nests deeper than JsonReader_maxDepth levels"
		));

	const U64 shift = JsonReader_stackShift(r->depth);
	const U64 bits = ((U64) object << shift) | ((U64) 1 << (shift + 1));
	const U64 clear = ~((U64) 3 << shift);

	if(r->depth < 32)
		r->stackLow = (r->stackLow & clear) | bits;
	else r->stackHigh = (r->stackHigh & clear) | bits;

	++r->depth;

clean:
	return s_uccess;
}

static void JsonReader_pop(JsonReader *r) {
	--r->depth;
}

static void JsonReader_skipSpace(JsonReader *r) {
	while(r->at < r->length && C8_isWhitespace(r->text[r->at]))
		++r->at;
}

static Bool JsonReader_refuse(U64 at, EJsonReadError why, Error *e_rr) {
	return Json_refuse(at, (U32) why, JsonReader_errorStrs[why], e_rr);
}

static Bool JsonReader_hex4(JsonReader *r, UnicodeCodePoint *value, Error *e_rr) {

	if(r->length - r->at < 4)
		return JsonReader_refuse(r->at, EJsonReadError_Escape, e_rr);

	UnicodeCodePoint v = 0;

	for(U32 i = 0; i < 4; ++i) {

		const C8 c = r->text[r->at];

		if(!C8_isHex(c))
			return JsonReader_refuse(r->at, EJsonReadError_Escape, e_rr);

		v = v << 4 | C8_hex(c);
		++r->at;
	}

	*value = v;
	return true;
}

static Bool JsonReader_scratchRoom(JsonReader *r, U64 *scratchAt, U64 needed, Error *e_rr) {

	Bool s_uccess = true;

	if(r->options->scratch && *scratchAt + needed > r->options->scratchLength)
		retError(clean, Error_outOfBounds(
			0, *scratchAt + needed, r->options->scratchLength,
			"JsonReader_next()::options.scratch holds no room for the unescaped string"
		));

clean:
	return s_uccess;
}

static Bool JsonReader_putByte(JsonReader *r, U64 *scratchAt, C8 byte, Error *e_rr) {

	if(!JsonReader_scratchRoom(r, scratchAt, 1, e_rr))
		return false;

	if(r->options->scratch)
		r->options->scratch[*scratchAt] = byte;

	++*scratchAt;
	return true;
}

static Bool JsonReader_putCode(JsonReader *r, U64 *scratchAt, UnicodeCodePoint code, Error *e_rr) {

	const U64 needed = UnicodeCodePoint_lengthUTF8(code);

	if(!JsonReader_scratchRoom(r, scratchAt, needed, e_rr))
		return false;

	if(r->options->scratch)
		UnicodeCodePoint_toUTF8(code, r->options->scratch + *scratchAt, r->options->scratchLength - *scratchAt);

	*scratchAt += needed;
	return true;
}

static Bool JsonReader_putRun(JsonReader *r, U64 *scratchAt, U64 start, U64 end, Error *e_rr) {

	const U64 needed = end - start;

	if(!JsonReader_scratchRoom(r, scratchAt, needed, e_rr))
		return false;

	if(r->options->scratch)
		Buffer_memcpy(
			Buffer_createRef(r->options->scratch + *scratchAt, needed),
			Buffer_createRefConst(r->text + start, needed)
		);

	*scratchAt += needed;
	return true;
}

//Buffer_readAsUTF8 refuses 0x7F, though JSON allows it raw, so a run is validated in the stretches between those

static Bool JsonReader_validateRun(const JsonReader *r, U64 start, U64 end, Error *e_rr) {

	U64 i = start;

	while(i < end) {

		U64 stretch = i;

		while(stretch < end && r->text[stretch] != (C8) 0x7F)
			++stretch;

		if(stretch > i && !CharString_isValidUTF8(CharString_createRefSizedConst(r->text + i, stretch - i, false)))
			return JsonReader_refuse(i, EJsonReadError_Utf8, e_rr);

		i = stretch + 1;
	}

	return true;
}

static Bool JsonReader_string(JsonReader *r, CharString *out, Error *e_rr) {

	const U64 body = r->at + 1;   //The first byte of the text, past the opening quote
	U64 run = body;
	U64 scratchAt = 0;
	Bool escaped = false;

	++r->at;

	for(;;) {

		if(r->at >= r->length)
			return JsonReader_refuse(r->at, EJsonReadError_StringEnd, e_rr);

		const C8 c = r->text[r->at];

		if(c == '"') {

			++r->at;

			if(!JsonReader_validateRun(r, run, r->at - 1, e_rr))
				return false;

			if(escaped && !JsonReader_putRun(r, &scratchAt, run, r->at - 1, e_rr))
				return false;

			break;
		}

		if((U8) c < 0x20)
			return JsonReader_refuse(r->at, EJsonReadError_Control, e_rr);

		if(c != '\\') {
			++r->at;
			continue;
		}

		if(!JsonReader_validateRun(r, run, r->at, e_rr))
			return false;

		if(r->length - r->at < 2)
			return JsonReader_refuse(r->at, EJsonReadError_StringEnd, e_rr);

		if(!JsonReader_putRun(r, &scratchAt, run, r->at, e_rr))
			return false;

		escaped = true;

		const C8 e = r->text[r->at + 1];
		r->at += 2;

		C8 simple = 0;
		Bool isU = false;

		switch(e) {

			case '"': simple = '"'; break;
			case '\\': simple = '\\'; break;
			case '/': simple = '/'; break;
			case 'b': simple = '\b'; break;
			case 'f': simple = '\f'; break;
			case 'n': simple = '\n'; break;
			case 'r': simple = '\r'; break;
			case 't': simple = '\t'; break;
			case 'u': isU = true; break;

			default:
				return JsonReader_refuse(r->at - 1, EJsonReadError_Escape, e_rr);
		}

		if(isU) {

			UnicodeCodePoint code = 0;

			if(!JsonReader_hex4(r, &code, e_rr))
				return false;

			//A low surrogate alone is no character; a high one needs the low one right after it

			if(code >= 0xDC00 && code <= 0xDFFF)
				return JsonReader_refuse(r->at, EJsonReadError_Surrogate, e_rr);

			if(code >= 0xD800 && code <= 0xDBFF) {

				UnicodeCodePoint low = 0;

				if(r->length - r->at < 2 || r->text[r->at] != '\\' || r->text[r->at + 1] != 'u')
					return JsonReader_refuse(r->at, EJsonReadError_Surrogate, e_rr);

				r->at += 2;

				if(!JsonReader_hex4(r, &low, e_rr))
					return false;

				if(low < 0xDC00 || low > 0xDFFF)
					return JsonReader_refuse(r->at, EJsonReadError_Surrogate, e_rr);

				code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
			}

			if(!code && !r->options->zeroBytes)
				return JsonReader_refuse(r->at, EJsonReadError_ZeroByte, e_rr);

			if(!JsonReader_putCode(r, &scratchAt, code, e_rr))
				return false;
		}

		else if(!JsonReader_putByte(r, &scratchAt, simple, e_rr))
			return false;

		run = r->at;
	}

	if(!escaped)
		*out = CharString_createRefSizedConst(r->text + body, r->at - body - 1, false);

	else {

		*out = (CharString) {
			.lenAndNullTerminated = scratchAt,
			.ptr = r->options->scratch,
			.capacityAndRefInfo = U64_MAX
		};
	}

	return true;
}

static Bool JsonReader_isDigit(const JsonReader *r) {
	return r->at < r->length && C8_isDec(r->text[r->at]);
}

static Bool JsonReader_number(JsonReader *r, JsonToken *token, Error *e_rr) {

	const U64 first = r->at;
	Bool wholeSyntax = true;

	if(r->text[r->at] == '-')
		++r->at;

	if(!JsonReader_isDigit(r))
		return JsonReader_refuse(r->at, EJsonReadError_Number, e_rr);

	if(r->text[r->at] == '0')
		++r->at;
	else
		while(JsonReader_isDigit(r))
			++r->at;

	const U64 digitsEnd = r->at;

	if(r->at < r->length && r->text[r->at] == '.') {

		++r->at;

		if(!JsonReader_isDigit(r))
			return JsonReader_refuse(r->at, EJsonReadError_Number, e_rr);

		while(JsonReader_isDigit(r))
			++r->at;

		wholeSyntax = false;
	}

	const U64 mantissaEnd = r->at;

	if(r->at < r->length && (r->text[r->at] == 'e' || r->text[r->at] == 'E')) {

		++r->at;

		if(r->at < r->length && (r->text[r->at] == '+' || r->text[r->at] == '-'))
			++r->at;

		if(!JsonReader_isDigit(r))
			return JsonReader_refuse(r->at, EJsonReadError_Number, e_rr);

		while(JsonReader_isDigit(r))
			++r->at;

		wholeSyntax = false;
	}

	const U64 length = r->at - first;
	const CharString text = CharString_createRefSizedConst(r->text + first, length, false);

	token->type = EJsonTokenType_Number;
	token->text = text;

	if(wholeSyntax) {

		const CharString digits = CharString_createRefSizedConst(r->text + first, digitsEnd - first, false);
		I64 whole = 0;
		U64 u64 = 0;

		if(r->text[first] != '-' && CharString_parseDec(digits, &u64)) {

			token->isWhole = true;
			token->isUnsigned = u64 > (U64) I64_MAX;
			token->u64 = token->isUnsigned ? u64 : 0;
			token->whole = token->isUnsigned ? 0 : (I64) u64;
			token->number = (F64) u64;
			return true;
		}

		if(r->text[first] == '-' && CharString_parseDecSigned(digits, &whole)) {

			token->isWhole = true;
			token->whole = whole;
			token->number = whole == 0 ? -0.0 : (F64) whole;   //A negative zero keeps its sign
			return true;
		}
	}

	Bool tooLong = length > JsonReader_numberBytes;
	Bool noF64 = !tooLong && !CharString_parseDouble(text, &token->number);
	Bool roundedToZero = false;

	if(!tooLong && !noF64 && token->number == 0.0) {
		for(U64 i = first; i < mantissaEnd && !roundedToZero; ++i)
			roundedToZero = C8_isDec(r->text[i]) && r->text[i] != '0';
	}

	if(tooLong || noF64 || roundedToZero) {

		if(!r->options->anyNumber)
			return JsonReader_refuse(
				first, tooLong ? EJsonReadError_NumberLength : EJsonReadError_NumberRange, e_rr
			);

		token->number = 0;
	}

	return true;
}

static Bool JsonReader_word(JsonReader *r, const C8 *word, Error *e_rr) {

	for(U64 i = 0; word[i]; ++i) {
		if(r->at >= r->length || r->text[r->at] != word[i])
			return JsonReader_refuse(r->at, EJsonReadError_Word, e_rr);
		++r->at;
	}

	return true;
}

static void JsonReader_afterValue(JsonReader *r) {
	r->phase = r->depth ? EJsonReaderPhase_AfterValue : EJsonReaderPhase_RootDone;
}

//One value at the reader's place; the token is written only once the value is whole

static Bool JsonReader_value(JsonReader *r, JsonToken *token, Error *e_rr) {

	JsonToken value = (JsonToken) { 0 };
	const U64 start = r->at;
	const C8 c = r->text[r->at];

	if(c == '{' || c == '[') {

		const Bool object = c == '{';

		if(!JsonReader_push(r, object, e_rr))
			return false;

		++r->at;

		*token = (JsonToken) {
			.type = object ? EJsonTokenType_BeginObject : EJsonTokenType_BeginArray,
			.start = start,
			.end = r->at
		};

		r->phase = EJsonReaderPhase_Item;
		return true;
	}

	if(c == '"') {

		CharString text;

		if(!JsonReader_string(r, &text, e_rr))
			return false;

		*token = (JsonToken) { .type = EJsonTokenType_String, .start = start, .end = r->at, .text = text };
		JsonReader_afterValue(r);
		return true;
	}

	if(c == '-' || C8_isDec(c)) {

		if(!JsonReader_number(r, &value, e_rr))
			return false;

		value.start = start;
		value.end = r->at;
		*token = value;
		JsonReader_afterValue(r);
		return true;
	}

	if(c == 't' || c == 'f' || c == 'n') {

		const C8 *word = c == 't' ? "true" : (c == 'f' ? "false" : "null");

		if(!JsonReader_word(r, word, e_rr))
			return false;

		*token = (JsonToken) {
			.type = c == 'n' ? EJsonTokenType_Null : EJsonTokenType_Bool,
			.boolean = c == 't',
			.start = start,
			.end = r->at
		};

		JsonReader_afterValue(r);
		return true;
	}

	return JsonReader_refuse(r->at, EJsonReadError_ValueStart, e_rr);
}

static void JsonReader_close(JsonReader *r, JsonToken *token) {

	const U64 closer = r->at;
	const Bool object = JsonReader_isObject(r, r->depth - 1);

	JsonReader_pop(r);
	++r->at;

	*token = (JsonToken) {
		.type = object ? EJsonTokenType_EndObject : EJsonTokenType_EndArray,
		.start = closer,
		.end = r->at
	};

	JsonReader_afterValue(r);
}

static Bool JsonReader_nextToken(JsonReader *r, JsonToken *token, Error *e_rr) {

	if(r->done) {
		*token = (JsonToken) { .type = EJsonTokenType_End, .start = r->length, .end = r->length };
		return true;
	}

	for(;;) {

		JsonReader_skipSpace(r);

		if(r->at >= r->length) {

			switch(r->phase) {

				case EJsonReaderPhase_Root:
					return JsonReader_refuse(r->at, EJsonReadError_TextEnds, e_rr);

				case EJsonReaderPhase_RootDone:
					r->done = true;

					*token = (JsonToken) { .type = EJsonTokenType_End, .start = r->at, .end = r->at };
					return true;

				case EJsonReaderPhase_Item:
				case EJsonReaderPhase_AfterValue:
					return JsonReader_refuse(r->at, EJsonReadError_Unclosed, e_rr);

				case EJsonReaderPhase_Key:
					return JsonReader_refuse(r->at, EJsonReadError_Colon, e_rr);

				default:   //EJsonReaderPhase_Value: the text ends where a value is due
					return JsonReader_refuse(r->at, EJsonReadError_TextEnds, e_rr);
			}
		}

		const C8 c = r->text[r->at];

		switch(r->phase) {

			case EJsonReaderPhase_Root:
			case EJsonReaderPhase_Value:
				return JsonReader_value(r, token, e_rr);

			case EJsonReaderPhase_RootDone:
				return JsonReader_refuse(r->at, EJsonReadError_AfterValue, e_rr);

			case EJsonReaderPhase_Key:

				if(c == ':') {
					++r->at;
					r->phase = EJsonReaderPhase_Value;
					continue;
				}

				return JsonReader_refuse(r->at, EJsonReadError_Colon, e_rr);

			case EJsonReaderPhase_AfterValue: {

				const Bool object = JsonReader_isObject(r, r->depth - 1);
				const C8 closer = object ? '}' : ']';

				if(c == ',') {
					++r->at;
					r->phase = EJsonReaderPhase_Item;
					continue;
				}

				if(c == closer) {
					JsonReader_close(r, token);
					return true;
				}

				return JsonReader_refuse(r->at, EJsonReadError_Separator, e_rr);
			}

			default: {   //EJsonReaderPhase_Item: an item is due, a key first in an object

				const Bool object = JsonReader_isObject(r, r->depth - 1);
				const C8 closer = object ? '}' : ']';

				if(c == closer) {
					if(!JsonReader_isEmpty(r, r->depth - 1))
						return JsonReader_refuse(r->at, EJsonReadError_TrailingComma, e_rr);
					JsonReader_close(r, token);
					return true;
				}

				if(object && c != '"')
					return JsonReader_refuse(r->at, EJsonReadError_Key, e_rr);

				JsonReader_setNotEmpty(r, r->depth - 1);

				if(object) {

					const U64 keyStart = r->at;
					CharString key;

					if(!JsonReader_string(r, &key, e_rr))
						return false;

					*token = (JsonToken) { .type = EJsonTokenType_Key, .start = keyStart, .end = r->at, .text = key };
					r->phase = EJsonReaderPhase_Key;
					return true;
				}

				return JsonReader_value(r, token, e_rr);
			}
		}
	}
}

Bool JsonReader_next(JsonReader *reader, JsonToken *token, Error *e_rr) {

	Bool s_uccess = true;

	if(!reader)
		retError(clean, Error_nullPointer(0, "JsonReader_next()::reader is required"));

	if(!reader->options)
		retError(clean, Error_nullPointer(0, "JsonReader_next()::reader.options is required"));

	if(!token)
		retError(clean, Error_nullPointer(1, "JsonReader_next()::token is required"));

	if(reader->refused)
		retError(clean, Error_invalidState(0, "JsonReader_next()::the reader refused the text; start a new reader"));

	if(!JsonReader_nextToken(reader, token, e_rr)) {
		reader->refused = true;
		s_uccess = false;
	}

clean:
	return s_uccess;
}

JsonReader JsonReader_create(CharString text, const JsonReadOptions *options) {

	JsonReader r = { .text = text.ptr, .length = text.ptr ? CharString_length(text) : 0, .options = options };

	if(r.length >= 3 && (U8) r.text[0] == 0xEF && (U8) r.text[1] == 0xBB && (U8) r.text[2] == 0xBF)
		r.at = 3;

	return r;
}

Bool JsonReader_position(CharString text, U64 offset, U64 *line, U64 *column) {

	if(!text.ptr || !line || !column || offset > CharString_length(text))
		return false;

	U64 l = 1;
	U64 c = 1;

	for(U64 i = 0; i < offset; ++i) {

		const C8 ch = text.ptr[i];

		if(ch == '\n') {
			++l;
			c = 1;
		}

		else if(ch == '\r') {

			if(i + 1 < offset && text.ptr[i + 1] == '\n')
				++i;

			++l;
			c = 1;
		}

		else ++c;
	}

	*line = l;
	*column = c;
	return true;
}
