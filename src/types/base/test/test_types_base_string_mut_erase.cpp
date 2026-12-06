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

//The C test framework carries an extern "C" guard, so include it inside oxc::c (the wrapper above
//already pulled the C string headers, string_mut.h and the two helper headers among them, into
//oxc::c). Its declarations then live in oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

namespace {

	using namespace oxc;

	static inline void fillStr(c::LongString lstr, const c::C8 *cstr, c::CharString *str) {

		c::CharString newStr = c::CharString_createRefCStrConst(cstr);

		c::Buffer_memcpy(c::Buffer_createRef(lstr, sizeof(c::LongString)), c::CharString_bufferConst(newStr));

		if(c::CharString_length(newStr) < sizeof(c::LongString))
			lstr[c::CharString_length(newStr)] = '\0';

		c::CharString str2 = {
			.ptr = lstr,
			.lenAndNullTerminated = c::CharString_length(newStr),
			.capacityAndRefInfo = sizeof(c::LongString) - 1            //Pretend to be owned, doesn't matter, no free used.
		};

		*str = str2;
	}

	typedef struct EraseAtCountRow {
		const c::C8 *desc;
		const c::C8 *str;
		c::U64 i, count;
		const c::C8 *expected;
	} EraseAtCountRow;

	typedef struct EraseRow {
		const c::C8 *desc;
		const c::C8 *str;
		const c::C8 *needle;            //String functions only, NULL for the char overload
		c::C8 c;                        //Char overload only
		c::U64 off, len;                //CharStringReplaceErase window, len 0 is the rest of the string
		c::EStringCase caseSensitive;
		c::Bool isFirst;                //erase/eraseString only, unused for the eraseAll pair
		c::Bool found;                  //Expected return, the eraseAll pair always returns true for these rows
		const c::C8 *expected;
	} EraseRow;

	//CharString_eraseAtCount table; expected values computed by erase_oracle.py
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

	//CharString_erase rows; expected values computed by erase_oracle.py
	static const EraseRow eraseCharRows[] = {
		{ "erase first occurrence", "abcabc", NULL, 'b', 0, 0, c::EStringCase_Sensitive, true, true, "acabc" },
		{ "erase last occurrence", "abcabc", NULL, 'b', 0, 0, c::EStringCase_Sensitive, false, true, "abcac" },
		{ "erase absent char", "abc", NULL, 'z', 0, 0, c::EStringCase_Sensitive, true, false, "abc" },
		{ "erase absent char last", "abc", NULL, 'z', 0, 0, c::EStringCase_Sensitive, false, false, "abc" },
		{ "erase window hit", "Hello World Hello World", NULL, 'o', 12, 6,
		c::EStringCase_Sensitive, true, true, "Hello World Hell World" },
		{ "erase window miss", "Hello World", NULL, 'z', 0, 5, c::EStringCase_Sensitive, true, false, "Hello World" },
		{ "erase first insensitive", "aLbaLb", NULL, 'l', 0, 0, c::EStringCase_Insensitive, true, true, "abaLb" },
		{ "erase single char string", "x", NULL, 'x', 0, 0, c::EStringCase_Sensitive, true, true, "" },
		{ "erase exact end window", "abc", NULL, 'b', 1, 2, c::EStringCase_Sensitive, true, true, "ac" },
	};

	//CharString_eraseAll rows; expected values computed by erase_oracle.py
	static const EraseRow eraseAllCharRows[] = {
		{ "eraseAll all occurrences", "Hello, World!", NULL, 'l', 0, 0, c::EStringCase_Sensitive, false, true, "Heo, Word!" },
		{ "eraseAll none present", "abc", NULL, 'z', 0, 0, c::EStringCase_Sensitive, false, true, "abc" },
		{ "eraseAll whole string is the char", "lll", NULL, 'l', 0, 0, c::EStringCase_Sensitive, false, true, "" },
		{ "eraseAll window bounds the erasure", "abab", NULL, 'b', 0, 2, c::EStringCase_Sensitive, false, true, "aab" },
		{ "eraseAll insensitive folds A-Z", "aLbL", NULL, 'l', 0, 0, c::EStringCase_Insensitive, false, true, "ab" },
		{ "eraseAll insensitiveAscii twin", "aLbL", NULL, 'l', 0, 0, c::EStringCase_InsensitiveAscii, false, true, "ab" },
		{ "eraseAll exact end window", "abc", NULL, 'b', 1, 2, c::EStringCase_Sensitive, false, true, "ac" },
	};

	//CharString_eraseString rows; expected values computed by erase_oracle.py
	static const EraseRow eraseStringRows[] = {
		{ "eraseString first", "test test test", "test", 0, 0, 0, c::EStringCase_Sensitive, true, true, " test test" },
		{ "eraseString last", "test test test", "test", 0, 0, 0, c::EStringCase_Sensitive, false, true, "test test " },
		{ "eraseString absent", "abc", "z", 0, 0, 0, c::EStringCase_Sensitive, true, false, "abc" },
		{ "eraseString overlapping aa first", "aaa", "aa", 0, 0, 0, c::EStringCase_Sensitive, true, true, "a" },
		{ "eraseString overlapping aa last", "aaa", "aa", 0, 0, 0, c::EStringCase_Sensitive, false, true, "a" },
		{ "eraseString needle equals string", "abc", "abc", 0, 0, 0, c::EStringCase_Sensitive, true, true, "" },
		{ "eraseString window", "xxabcabTAIL", "ab", 0, 2, 5, c::EStringCase_Sensitive, true, true, "xxcabTAIL" },
		{ "eraseString insensitive kelvin", "a" KELVIN "b", "k", 0, 0, 0, c::EStringCase_Insensitive, true, true, "ab" },
		{ "eraseString insensitiveAscii kelvin", "a" KELVIN "b", "k", 0, 0, 0,
		c::EStringCase_InsensitiveAscii, true, false, "a" KELVIN "b" },
		{ "eraseString insensitive folds ascii", "aKb", "k", 0, 0, 0, c::EStringCase_Insensitive, true, true, "ab" },
		{ "eraseString exact end window", "abc", "b", 0, 1, 2, c::EStringCase_Sensitive, true, true, "ac" },
	};

	//CharString_eraseAllString rows; expected values computed by erase_oracle.py
	static const EraseRow eraseAllStringRows[] = {
		{ "eraseAllString all occurrences", "ababab", "ab", 0, 0, 0, c::EStringCase_Sensitive, false, true, "" },
		{ "eraseAllString none present", "abc", "z", 0, 0, 0, c::EStringCase_Sensitive, false, true, "abc" },
		{ "eraseAllString overlapping", "aaa", "aa", 0, 0, 0, c::EStringCase_Sensitive, false, true, "a" },
		{ "eraseAllString needle equals string", "abc", "abc", 0, 0, 0, c::EStringCase_Sensitive, false, true, "" },
		{ "eraseAllString window", "xxabcabTAIL", "ab", 0, 2, 5, c::EStringCase_Sensitive, false, true, "xxcTAIL" },
		{ "eraseAllString insensitive kelvin", "x" KELVIN "y" KELVIN "z", "k", 0, 0, 0,
		c::EStringCase_Insensitive, false, true, "xyz" },
		{ "eraseAllString insensitiveAscii twin", "a" KELVIN "K", "k", 0, 0, 0,
		c::EStringCase_InsensitiveAscii, false, true, "a" KELVIN },
		{ "eraseAllString insensitive folds ascii", "aKaK", "k", 0, 0, 0, c::EStringCase_Insensitive, false, true, "aa" },
		{ "eraseAllString exact end window", "abc", "b", 0, 1, 2, c::EStringCase_Sensitive, false, true, "ac" },
	};

	static void runEraseAtCountRows(c::Test *test) {

		for (c::U64 r = 0; r < sizeof(eraseAtCountRows) / sizeof(eraseAtCountRows[0]); ++r) {

			const EraseAtCountRow *row = &eraseAtCountRows[r];
			c::LongString buf;
			c::CharString str;
			fillStr(buf, row->str, &str);

			Test_assert(test, row->desc, c::CharString_eraseAtCount(&str, row->i, row->count, NULL));
			Test_assert(test, row->desc, c::CharString_equalsCStringSensitive(&str, row->expected));

			//The byte at the new length is NUL after the erase, not just the flag; a dropped NUL store leaves old content there
			Test_assert(test, row->desc, str.ptr[c::CharString_length(str)] == '\0');

			//A count of 0 is a no-op that leaves the string and its NUL flag exactly as fillStr set them
			if(row->count)
				Test_assert(test, row->desc, c::CharString_isNullTerminated(str));
		}
	}

	static void runEraseCharRows(c::Test *test) {

		for (c::U64 r = 0; r < sizeof(eraseCharRows) / sizeof(eraseCharRows[0]); ++r) {

			const EraseRow *row = &eraseCharRows[r];
			c::LongString buf;
			c::CharString str;
			fillStr(buf, row->str, &str);

			c::CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, c::CharString_erase(&erase, row->c, row->isFirst) == row->found);
			Test_assert(test, row->desc, c::CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[c::CharString_length(str)] == '\0');

			if(row->found)
				Test_assert(test, row->desc, c::CharString_isNullTerminated(str));
		}
	}

	static void runEraseAllCharRows(c::Test *test) {

		for (c::U64 r = 0; r < sizeof(eraseAllCharRows) / sizeof(eraseAllCharRows[0]); ++r) {

			const EraseRow *row = &eraseAllCharRows[r];
			c::LongString buf;
			c::CharString str;
			fillStr(buf, row->str, &str);

			c::CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, c::CharString_eraseAll(&erase, row->c));
			Test_assert(test, row->desc, c::CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[c::CharString_length(str)] == '\0');
		}
	}

	static void runEraseStringRows(c::Test *test) {

		for (c::U64 r = 0; r < sizeof(eraseStringRows) / sizeof(eraseStringRows[0]); ++r) {

			const EraseRow *row = &eraseStringRows[r];
			c::LongString buf;
			c::CharString str;
			c::CharString needle = c::CharString_createRefCStrConst(row->needle);
			fillStr(buf, row->str, &str);

			c::CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, c::CharString_eraseString(&erase, &needle, row->isFirst) == row->found);
			Test_assert(test, row->desc, c::CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[c::CharString_length(str)] == '\0');

			if(row->found)
				Test_assert(test, row->desc, c::CharString_isNullTerminated(str));
		}
	}

	static void runEraseAllStringRows(c::Test *test) {

		for (c::U64 r = 0; r < sizeof(eraseAllStringRows) / sizeof(eraseAllStringRows[0]); ++r) {

			const EraseRow *row = &eraseAllStringRows[r];
			c::LongString buf;
			c::CharString str;
			c::CharString needle = c::CharString_createRefCStrConst(row->needle);
			fillStr(buf, row->str, &str);

			c::CharStringReplaceErase erase = { &str, row->caseSensitive, row->off, row->len };

			Test_assert(test, row->desc, c::CharString_eraseAllString(&erase, &needle));
			Test_assert(test, row->desc, c::CharString_equalsCStringSensitive(&str, row->expected));

			//NUL byte at the new length after the erase, not just the flag
			Test_assert(test, row->desc, str.ptr[c::CharString_length(str)] == '\0');
		}
	}

}

extern "C" void Test_stringMutErase(oxc::c::Test *test) {

	using namespace oxc;

	Test_setModule(test, "String mut erase");

	runEraseAtCountRows(test);
	runEraseCharRows(test);
	runEraseAllCharRows(test);
	runEraseStringRows(test);
	runEraseAllStringRows(test);

	//eraseAtCount errors, each failing call run once with a real Error and once with e_rr NULL (never dereferenced)
	c::LongString buf;
	c::CharString str;
	c::Error err = c::Error_none();

	Test_assert(test, "eraseAtCount null s", !c::CharString_eraseAtCount(NULL, 0, 1, &err));
	Test_assert(test, "eraseAtCount null s (code)", err.genericError == c::EGenericError_NullPointer);
	Test_assert(test, "eraseAtCount null s (null e_rr)", !c::CharString_eraseAtCount(NULL, 0, 1, NULL));

	//Const and plain refs are rejected as const data, value untouched
	c::CharString constRef = c::CharString_createRefCStrConst("Hello");
	c::C8 plainBuf[] = "Hello";
	c::CharString plainRef = c::CharString_createRefAuto(plainBuf, sizeof(plainBuf));

	//Reset before every failing call below: a call that fills no Error would otherwise leave the
	//previous OutOfBounds/ConstData in place and the (code) assert would pass on a stale value
	err = c::Error_none();
	Test_assert(test, "eraseAtCount const ref", !c::CharString_eraseAtCount(&constRef, 0, 1, &err));
	Test_assert(test, "eraseAtCount const ref (code)", err.genericError == c::EGenericError_ConstData);
	Test_assert(test, "eraseAtCount const ref (value)", c::CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseAtCount const ref (null e_rr)", !c::CharString_eraseAtCount(&constRef, 0, 1, NULL));

	err = c::Error_none();
	Test_assert(test, "eraseAtCount plain ref", !c::CharString_eraseAtCount(&plainRef, 0, 1, &err));
	Test_assert(test, "eraseAtCount plain ref (code)", err.genericError == c::EGenericError_ConstData);
	Test_assert(test, "eraseAtCount plain ref (value)", c::CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseAtCount plain ref (null e_rr)", !c::CharString_eraseAtCount(&plainRef, 0, 1, NULL));

	//Bounds on "Test" (length 4): i past the end, i + count past the end, i at the end with a count
	fillStr(buf, "Test", &str);

	err = c::Error_none();
	Test_assert(test, "eraseAtCount i past length", !c::CharString_eraseAtCount(&str, 10, 1, &err));
	Test_assert(test, "eraseAtCount i past length (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount i past length (value)", c::CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount i past length (null e_rr)", !c::CharString_eraseAtCount(&str, 10, 1, NULL));

	err = c::Error_none();
	Test_assert(test, "eraseAtCount i + count past length", !c::CharString_eraseAtCount(&str, 2, 3, &err));
	Test_assert(test, "eraseAtCount i + count past length (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount i + count past length (value)", c::CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount i + count past length (null e_rr)", !c::CharString_eraseAtCount(&str, 2, 3, NULL));

	err = c::Error_none();
	Test_assert(test, "eraseAtCount i at length with count", !c::CharString_eraseAtCount(&str, 4, 1, &err));
	Test_assert(test, "eraseAtCount i at length with count (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount i at length with count (value)", c::CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount i at length with count (null e_rr)", !c::CharString_eraseAtCount(&str, 4, 1, NULL));

	//Overflow: i alone is already past the end, and i + count wraps U64
	err = c::Error_none();
	Test_assert(test, "eraseAtCount overflow i", !c::CharString_eraseAtCount(&str, c::U64_MAX, c::U64_MAX, &err));
	Test_assert(test, "eraseAtCount overflow i (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount overflow i (value)", c::CharString_equalsCStringSensitive(&str, "Test"));
	Test_assert(test, "eraseAtCount overflow i (null e_rr)", !c::CharString_eraseAtCount(&str, c::U64_MAX, c::U64_MAX, NULL));

	err = c::Error_none();
	Test_assert(test, "eraseAtCount overflow pair", !c::CharString_eraseAtCount(&str, c::U64_MAX - 1, 3, &err));
	Test_assert(test, "eraseAtCount overflow pair (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount overflow pair (null e_rr)", !c::CharString_eraseAtCount(&str, c::U64_MAX - 1, 3, NULL));

	//Empty string with a count one: 0 + 1 is one past the end of a 0-length string
	fillStr(buf, "", &str);

	err = c::Error_none();
	Test_assert(test, "eraseAtCount empty string count one", !c::CharString_eraseAtCount(&str, 0, 1, &err));
	Test_assert(test, "eraseAtCount empty string count one (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "eraseAtCount empty string count one (value)", c::CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "eraseAtCount empty string count one (null e_rr)", !c::CharString_eraseAtCount(&str, 0, 1, NULL));

	//The four base functions reject refs and NULL, value untouched
	c::CharString hello = c::CharString_createRefCStrConst("H");
	c::CharStringReplaceErase constErase = { &constRef, c::EStringCase_Sensitive, 0, 0 };
	c::CharStringReplaceErase plainErase = { &plainRef, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "erase const ref", !c::CharString_erase(&constErase, 'H', true));
	Test_assert(test, "erase const ref (value)", c::CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseAll const ref", !c::CharString_eraseAll(&constErase, 'H'));
	Test_assert(test, "eraseAll const ref (value)", c::CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseString const ref", !c::CharString_eraseString(&constErase, &hello, true));
	Test_assert(test, "eraseString const ref (value)", c::CharString_equalsCStringSensitive(&constRef, "Hello"));
	Test_assert(test, "eraseAllString const ref", !c::CharString_eraseAllString(&constErase, &hello));
	Test_assert(test, "eraseAllString const ref (value)", c::CharString_equalsCStringSensitive(&constRef, "Hello"));

	Test_assert(test, "erase plain ref", !c::CharString_erase(&plainErase, 'H', true));
	Test_assert(test, "erase plain ref (value)", c::CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseAll plain ref", !c::CharString_eraseAll(&plainErase, 'H'));
	Test_assert(test, "eraseAll plain ref (value)", c::CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseString plain ref", !c::CharString_eraseString(&plainErase, &hello, true));
	Test_assert(test, "eraseString plain ref (value)", c::CharString_equalsCStringSensitive(&plainRef, "Hello"));
	Test_assert(test, "eraseAllString plain ref", !c::CharString_eraseAllString(&plainErase, &hello));
	Test_assert(test, "eraseAllString plain ref (value)", c::CharString_equalsCStringSensitive(&plainRef, "Hello"));

	//NULL erase struct and NULL s
	c::CharStringReplaceErase nullS = { NULL, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "erase null erase", !c::CharString_erase(NULL, 'a', true));
	Test_assert(test, "eraseAll null erase", !c::CharString_eraseAll(NULL, 'a'));
	Test_assert(test, "eraseString null erase", !c::CharString_eraseString(NULL, &hello, true));
	Test_assert(test, "eraseAllString null erase", !c::CharString_eraseAllString(NULL, &hello));

	Test_assert(test, "erase null s", !c::CharString_erase(&nullS, 'a', true));
	Test_assert(test, "eraseAll null s", !c::CharString_eraseAll(&nullS, 'a'));
	Test_assert(test, "eraseString null s", !c::CharString_eraseString(&nullS, &hello, true));
	Test_assert(test, "eraseAllString null s", !c::CharString_eraseAllString(&nullS, &hello));

	//Empty and NULL needles are rejected, value untouched
	fillStr(buf, "abc", &str);
	c::CharString emptyNeedle = c::CharString_createRefCStrConst("");
	c::CharStringReplaceErase strErase = { &str, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "eraseString empty needle", !c::CharString_eraseString(&strErase, &emptyNeedle, true));
	Test_assert(test, "eraseString empty needle (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseString null other", !c::CharString_eraseString(&strErase, NULL, true));
	Test_assert(test, "eraseString null other (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString empty needle", !c::CharString_eraseAllString(&strErase, &emptyNeedle));
	Test_assert(test, "eraseAllString empty needle (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString null other", !c::CharString_eraseAllString(&strErase, NULL));
	Test_assert(test, "eraseAllString null other (value)", c::CharString_equalsCStringSensitive(&str, "abc"));

	//Window edges on erase/eraseString: off at the length, and len overflowing the string
	c::CharStringReplaceErase offEnd = { &str, c::EStringCase_Sensitive, 3, 0 };
	c::CharStringReplaceErase lenOverflow = { &str, c::EStringCase_Sensitive, 0, c::U64_MAX };

	Test_assert(test, "erase offset at length", !c::CharString_erase(&offEnd, 'a', true));
	Test_assert(test, "erase offset at length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "erase length overflow", !c::CharString_erase(&lenOverflow, 'a', true));
	Test_assert(test, "erase length overflow (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseString offset at length", !c::CharString_eraseString(&offEnd, &hello, true));
	Test_assert(test, "eraseString offset at length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseString length overflow", !c::CharString_eraseString(&lenOverflow, &hello, true));
	Test_assert(test, "eraseString length overflow (value)", c::CharString_equalsCStringSensitive(&str, "abc"));

	//The same window rows for eraseAll/eraseAllString: their check is off >= strl || len > strl - off
	c::CharStringReplaceErase offPast = { &str, c::EStringCase_Sensitive, 10, 0 };
	c::CharStringReplaceErase lenOnePast = { &str, c::EStringCase_Sensitive, 1, 3 };

	Test_assert(test, "eraseAll offset at length", !c::CharString_eraseAll(&offEnd, 'a'));
	Test_assert(test, "eraseAll offset at length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAll offset past length", !c::CharString_eraseAll(&offPast, 'a'));
	Test_assert(test, "eraseAll offset past length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAll length one past", !c::CharString_eraseAll(&lenOnePast, 'a'));
	Test_assert(test, "eraseAll length one past (value)", c::CharString_equalsCStringSensitive(&str, "abc"));

	//Refill between the two sub-blocks: every rejecting row above leaves the string untouched, so this
	//is a no-op on correct code, but it keeps each row's state independent of the row before it
	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAllString offset at length", !c::CharString_eraseAllString(&offEnd, &hello));
	Test_assert(test, "eraseAllString offset at length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString offset past length", !c::CharString_eraseAllString(&offPast, &hello));
	Test_assert(test, "eraseAllString offset past length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString length one past", !c::CharString_eraseAllString(&lenOnePast, &hello));
	Test_assert(test, "eraseAllString length one past (value)", c::CharString_equalsCStringSensitive(&str, "abc"));

	//Exact end: off + len == length is the last window inside the string, the erasure still happens
	c::CharStringReplaceErase exactEnd = { &str, c::EStringCase_Sensitive, 1, 2 };
	c::CharString bNeedle = c::CharString_createRefCStrConst("b");

	Test_assert(test, "eraseAll exact end accepted", c::CharString_eraseAll(&exactEnd, 'b'));
	Test_assert(test, "eraseAll exact end (value)", c::CharString_equalsCStringSensitive(&str, "ac"));
	Test_assert(test, "eraseAll exact end (byte)", str.ptr[c::CharString_length(str)] == '\0');

	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAllString exact end accepted", c::CharString_eraseAllString(&exactEnd, &bNeedle));
	Test_assert(test, "eraseAllString exact end (value)", c::CharString_equalsCStringSensitive(&str, "ac"));
	Test_assert(test, "eraseAllString exact end (byte)", str.ptr[c::CharString_length(str)] == '\0');

	//len == U64_MAX is past the end for any string; last, because under a dropped window check
	//these two rows would read past the string before the value assert could run
	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAll length U64_MAX", !c::CharString_eraseAll(&lenOverflow, 'a'));
	Test_assert(test, "eraseAll length U64_MAX (value)", c::CharString_equalsCStringSensitive(&str, "abc"));
	Test_assert(test, "eraseAllString length U64_MAX", !c::CharString_eraseAllString(&lenOverflow, &hello));
	Test_assert(test, "eraseAllString length U64_MAX (value)", c::CharString_equalsCStringSensitive(&str, "abc"));

	//eraseAll leaves the whole string erased NUL-terminated (the whole-is-char row)
	fillStr(buf, "lll", &str);
	c::CharStringReplaceErase allErase = { &str, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "eraseAll whole string erased", c::CharString_eraseAll(&allErase, 'l'));
	Test_assert(test, "eraseAll whole string erased (len)", c::CharString_length(str) == 0);
	Test_assert(test, "eraseAll whole string erased (nul)", c::CharString_isNullTerminated(str));
	Test_assert(test, "eraseAll whole string erased (byte)", str.ptr[0] == '\0');

	//Empty string: length 0, every entry point rejects it and leaves it untouched
	fillStr(buf, "", &str);

	Test_assert(test, "erase empty string", !c::CharString_erase(&strErase, 'a', true));
	Test_assert(test, "erase empty string (value)", c::CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "eraseAll empty string", !c::CharString_eraseAll(&strErase, 'a'));
	Test_assert(test, "eraseAll empty string (value)", c::CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "eraseString empty string", !c::CharString_eraseString(&strErase, &hello, true));
	Test_assert(test, "eraseString empty string (value)", c::CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "eraseAllString empty string", !c::CharString_eraseAllString(&strErase, &hello));
	Test_assert(test, "eraseAllString empty string (value)", c::CharString_equalsCStringSensitive(&str, ""));

	//popEnd / popEndCount on a 0-length string: length - count wraps U64, eraseAtCount reports OutOfBounds
	fillStr(buf, "", &str);

	err = c::Error_none();
	Test_assert(test, "popEnd empty string", !c::CharString_popEnd(&str, &err));
	Test_assert(test, "popEnd empty string (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "popEnd empty string (value)", c::CharString_equalsCStringSensitive(&str, ""));

	err = c::Error_none();
	Test_assert(test, "popEndCount empty string", !c::CharString_popEndCount(&str, 1, &err));
	Test_assert(test, "popEndCount empty string (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "popEndCount empty string (value)", c::CharString_equalsCStringSensitive(&str, ""));

	//popEndCount exact fit (count == length erases the whole string) and one past it (wraps, rejected)
	fillStr(buf, "abc", &str);

	Test_assert(test, "popEndCount whole string", c::CharString_popEndCount(&str, 3, &err));
	Test_assert(test, "popEndCount whole string (value)", c::CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "popEndCount whole string (byte)", str.ptr[c::CharString_length(str)] == '\0');

	fillStr(buf, "abc", &str);

	err = c::Error_none();
	Test_assert(test, "popEndCount one past length", !c::CharString_popEndCount(&str, 4, &err));
	Test_assert(test, "popEndCount one past length (code)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "popEndCount one past length (value)", c::CharString_equalsCStringSensitive(&str, "abc"));

	//popEnd on a single-char string erases it
	fillStr(buf, "x", &str);

	Test_assert(test, "popEnd single char", c::CharString_popEnd(&str, &err));
	Test_assert(test, "popEnd single char (value)", c::CharString_equalsCStringSensitive(&str, ""));
	Test_assert(test, "popEnd single char (byte)", str.ptr[c::CharString_length(str)] == '\0');

	//eraseAt inline
	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAt front", c::CharString_eraseAt(&str, 0, NULL));
	Test_assert(test, "eraseAt front (value)", c::CharString_equalsCStringSensitive(&str, "bc"));
	Test_assert(test, "eraseAt front (byte)", str.ptr[c::CharString_length(str)] == '\0');
	Test_assert(test, "eraseAt out of bounds", !c::CharString_eraseAt(&str, 5, NULL));

	fillStr(buf, "abc", &str);

	Test_assert(test, "eraseAt middle", c::CharString_eraseAt(&str, 1, &err));
	Test_assert(test, "eraseAt middle (value)", c::CharString_equalsCStringSensitive(&str, "ac"));
	Test_assert(test, "eraseAt middle (byte)", str.ptr[c::CharString_length(str)] == '\0');
}
