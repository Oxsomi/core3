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

//types/base/c8.h

#pragma once
#include "types/base/constants.h"
#include <limits.h>

//Transforming a string to a U16, U32 or U64.
//The first argument ends up as the low byte of the result.
//Each argument passes through U8 before widening, so a signed C8 with bit 7 set never sign-extends.

#define C8x2(x, y) ((U16) ((((U16) (U8) (y)) << 8) | (U8) (x)))
#define C8x4(x, y, z, w) ((((U32) C8x2(z, w)) << 16) | C8x2(x, y))
#define C8x8(x, y, z, w, a, b, c, d) ((((U64) C8x4(a, b, c, d)) << 32) | C8x4(x, y, z, w))

#ifdef __cplusplus
	extern "C" {
#endif

//How a string function matches.
//Insensitive folds by Unicode (UnicodeCodePoint_caseFold), so a match can be longer or shorter than what it matched:
// U+212A Kelvin sign matches k. InsensitiveAscii only folds A-Z, byte for byte; it's faster and right for keywords
// and protocol tokens, which must not match look-alikes such as U+017F long s for s.
//Functions that take a C8 fold it as ASCII under either, since one byte can't hold anything else.
//The helper wrappers come as *Insensitive for names a file system compares and *InsensitiveAscii for keywords.

typedef enum EStringCase {
	EStringCase_Sensitive,            //Prefer when possible; avoids transforming the character
	EStringCase_Insensitive,
	EStringCase_InsensitiveAscii
} EStringCase;

typedef enum EStringTransform {
	EStringTransform_None,
	EStringTransform_Lower,
	EStringTransform_Upper
} EStringTransform;

static inline C8 C8_toLower(C8 c) {
	return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

static inline C8 C8_toUpper(C8 c) {
	return (c >= 'a' && c <= 'z') ? c - 32 : c;
}

static inline C8 C8_transform(C8 c, EStringTransform transform) {
	return transform == EStringTransform_None ? c : (
		transform == EStringTransform_Lower ? C8_toLower(c) :
		C8_toUpper(c)
	);
}

//The two bytes that match c under stringCase: c twice when sensitive, its lower and upper case otherwise.
//Comparing a byte against both beats folding every byte of a haystack.

static inline void C8_caseVariants(C8 c, EStringCase stringCase, C8 *lower, C8 *upper) {
	*lower = stringCase == EStringCase_Sensitive ? c : C8_toLower(c);
	*upper = stringCase == EStringCase_Sensitive ? c : C8_toUpper(c);
}

static inline Bool C8_matches(C8 x, C8 c, EStringCase stringCase) {
	return x == c || (stringCase != EStringCase_Sensitive && C8_toLower(x) == C8_toLower(c));
}

static inline Bool C8_isBin(C8 c) { return c == '0' || c == '1'; }
static inline Bool C8_isOct(C8 c) { return c >= '0' && c <= '7'; }
static inline Bool C8_isDec(C8 c) { return c >= '0' && c <= '9'; }

static inline Bool C8_isUpperCase(C8 c) { return c >= 'A' && c <= 'Z'; }
static inline Bool C8_isLowerCase(C8 c) { return c >= 'a' && c <= 'z'; }
static inline Bool C8_isUpperCaseHex(C8 c) { return c >= 'A' && c <= 'F'; }
static inline Bool C8_isLowerCaseHex(C8 c) { return c >= 'a' && c <= 'f'; }
static inline Bool C8_isWhitespace(C8 c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static inline Bool C8_isNewLine(C8 c) { return c == '\n' || c == '\r'; }

static inline Bool C8_isHex(C8 c) { return C8_isDec(c) || C8_isUpperCaseHex(c) || C8_isLowerCaseHex(c); }
static inline Bool C8_isNyto(C8 c) { return C8_isDec(c) || C8_isUpperCase(c) || C8_isLowerCase(c) || c == '_' || c == '$'; }
static inline Bool C8_isAlphaNumeric(C8 c) { return C8_isDec(c) || C8_isUpperCase(c) || C8_isLowerCase(c); }
static inline Bool C8_isAlpha(C8 c) { return C8_isUpperCase(c) || C8_isLowerCase(c); }

static inline Bool C8_isSymbol(C8 c) {

	Bool symbolRange0 = c > ' ' && c < '0';        //~"#%&'()*+,-./$
	Bool symbolRange1 = c > '9' && c < 'A';        //:;<=>?@
	Bool symbolRange2 = c > 'Z' && c < 'a';        //[\]^`_
	Bool symbolRange3 = c > 'z' && c < 0x7F;       //{|}~

	return symbolRange0 || symbolRange1 || symbolRange2 || symbolRange3;
}

static inline Bool C8_isValidAscii(C8 c) { return (c >= 0x20 && c < 0x7F) || c == '\t' || c == '\n' || c == '\r'; }

//Bytes from 0x80 up pass through so UTF-8 stays valid; ASCII must be printable and outside <>:"|?*/\\.
static inline Bool C8_isValidFileName(C8 c) {

	#if CHAR_MIN < 0
		if(c < 0)
			return true;
	#else
		if(c >= 0x80)
			return true;
	#endif

	return
		(c >= 0x20 && c < 0x7F) &&
		c != '<' && c != '>' && c != ':' && c != '"' && c != '|' &&
		c != '?' && c != '*' && c != '/' && c != '\\';
}

//Each gives U8_MAX for a byte outside its base's digits.
static inline U8 C8_bin(C8 c) { return c == '0' ? 0 : (c == '1' ? 1 : U8_MAX); }
static inline U8 C8_oct(C8 c) { return C8_isOct(c) ? c - '0' : U8_MAX; }
static inline U8 C8_dec(C8 c) { return C8_isDec(c) ? c - '0' : U8_MAX; }

//Gives U8_MAX for a byte outside 0-9, A-F and a-f.
static inline U8 C8_hex(C8 c) {

	if (C8_isDec(c))
		return c - '0';

	if (C8_isUpperCaseHex(c))
		return c - 'A' + 10;

	if (C8_isLowerCaseHex(c))
		return c - 'a' + 10;

	return U8_MAX;
}

//Gives U8_MAX for a byte outside 0-9, A-Z, a-z, _ and $.
static inline U8 C8_nyto(C8 c) {

	if (C8_isDec(c))
		return c - '0';

	if (C8_isUpperCase(c))
		return c - 'A' + 10;

	if (C8_isLowerCase(c))
		return c - 'a' + 36;

	if (c == '_')
		return 62;

	return c == '$' ? 63 : U8_MAX;
}

//Each create below gives C8_MAX for a value outside its base's range.
static inline C8 C8_createBin(U8 v) { return (v == 0 ? '0' : (v == 1 ? '1' : C8_MAX)); }
static inline C8 C8_createOct(U8 v) { return v < 8 ? '0' + v : C8_MAX; }
static inline C8 C8_createDec(U8 v) { return v < 10 ? '0' + v : C8_MAX; }
static inline C8 C8_createHex(U8 v) { return v < 10 ? '0' + v : (v < 16 ? 'A' + v - 10 : C8_MAX); }

//Nytodecimal: 0-9A-Za-z_$

static inline C8 C8_createNyto(U8 v) {
	return v < 10 ? '0' + v : (
		v < 36 ? 'A' + v - 10 : (
			v < 62 ? 'a' + v - 36 : (
				v == 62 ? '_' : (
					v == 63 ? '$' : C8_MAX
				)
			)
		)
	);
}

#ifdef __cplusplus
	}
#endif
