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

//formats/json/test/test_json_refusals.cpp
//Which refusal each JsonWriter misuse returns, and the exact bytes of escapes, keys and number edges.

#include "types/base/c8.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/json/json_writer.h"
	#include "types/base/constants.h"
	#include "types/container/string.h"
	#include "types/base/string_read_helper.h"
}}

using namespace oxc::c;

struct Refusal {
	const C8 *name;
	Bool (*call)(JsonWriter *w, Error *e);
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
};

//Refused calls and the error each returns
static const Refusal refusals[] = {
	{ "beginObject with a NULL writer",
		[](JsonWriter *, Error *e) -> Bool {
			return !JsonWriter_beginObject(NULL, e);
		},
		EGenericError_NullPointer, 0, 0
	},
	{ "beginObject with a NULL out",
		[](JsonWriter *w, Error *e) -> Bool {
			w->out = NULL;
			return !JsonWriter_beginObject(w, e);
		},
		EGenericError_NullPointer, 0, 0
	},
	{ "a value without a key inside an object",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginObject(w, e);
			return !JsonWriter_u64(w, 1, e);
		},
		EGenericError_InvalidState, 0, 0
	},

	{ "a second root value",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_u64(w, 1, e);
			const U64 at = CharString_length(*w->out);
			const Bool refused = !JsonWriter_u64(w, 2, e);
			return refused && CharString_length(*w->out) == at;
		},
		EGenericError_InvalidState, 0, 1
	},

	{ "a key outside any container",
		[](JsonWriter *w, Error *e) -> Bool {
			return !JsonWriter_key(w, "k", e);
		},
		EGenericError_InvalidState, 0, 0
	},

	{ "a key inside an array",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginArray(w, e);
			const U64 at = CharString_length(*w->out);
			const Bool refused = !JsonWriter_key(w, "k", e);
			return refused && CharString_length(*w->out) == at;
		},
		EGenericError_InvalidState, 0, 0
	},

	{ "a second key while a value is due",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginObject(w, e);
			JsonWriter_key(w, "k", e);
			return !JsonWriter_key(w, "again", e);
		},
		EGenericError_InvalidState, 0, 1
	},
	{ "endObject with nothing open",
		[](JsonWriter *w, Error *e) -> Bool {
			return !JsonWriter_endObject(w, e);
		},
		EGenericError_InvalidState, 0, 0
	},
	{ "endArray on an object",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginObject(w, e);
			return !JsonWriter_endArray(w, e);
		},
		EGenericError_InvalidState, 0, 1
	},
	{ "endObject on an array",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginArray(w, e);
			return !JsonWriter_endObject(w, e);
		},
		EGenericError_InvalidState, 0, 1
	},
	{ "endObject while a key's value is due",
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginObject(w, e);
			JsonWriter_key(w, "k", e);
			return !JsonWriter_endObject(w, e);
		},
		EGenericError_InvalidState, 0, 2
	},
	{ "key(NULL)",
		[](JsonWriter *w, Error *e) -> Bool {
			return !JsonWriter_key(w, NULL, e);
		},
		EGenericError_NullPointer, 1, 0
	},
	{ "raw(NULL)",
		[](JsonWriter *w, Error *e) -> Bool {
			return !JsonWriter_raw(w, NULL, e);
		},
		EGenericError_NullPointer, 1, 0
	},
	{ "fmt(NULL)",
		[](JsonWriter *w, Error *e) -> Bool {
			return !JsonWriter_fmt(w, e, NULL);
		},
		EGenericError_NullPointer, 2, 0
	},
	{ "fmt with a NULL writer",
		[](JsonWriter *, Error *e) -> Bool {
			return !JsonWriter_fmt(NULL, e, "%u", 7u);
		},
		EGenericError_NullPointer, 0, 0
	},

	{ "the 65th array names the depth",
		[](JsonWriter *w, Error *e) -> Bool {
			Bool opened = true;

			for(U64 i = 0; i < 64 && opened; ++i)
				opened = JsonWriter_beginArray(w, e);

			const Bool refused = !JsonWriter_beginArray(w, e);
			return refused && e->paramValue0 == 64 && e->paramValue1 == 64;
		},
		EGenericError_OutOfBounds, 0, 0
	}
};

struct Output {
	const C8 *name;
	Bool pretty;
	Bool (*write)(JsonWriter *w, Error *e);
	const C8 *expected;
};

//Exact bytes of one document each
static const Output outputs[] = {

	{ "refused value keeps object", false,
		[](JsonWriter *w, Error *e) -> Bool {
			JsonWriter_beginObject(w, e);
			const Bool refused = !JsonWriter_u64(w, 1, e);
			*e = Error_none();
			return refused && JsonWriter_key(w, "k", e) && JsonWriter_u64(w, 1, e) && JsonWriter_endObject(w, e);
		},
		"{\"k\":1}"
	},

	{ "short escapes", false,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginArray(w, e) &&
				JsonWriter_cstr(w, "\b\f\r\t", e) &&
				JsonWriter_endArray(w, e);
		},
		"[\"\\b\\f\\r\\t\"]"
	},
	{ "DEL and / stay raw", false,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginArray(w, e) &&
				JsonWriter_cstr(w, "\x7f/", e) &&
				JsonWriter_endArray(w, e);
		},
		"[\"\x7f/\"]"
	},
	{ "key escapes", false,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginObject(w, e) && JsonWriter_key(w, "k\"\\", e) && JsonWriter_u64(w, 1, e) &&
				JsonWriter_endObject(w, e);
		},
		"{\"k\\\"\\\\\":1}"
	},

	{ "non-finite as null", false,
		[](JsonWriter *w, Error *e) -> Bool {
			const U64 nanBits = 0x7FF8000000000000, posInfBits = 0x7FF0000000000000, negInfBits = 0xFFF0000000000000;
			const U32 f32NanBits = 0x7FC00000;
			F64 nan = 0, posInf = 0, negInf = 0;
			F32 f32Nan = 0;
			Buffer_memcpy(Buffer_createRef(&nan, sizeof(nan)), Buffer_createRefConst(&nanBits, sizeof(nanBits)));
			Buffer_memcpy(Buffer_createRef(&posInf, sizeof(posInf)), Buffer_createRefConst(&posInfBits, sizeof(posInfBits)));
			Buffer_memcpy(Buffer_createRef(&negInf, sizeof(negInf)), Buffer_createRefConst(&negInfBits, sizeof(negInfBits)));
			Buffer_memcpy(Buffer_createRef(&f32Nan, sizeof(f32Nan)), Buffer_createRefConst(&f32NanBits, sizeof(f32NanBits)));
			return JsonWriter_beginArray(w, e) &&
				JsonWriter_f64(w, nan, e) && JsonWriter_f64(w, posInf, e) && JsonWriter_f64(w, negInf, e) &&
				JsonWriter_f32(w, f32Nan, e) && JsonWriter_endArray(w, e);
		},
		"[null,null,null,null]"
	},

	{ "shortest digits", false,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginArray(w, e) &&
				JsonWriter_f64(w, -0.0, e) && JsonWriter_f32(w, 16777216.0f, e) && JsonWriter_f64(w, 1e-7, e) &&
				JsonWriter_endArray(w, e);
		},
		"[-0,16777216,1e-07]"
	},
	{ "fmt then value", false,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginArray(w, e) && JsonWriter_fmt(w, e, "%u", 7u) && JsonWriter_u64(w, 8, e) &&
				JsonWriter_endArray(w, e);
		},
		"[7,8]"
	},
	{ "empty hex and raw", false,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginObject(w, e) && JsonWriter_keyHex(w, "b", Buffer_createNull(), e) &&
				JsonWriter_keyRaw(w, "r", "0x10", e) && JsonWriter_endObject(w, e);
		},
		"{\"b\":\"\",\"r\":0x10}"
	},
	{ "pretty empty array", true,
		[](JsonWriter *w, Error *e) -> Bool {
			return JsonWriter_beginArray(w, e) && JsonWriter_beginArray(w, e) && JsonWriter_endArray(w, e) &&
				JsonWriter_u64(w, 1, e) && JsonWriter_endArray(w, e);
		},
		"[\n\t[],\n\t1\n]"
	}
};

extern "C" void Test_jsonRefusals(Test *t) {

	Test_setModule(t, "JsonWriter/refusals");

	for(U64 i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i) {

		const Refusal *row = &refusals[i];
		CharString out = CharString_createNull();
		JsonWriter w = JsonWriter_create(&out, false, t->alloc);
		Error err = Error_none();

		const Bool refused = row->call(&w, &err);

		Test_assert(t, row->name, refused && err.genericError == row->genericError &&
			err.paramId == row->paramId && err.errorSubId == row->errorSubId
		);

		CharString_free(&out, t->alloc);
	}

	for(U64 i = 0; i < sizeof(outputs) / sizeof(outputs[0]); ++i) {

		const Output *row = &outputs[i];
		CharString out = CharString_createNull();
		JsonWriter w = JsonWriter_create(&out, row->pretty, t->alloc);
		Error err = Error_none();
		const CharString expected = CharString_createRefCStrConst(row->expected);

		Test_assert(t, row->name, row->write(&w, &err) && JsonWriter_isComplete(&w) &&
			CharString_equalsStringSensitive(&out, &expected)
		);

		CharString_free(&out, t->alloc);
	}

	//Verify fmt checks w->out and failed calls roll back output and state

	{
		CharString out = CharString_createNull();
		JsonWriter w = JsonWriter_create(NULL, false, NULL);
		Error err = Error_none();

		Test_assert(t, "fmt with NULL out",
			!JsonWriter_fmt(&w, &err, "%u", 1u) && err.genericError == EGenericError_NullPointer && err.paramId == 0
		);

		w = JsonWriter_create(&out, false, t->alloc);
		err = Error_none();
		Bool ok = JsonWriter_beginObject(&w, &err) && JsonWriter_keyU64(&w, "a", 1, &err);
		const U64 lenBefore = CharString_length(out);
		const Bool rawRefused = !JsonWriter_keyRaw(&w, "r", NULL, &err);
		const Bool rawRolledBack = rawRefused && err.genericError == EGenericError_NullPointer &&
			CharString_length(out) == lenBefore;

		err = Error_none();
		ok = ok && rawRolledBack && JsonWriter_endObject(&w, &err);
		const CharString expectA = CharString_createRefCStrConst("{\"a\":1}");
		Test_assert(t, "keyRaw(NULL) rolls back key", ok && CharString_equalsStringSensitive(&out, &expectA));
		CharString_free(&out, t->alloc);

		//At depth 64 inside an object, keyObject/keyArray must fail without leaving a dangling key
		out = CharString_createNull();
		w = JsonWriter_create(&out, false, t->alloc);
		err = Error_none();
		Bool nested = true;

		for(U64 i = 0; i < 63 && nested; ++i)
			nested = JsonWriter_beginArray(&w, &err);

		nested = nested && JsonWriter_beginObject(&w, &err);
		const U64 depthLen = CharString_length(out);
		const Bool koRefused = !JsonWriter_keyObject(&w, "k", &err) && err.genericError == EGenericError_OutOfBounds &&
			CharString_length(out) == depthLen;

		err = Error_none();
		const Bool kaRefused = !JsonWriter_keyArray(&w, "k", &err) && err.genericError == EGenericError_OutOfBounds &&
			CharString_length(out) == depthLen;

		err = Error_none();
		Bool closed = nested && koRefused && kaRefused && JsonWriter_endObject(&w, &err);

		for(U64 i = 0; i < 63 && closed; ++i)
			closed = JsonWriter_endArray(&w, &err);

		Test_assert(t, "keyObject/keyArray at max depth roll back", closed && JsonWriter_isComplete(&w));
		CharString_free(&out, t->alloc);
	}

	Test_setModule(t, NULL);
}
