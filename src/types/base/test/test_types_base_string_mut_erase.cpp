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

//types/base/test/test_types_base_string_mut_erase.cpp

#include "types/container/string.hpp"

#define KELVIN "\xE2\x84\xAA"

//The C test framework is declared inside oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

namespace {

	static inline void fillStr(LongString lstr, const C8 *cstr, CharString *str) {

		CharString newStr = CharString_createRefCStrConst(cstr);

		Buffer_memcpy(Buffer_createRef(lstr, sizeof(LongString)), CharString_bufferConst(newStr));

		if(CharString_length(newStr) < sizeof(LongString))
			lstr[CharString_length(newStr)] = '\0';

		CharString str2 = {
			.ptr = lstr,
			.lenAndNullTerminated = CharString_length(newStr),
			.capacityAndRefInfo = sizeof(LongString) - 1            //Pretend to be owned, doesn't matter, no free used.
		};

		*str = str2;
	}

	typedef struct EraseAtCountRow {
		const C8 *desc;
		const C8 *str;
		U64 i;
		U64 count;
		const C8 *expected;
	} EraseAtCountRow;

	typedef struct EraseRow {
		const C8 *desc;
		const C8 *str;
		const C8 *needle;            //String functions only, NULL for the char overload
		C8 c;                        //Char overload only
		U64 off;
		U64 len;                     //CharStringReplaceErase window, len 0 is the rest of the string
		EStringCase caseSensitive;
		Bool isFirst;                //erase/eraseString only, unused for the eraseAll pair
		Bool found;                  //Expected return, the eraseAll pair always returns true for these rows
		const C8 *expected;
	} EraseRow;

	//CharString_eraseAtCount table
	static const EraseAtCountRow eraseAtCountRows[] = {
		{ "eraseAtCount front", "abcdef", 0, 2, "cdef" },
		{ "eraseAtCount middle", "abcdef", 2, 2, "abef" },
		{ "eraseAtCount exact end", "abcdef", 4, 2, "abcd" },
		{ "eraseAtCount last char", "abcdef", 5, 1, "abcde" },
		{ "eraseAtCount whole string", "abcdef", 0, 6, "" },
		{ "eraseAtCount count one", "Hello", 1, 1, "Hllo" },
		{ "eraseAtCount count zero", "abcdef", 3, 0, "abcdef" },
		{ "eraseAtCount count zero at end", "abcdef", 6, 0, "abcdef" },
		{ "eraseAtCount single char", "x", 0, 1, "" },
		{ "eraseAtCount empty string", "", 0, 0, "" },
	};

	//CharString_erase rows
	static const EraseRow eraseCharRows[] = {
		{ "erase first occurrence", "abcabc", NULL, 'b', 0, 0, EStringCase_Sensitive, true, true, "acabc" },
		{ "erase last occurrence", "abcabc", NULL, 'b', 0, 0, EStringCase_Sensitive, false, true, "abcac" },
		{ "erase absent char", "abc", NULL, 'z', 0, 0, EStringCase_Sensitive, true, false, "abc" },
		{ "erase absent char last", "abc", NULL, 'z', 0, 0, EStringCase_Sensitive, false, false, "abc" },
		{ "erase window hit", "Hello World Hello World", NULL, 'o', 12, 6,
			EStringCase_Sensitive, true, true, "Hello World Hell World"
		},
		{ "erase window miss", "Hello World", NULL, 'z', 0, 5, EStringCase_Sensitive, true, false, "Hello World" },
		{ "erase first insensitive", "aLbaLb", NULL, 'l', 0, 0, EStringCase_Insensitive, true, true, "abaLb" },
		{ "erase single char string", "x", NULL, 'x', 0, 0, EStringCase_Sensitive, true, true, "" },
		{ "erase exact end window", "abc", NULL, 'b', 1, 2, EStringCase_Sensitive, true, true, "ac" },
	};

	//CharString_eraseAll rows
	static const EraseRow eraseAllCharRows[] = {
		{ "eraseAll all occurrences", "Hello, World!", NULL, 'l', 0, 0, EStringCase_Sensitive, false, true, "Heo, Word!" },
		{ "eraseAll none present", "abc", NULL, 'z', 0, 0, EStringCase_Sensitive, false, true, "abc" },
		{ "eraseAll whole string is the char", "lll", NULL, 'l', 0, 0, EStringCase_Sensitive, false, true, "" },
		{ "eraseAll window bounds the erasure", "abab", NULL, 'b', 0, 2, EStringCase_Sensitive, false, true, "aab" },
		{ "eraseAll insensitive folds A-Z", "aLbL", NULL, 'l', 0, 0, EStringCase_Insensitive, false, true, "ab" },
		{ "eraseAll insensitiveAscii twin", "aLbL", NULL, 'l', 0, 0, EStringCase_InsensitiveAscii, false, true, "ab" },
		{ "eraseAll exact end window", "abc", NULL, 'b', 1, 2, EStringCase_Sensitive, false, true, "ac" },
	};

	//CharString_eraseString rows
	static const EraseRow eraseStringRows[] = {
		{ "eraseString first", "test test test", "test", 0, 0, 0, EStringCase_Sensitive, true, true, " test test" },
		{ "eraseString last", "test test test", "test", 0, 0, 0, EStringCase_Sensitive, false, true, "test test " },
		{ "eraseString absent", "abc", "z", 0, 0, 0, EStringCase_Sensitive, true, false, "abc" },
		{ "eraseString overlapping aa first", "aaa", "aa", 0, 0, 0, EStringCase_Sensitive, true, true, "a" },
		{ "eraseString overlapping aa last", "aaa", "aa", 0, 0, 0, EStringCase_Sensitive, false, true, "a" },
		{ "eraseString needle equals string", "abc", "abc", 0, 0, 0, EStringCase_Sensitive, true, true, "" },
		{ "eraseString window", "xxabcabTAIL", "ab", 0, 2, 5, EStringCase_Sensitive, true, true, "xxcabTAIL" },
		{ "eraseString insensitive kelvin", "a" KELVIN "b", "k", 0, 0, 0, EStringCase_Insensitive, true, true, "ab" },
		{ "eraseString insensitiveAscii kelvin", "a" KELVIN "b", "k", 0, 0, 0,
			EStringCase_InsensitiveAscii, true, false, "a" KELVIN "b"
		},
		{ "eraseString insensitive folds ascii", "aKb", "k", 0, 0, 0, EStringCase_Insensitive, true, true, "ab" },
		{ "eraseString exact end window", "abc", "b", 0, 1, 2, EStringCase_Sensitive, true, true, "ac" },
	};

	//CharString_eraseAllString rows
	static const EraseRow eraseAllStringRows[] = {
		{ "eraseAllString all occurrences", "ababab", "ab", 0, 0, 0, EStringCase_Sensitive, false, true, "" },
		{ "eraseAllString none present", "abc", "z", 0, 0, 0, EStringCase_Sensitive, false, true, "abc" },
		{ "eraseAllString overlapping", "aaa", "aa", 0, 0, 0, EStringCase_Sensitive, false, true, "a" },
		{ "eraseAllString needle equals string", "abc", "abc", 0, 0, 0, EStringCase_Sensitive, false, true, "" },
		{ "eraseAllString window", "xxabcabTAIL", "ab", 0, 2, 5, EStringCase_Sensitive, false, true, "xxcTAIL" },
		{ "eraseAllString insensitive kelvin", "x" KELVIN "y" KELVIN "z", "k", 0, 0, 0,
			EStringCase_Insensitive, false, true, "xyz"
		},
		{ "eraseAllString insensitiveAscii twin", "a" KELVIN "K", "k", 0, 0, 0,
			EStringCase_InsensitiveAscii, false, true, "a" KELVIN
		},
		{ "eraseAllString insensitive folds ascii", "aKaK", "k", 0, 0, 0, EStringCase_Insensitive, false, true, "aa" },
		{ "eraseAllString exact end window", "abc", "b", 0, 1, 2, EStringCase_Sensitive, false, true, "ac" },
	};

	static void runEraseAtCountRows(Test *test) {

		for(U64 r = 0; r < sizeof(eraseAtCountRows) / sizeof(eraseAtCountRows[0]); ++r) {

			const EraseAtCountRow *row = &eraseAtCountRows[r];
			LongString buf;
			CharString str;
			fillStr(buf, row->str, &str);

			Test_assert(test, row->desc, CharString_eraseAtCount(&str, row->i, row->count, NULL));
			Test_assert(test, row->desc, CharString_equalsCStringSensitive(&str, row->expected));

			//The byte at the new length is NUL after the erase, not just the flag; a dropped NUL store leaves old content there
			Test_assert(test, row->desc, str.ptr[CharString_length(str)] == '\0');

			//A count of 0 is a no-op that leaves the string and its NUL flag exactly as fillStr set them
			if(row->count)
				Test_assert(test, row->desc, CharString_isNullTerminated(str));
		}
	}

	static void runEraseCharRows(Test *test) {

		for(U64 r = 0; r < sizeof(eraseCharRows) / sizeof(eraseCharRows[0]); ++r) {

			const EraseRow *row = &eraseCharRows[r];
			LongString buf;
			CharString str;
			fillStr(buf, row->str, &str);

			CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, CharString_erase(&erase, row->c, row->isFirst) == row->found);
			Test_assert(test, row->desc, CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[CharString_length(str)] == '\0');

			if(row->found)
				Test_assert(test, row->desc, CharString_isNullTerminated(str));
		}
	}

	static void runEraseAllCharRows(Test *test) {

		for(U64 r = 0; r < sizeof(eraseAllCharRows) / sizeof(eraseAllCharRows[0]); ++r) {

			const EraseRow *row = &eraseAllCharRows[r];
			LongString buf;
			CharString str;
			fillStr(buf, row->str, &str);

			CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, CharString_eraseAll(&erase, row->c));
			Test_assert(test, row->desc, CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[CharString_length(str)] == '\0');
		}
	}

	static void runEraseStringRows(Test *test) {

		for(U64 r = 0; r < sizeof(eraseStringRows) / sizeof(eraseStringRows[0]); ++r) {

			const EraseRow *row = &eraseStringRows[r];
			LongString buf;
			CharString str;
			CharString needle = CharString_createRefCStrConst(row->needle);
			fillStr(buf, row->str, &str);

			CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, CharString_eraseString(&erase, &needle, row->isFirst) == row->found);
			Test_assert(test, row->desc, CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[CharString_length(str)] == '\0');

			if(row->found)
				Test_assert(test, row->desc, CharString_isNullTerminated(str));
		}
	}

	static void runEraseAllStringRows(Test *test) {

		for(U64 r = 0; r < sizeof(eraseAllStringRows) / sizeof(eraseAllStringRows[0]); ++r) {

			const EraseRow *row = &eraseAllStringRows[r];
			LongString buf;
			CharString str;
			CharString needle = CharString_createRefCStrConst(row->needle);
			fillStr(buf, row->str, &str);

			CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, CharString_eraseAllString(&erase, &needle));
			Test_assert(test, row->desc, CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[CharString_length(str)] == '\0');
		}
	}

}

extern "C" void Test_stringMutErase(Test *test) {

	Test_setModule(test, "String mut erase");

	runEraseAtCountRows(test);
	runEraseCharRows(test);
	runEraseAllCharRows(test);
	runEraseStringRows(test);
	runEraseAllStringRows(test);

	//eraseAtCount errors, each failing call run once with a real Error and once with e_rr NULL (never dereferenced)
	LongString buf;
	CharString str;
	Error err = Error_none();

	Test_assert(test, "eraseAtCount null s", !CharString_eraseAtCount(NULL, 0, 1, &err));
	Test_assert(test, "eraseAtCount null s (code)", err.genericError == EGenericError_NullPointer);
	Test_assert(test, "eraseAtCount null s (null e_rr)", !CharString_eraseAtCount(NULL, 0, 1, NULL));

	//Const and plain refs are rejected as const data, value untouched
	CharString constRef = CharString_createRefCStrConst("Hello");
	C8 plainBuf[] = "Hello";
	CharString plainRef = CharString_createRefAuto(plainBuf, sizeof(plainBuf));

	//Reset before every failing call below: a call that fills no Error would otherwise leave the
	// previous OutOfBounds/ConstData in place and the (code) assert would pass on a stale value
	err = Error_none();
	Test_assert(test, "eraseAtCount const ref", !CharString_eraseAtCount(&constRef, 0, 1, &err));
	Test_assert(test, "eraseAtCount const ref (code)", err.genericError == EGenericError_ConstData);
	Test_assert(test, "eraseAtCount const ref (value)", CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseAtCount const ref (null e_rr)", !CharString_eraseAtCount(&constRef, 0, 1, NULL));

	err = Error_none();
	Test_assert(test, "eraseAtCount plain ref", !CharString_eraseAtCount(&plainRef, 0, 1, &err));
	Test_assert(test, "eraseAtCount plain ref (code)", err.genericError == EGenericError_ConstData);
	Test_assert(test, "eraseAtCount plain ref (value)", CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseAtCount plain ref (null e_rr)", !CharString_eraseAtCount(&plainRef, 0, 1, NULL));

	//Bounds on "Test" (length 4): i past the end, i + count past the end, i at the end with a count
	fillStr(buf, "Test", &str);

	err = Error_none();
	Test_assert(test, "eraseAtCount i past length", !CharString_eraseAtCount(&str, 10, 1, &err));
	Test_assert(test, "eraseAtCount i past length (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount i past length (value)", CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount i past length (null e_rr)", !CharString_eraseAtCount(&str, 10, 1, NULL));

	err = Error_none();
	Test_assert(test, "eraseAtCount i + count past length", !CharString_eraseAtCount(&str, 2, 3, &err));
	Test_assert(test, "eraseAtCount i + count past length (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount i + count past length (value)", CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount i + count past length (null e_rr)", !CharString_eraseAtCount(&str, 2, 3, NULL));

	err = Error_none();
	Test_assert(test, "eraseAtCount i at length with count", !CharString_eraseAtCount(&str, 4, 1, &err));
	Test_assert(test, "eraseAtCount i at length with count (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount i at length with count (value)", CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount i at length with count (null e_rr)", !CharString_eraseAtCount(&str, 4, 1, NULL));

	//Overflow: i alone is already past the end, and i + count wraps U64
	err = Error_none();
	Test_assert(test, "eraseAtCount overflow i", !CharString_eraseAtCount(&str, U64_MAX, U64_MAX, &err));
	Test_assert(test, "eraseAtCount overflow i (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount overflow i (value)", CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount overflow i (null e_rr)", !CharString_eraseAtCount(&str, U64_MAX, U64_MAX, NULL));

	err = Error_none();
	Test_assert(test, "eraseAtCount overflow pair", !CharString_eraseAtCount(&str, U64_MAX - 1, 3, &err));
	Test_assert(test, "eraseAtCount overflow pair (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount overflow pair (null e_rr)", !CharString_eraseAtCount(&str, U64_MAX - 1, 3, NULL));

	//Empty string with a count one: 0 + 1 is one past the end of a 0-length string
	fillStr(buf, "", &str);

	err = Error_none();
	Test_assert(test, "eraseAtCount empty string count one", !CharString_eraseAtCount(&str, 0, 1, &err));
	Test_assert(test, "eraseAtCount empty string count one (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount empty string count one (value)", CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "eraseAtCount empty string count one (null e_rr)", !CharString_eraseAtCount(&str, 0, 1, NULL));

	//The four base functions reject refs and NULL, value untouched
	CharString hello = CharString_createRefCStrConst("H");
	CharStringReplaceErase constErase = { &constRef, EStringCase_Sensitive, 0, 0 };
	CharStringReplaceErase plainErase = { &plainRef, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "erase const ref", !CharString_erase(&constErase, 'H', true));
	Test_assert(test, "erase const ref (value)", CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseAll const ref", !CharString_eraseAll(&constErase, 'H'));
	Test_assert(test, "eraseAll const ref (value)", CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseString const ref", !CharString_eraseString(&constErase, &hello, true));
	Test_assert(test, "eraseString const ref (value)", CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseAllString const ref", !CharString_eraseAllString(&constErase, &hello));
	Test_assert(test, "eraseAllString const ref (value)", CharString_equalsCStringSensitive(&constRef, "Hello"));

	Test_assert(test, "erase plain ref", !CharString_erase(&plainErase, 'H', true));
	Test_assert(test, "erase plain ref (value)", CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseAll plain ref", !CharString_eraseAll(&plainErase, 'H'));
	Test_assert(test, "eraseAll plain ref (value)", CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseString plain ref", !CharString_eraseString(&plainErase, &hello, true));
	Test_assert(test, "eraseString plain ref (value)", CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseAllString plain ref", !CharString_eraseAllString(&plainErase, &hello));
	Test_assert(test, "eraseAllString plain ref (value)", CharString_equalsCStringSensitive(&plainRef, "Hello"));

	//NULL erase struct and NULL s
	CharStringReplaceErase nullS = { NULL, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "erase null erase", !CharString_erase(NULL, 'a', true));
	Test_assert(test, "eraseAll null erase", !CharString_eraseAll(NULL, 'a'));
	Test_assert(test, "eraseString null erase", !CharString_eraseString(NULL, &hello, true));
	Test_assert(test, "eraseAllString null erase", !CharString_eraseAllString(NULL, &hello));

	Test_assert(test, "erase null s", !CharString_erase(&nullS, 'a', true));
	Test_assert(test, "eraseAll null s", !CharString_eraseAll(&nullS, 'a'));
	Test_assert(test, "eraseString null s", !CharString_eraseString(&nullS, &hello, true));
	Test_assert(test, "eraseAllString null s", !CharString_eraseAllString(&nullS, &hello));

	//Empty and NULL needles are rejected, value untouched
	fillStr(buf, "abc", &str);
	CharString emptyNeedle = CharString_createRefCStrConst("");
	CharStringReplaceErase strErase = { &str, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "eraseString empty needle", !CharString_eraseString(&strErase, &emptyNeedle, true));
	Test_assert(test, "eraseString empty needle (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseString null other", !CharString_eraseString(&strErase, NULL, true));
	Test_assert(test, "eraseString null other (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString empty needle", !CharString_eraseAllString(&strErase, &emptyNeedle));
	Test_assert(test, "eraseAllString empty needle (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString null other", !CharString_eraseAllString(&strErase, NULL));
	Test_assert(test, "eraseAllString null other (value)", CharString_equalsCStringSensitive(&str, "abc"));

	//Window edges on erase/eraseString: off at the length, and len overflowing the string. The needle "a" is
	// in "abc" but outside these windows, so only the window guard rejects the calls.
	CharStringReplaceErase offEnd = { &str, EStringCase_Sensitive, 3, 0 };
	CharStringReplaceErase lenOverflow = { &str, EStringCase_Sensitive, 0, U64_MAX };
	CharString aNeedle = CharString_createRefCStrConst("a");

	Test_assert(test, "erase offset at length", !CharString_erase(&offEnd, 'a', true));
	Test_assert(test, "erase offset at length (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "erase length overflow", !CharString_erase(&lenOverflow, 'a', true));
	Test_assert(test, "erase length overflow (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseString offset at length", !CharString_eraseString(&offEnd, &aNeedle, true));
	Test_assert(test, "eraseString offset at length (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseString length overflow", !CharString_eraseString(&lenOverflow, &aNeedle, true));
	Test_assert(test, "eraseString length overflow (value)", CharString_equalsCStringSensitive(&str, "abc"));

	//The same window rows for eraseAll/eraseAllString: their check is off >= strl || len > strl - off
	CharStringReplaceErase offPast = { &str, EStringCase_Sensitive, 10, 0 };
	CharStringReplaceErase lenOnePast = { &str, EStringCase_Sensitive, 1, 3 };

	Test_assert(test, "eraseAll offset at length", !CharString_eraseAll(&offEnd, 'a'));
	Test_assert(test, "eraseAll offset at length (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAll offset past length", !CharString_eraseAll(&offPast, 'a'));
	Test_assert(test, "eraseAll offset past length (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAll length one past", !CharString_eraseAll(&lenOnePast, 'a'));
	Test_assert(test, "eraseAll length one past (value)", CharString_equalsCStringSensitive(&str, "abc"));

	//Refill between the two sub-blocks: every rejecting row above leaves the string untouched, so this
	// is a no-op on correct code, but it keeps each row's state independent of the row before it
	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAllString offset at length", !CharString_eraseAllString(&offEnd, &hello));
	Test_assert(test, "eraseAllString offset at length (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString offset past length", !CharString_eraseAllString(&offPast, &hello));
	Test_assert(test, "eraseAllString offset past length (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString length one past", !CharString_eraseAllString(&lenOnePast, &hello));
	Test_assert(test, "eraseAllString length one past (value)", CharString_equalsCStringSensitive(&str, "abc"));

	//Exact end: off + len == length is the last window inside the string, the erasure still happens
	CharStringReplaceErase exactEnd = { &str, EStringCase_Sensitive, 1, 2 };
	CharString bNeedle = CharString_createRefCStrConst("b");

	Test_assert(test, "eraseAll exact end accepted", CharString_eraseAll(&exactEnd, 'b'));
	Test_assert(test, "eraseAll exact end (value)", CharString_equalsCStringSensitive(&str, "ac"));
	Test_assert(test, "eraseAll exact end (byte)", str.ptr[CharString_length(str)] == '\0');

	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAllString exact end accepted", CharString_eraseAllString(&exactEnd, &bNeedle));
	Test_assert(test, "eraseAllString exact end (value)", CharString_equalsCStringSensitive(&str, "ac"));
	Test_assert(test, "eraseAllString exact end (byte)", str.ptr[CharString_length(str)] == '\0');

	//len == U64_MAX is past the end for any string; last, because under a dropped window check
	// these two rows would read past the string before the value assert could run
	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAll length U64_MAX", !CharString_eraseAll(&lenOverflow, 'a'));
	Test_assert(test, "eraseAll length U64_MAX (value)", CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString length U64_MAX", !CharString_eraseAllString(&lenOverflow, &hello));
	Test_assert(test, "eraseAllString length U64_MAX (value)", CharString_equalsCStringSensitive(&str, "abc"));

	//eraseAll leaves the whole string erased NUL-terminated (the whole-is-char row)
	fillStr(buf, "lll", &str);
	CharStringReplaceErase allErase = { &str, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "eraseAll whole string erased", CharString_eraseAll(&allErase, 'l'));
	Test_assert(test, "eraseAll whole string erased (len)", CharString_length(str) == 0);
	Test_assert(test, "eraseAll whole string erased (nul)", CharString_isNullTerminated(str));
	Test_assert(test, "eraseAll whole string erased (byte)", str.ptr[0] == '\0');

	//Empty string: length 0, erase and eraseString reject it as when nothing matches, and leave it unchanged.
	//The eraseAll pair is not asserted: false on empty but true when nothing matched; pinning that hides the inconsistency.
	fillStr(buf, "", &str);

	Test_assert(test, "erase empty string", !CharString_erase(&strErase, 'a', true));
	Test_assert(test, "erase empty string (value)", CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "eraseString empty string", !CharString_eraseString(&strErase, &hello, true));
	Test_assert(test, "eraseString empty string (value)", CharString_equalsCStringSensitive(&str, ""));

	//popEnd / popEndCount on a 0-length string: length - count wraps U64, eraseAtCount reports OutOfBounds
	fillStr(buf, "", &str);

	err = Error_none();
	Test_assert(test, "popEnd empty string", !CharString_popEnd(&str, &err));
	Test_assert(test, "popEnd empty string (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "popEnd empty string (value)", CharString_equalsCStringSensitive(&str, ""));

	err = Error_none();
	Test_assert(test, "popEndCount empty string", !CharString_popEndCount(&str, 1, &err));
	Test_assert(test, "popEndCount empty string (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "popEndCount empty string (value)", CharString_equalsCStringSensitive(&str, ""));

	//popEndCount exact fit (count == length erases the whole string) and one past it (wraps, rejected)
	fillStr(buf, "abc", &str);

	Test_assert(test, "popEndCount whole string", CharString_popEndCount(&str, 3, &err));
	Test_assert(test, "popEndCount whole string (value)", CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "popEndCount whole string (byte)", str.ptr[CharString_length(str)] == '\0');

	fillStr(buf, "abc", &str);

	err = Error_none();
	Test_assert(test, "popEndCount one past length", !CharString_popEndCount(&str, 4, &err));
	Test_assert(test, "popEndCount one past length (code)", err.genericError == EGenericError_OutOfBounds);
	Test_assert(test, "popEndCount one past length (value)", CharString_equalsCStringSensitive(&str, "abc"));

	//popEnd on a single-char string erases it
	fillStr(buf, "x", &str);

	Test_assert(test, "popEnd single char", CharString_popEnd(&str, &err));
	Test_assert(test, "popEnd single char (value)", CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "popEnd single char (byte)", str.ptr[CharString_length(str)] == '\0');

	//eraseAt inline
	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAt front", CharString_eraseAt(&str, 0, NULL));
	Test_assert(test, "eraseAt front (value)", CharString_equalsCStringSensitive(&str, "bc"));
	Test_assert(test, "eraseAt front (byte)", str.ptr[CharString_length(str)] == '\0');
	Test_assert(test, "eraseAt out of bounds", !CharString_eraseAt(&str, 5, NULL));

	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAt middle", CharString_eraseAt(&str, 1, &err));
	Test_assert(test, "eraseAt middle (value)", CharString_equalsCStringSensitive(&str, "ac"));
	Test_assert(test, "eraseAt middle (byte)", str.ptr[CharString_length(str)] == '\0');
}
