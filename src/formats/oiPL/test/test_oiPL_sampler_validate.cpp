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

//formats/oiPL/test/test_oiPL_sampler_validate.cpp

//string.hpp leads so the wrapper discipline holds; <stdlib.h> must first appear at global
// scope, since the vec4.h chain would otherwise pull it into the namespace block below
#include "types/container/string.hpp"
#include <stdlib.h>
#include <stddef.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/basic_alloc.h"
	#include "types/base/string_read_helper.h"
	#include "types/base/buffer_base.h"
	#include "types/base/error.h"
	#include "formats/oiPL/pl_file.h"
}}

using namespace oxc::c;

//Refusal rows for PLSamplerInfo_validate, one field of an otherwise valid all zero sampler
// out of range; each row carries the subId the validator has to report for that field
typedef struct PLRefusalRow {
	const C8 *label;        //Names the case in the assert section
	PLSamplerInfo sampler;  //The valid sampler with exactly one field out of range
	U32 subId;              //The error subId PLSamplerInfo_validate has to report for this field
} PLRefusalRow;

static const PLRefusalRow PLRefusalRows[] = {
	{ "filter 8 (All + 1)", PLSamplerInfo { .filter = 8 }, 0 },
	{ "filter 0xFF", PLSamplerInfo { .filter = 255 }, 0 },
	{ "addressU 4 (Count)", PLSamplerInfo { .addressU = 4 }, 1 },
	{ "addressV 4 (Count)", PLSamplerInfo { .addressV = 4 }, 1 },
	{ "addressW 4 (Count)", PLSamplerInfo { .addressW = 4 }, 1 },
	{ "addressU 0xFF", PLSamplerInfo { .addressU = 255 }, 1 },
	{ "padding 1", PLSamplerInfo { .padding = 1 }, 2 },
	{ "padding 0xFF", PLSamplerInfo { .padding = 255 }, 2 },
	{ "aniso 17 (16 + 1)", PLSamplerInfo { .aniso = 17 }, 3 },
	{ "aniso 0xFF", PLSamplerInfo { .aniso = 255 }, 3 },
	{ "borderColor 5 (Count)", PLSamplerInfo { .borderColor = 5 }, 4 },
	{ "borderColor 0xFF", PLSamplerInfo { .borderColor = 255 }, 4 },
	{ "compare 8 (Count)", PLSamplerInfo { .comparisonFunction = 8 }, 5 },
	{ "compare 0xFF", PLSamplerInfo { .comparisonFunction = 255 }, 5 },
};

//The enum limits the refusal rows target: filter All = 7, address Count = 4, border Count = 5,
// compare Count = 8, as the headers document them
extern "C" void Test_PLSamplerEnumValues(Test *t) {

	Test_setModule(t, "PLSamplerInfo: the enum limits match the documented oiPL ranges");

	Test_assert(t, "filterAll", ESamplerFilterMode_All == 7);
	Test_assert(t, "filterLinear", ESamplerFilterMode_Linear == 7);
	Test_assert(t, "filterPropertyCount", ESamplerFilterMode_PropertyCount == 3);
	Test_assert(t, "addressCount", ESamplerAddressMode_Count == 4);
	Test_assert(t, "borderCount", ESamplerBorderColor_Count == 5);
	Test_assert(t, "compareCount", ECompareOp_Count == 8);
}

//Every value the headers and docs document as valid has to pass, with e_rr set and
// with e_rr NULL; a success must leave e_rr alone.
extern "C" void Test_PLSamplerValidateValid(Test *t) {

	Test_setModule(t, "PLSamplerInfo_validate: every documented valid value passes");

	//The default: every field at its lowest valid value. Test_assert also requires
	// t->err to be at none, so this row checks that a success leaves e_rr alone
	PLSamplerInfo sampler = { };

	t->err = Error_none();

	Test_assert(t, "default", PLSamplerInfo_validate(&sampler, &t->err));

	//filter is a bitset of three linear properties, so every combination from 0 to 7
	// is valid, not only the named enum values
	PLSamplerInfo filterBitset = { .filter = ESamplerFilterMode_LinearMagMinNearestMip };
	PLSamplerInfo filterLinear = { .filter = ESamplerFilterMode_Linear };

	Test_assert(t, "filterBitset", PLSamplerInfo_validate(&filterBitset, NULL));
	Test_assert(t, "filterLinear", PLSamplerInfo_validate(&filterLinear, NULL));

	//aniso 0 means no anisotropy and 1-16 that level; 16 is the documented maximum
	PLSamplerInfo aniso1 = { .aniso = 1 };
	PLSamplerInfo aniso16 = { .aniso = 16 };

	Test_assert(t, "aniso1", PLSamplerInfo_validate(&aniso1, NULL));
	Test_assert(t, "aniso16", PLSamplerInfo_validate(&aniso16, NULL));

	//every address axis at its highest mode
	PLSamplerInfo addressed = { };

	addressed.addressU = ESamplerAddressMode_ClampToBorder;
	addressed.addressV = ESamplerAddressMode_ClampToBorder;
	addressed.addressW = ESamplerAddressMode_ClampToBorder;

	Test_assert(t, "addressClampToBorder", PLSamplerInfo_validate(&addressed, NULL));

	//The two reserved integer border colors pass the validator: the docs refuse them
	// at sampler creation, which is the device side, not this function
	PLSamplerInfo reservedBlack = { .borderColor = ESamplerBorderColor_ReservedOpaqueBlackInt };
	PLSamplerInfo reservedWhite = { .borderColor = ESamplerBorderColor_ReservedOpaqueWhiteInt };

	Test_assert(t, "borderReservedBlack", PLSamplerInfo_validate(&reservedBlack, NULL));
	Test_assert(t, "borderReservedWhite", PLSamplerInfo_validate(&reservedWhite, NULL));

	//The comparison op at its last value, with the comparison enabled
	PLSamplerInfo compared = { };

	compared.comparisonFunction = ECompareOp_Never;
	compared.enableComparison = true;

	Test_assert(t, "compareNever", PLSamplerInfo_validate(&compared, NULL));

	//A fully populated sampler with real lod values passes; the F16 bits hold
	// -2.5, 0.5 and 10.0
	PLSamplerInfo populated = { };

	populated.filter = ESamplerFilterMode_Linear;
	populated.addressU = ESamplerAddressMode_Repeat;
	populated.addressV = ESamplerAddressMode_MirrorRepeat;
	populated.addressW = ESamplerAddressMode_ClampToEdge;
	populated.aniso = 8;
	populated.borderColor = ESamplerBorderColor_OpaqueWhiteFloat;
	populated.comparisonFunction = ECompareOp_Gt;
	populated.enableComparison = true;
	populated.mipBias = 0xC100;
	populated.minLod = 0x3800;
	populated.maxLod = 0x4900;

	Test_assert(t, "populated", PLSamplerInfo_validate(&populated, NULL));
}

//One field at a time out of range: the validator has to refuse, report the field's subId,
// leave the input untouched, and survive e_rr NULL.
extern "C" void Test_PLSamplerValidateRefusals(Test *t) {

	Test_setModule(t, "PLSamplerInfo_validate: one field at a time out of range is refused");

	for(U64 i = 0; i < sizeof(PLRefusalRows) / sizeof(PLRefusalRows[0]); ++i) {

		const PLRefusalRow *row = &PLRefusalRows[i];
		PLSamplerInfo sampler = row->sampler;
		const PLSamplerInfo before = sampler;

		//A local Error, since Test_assert clears t->err after every row
		Error error = Error_none();

		const Bool refused = !PLSamplerInfo_validate(&sampler, &error);

		Test_assert(t, row->label, refused);
		Test_assert(t, row->label, error.genericError == EGenericError_InvalidState);
		Test_assert(t, row->label, error.errorSubId == row->subId);

		const Buffer beforeBytes = Buffer_createRefConst(&before, sizeof(before));
		const Buffer afterBytes = Buffer_createRefConst(&sampler, sizeof(sampler));

		Test_assert(t, row->label, Buffer_eq(beforeBytes, afterBytes));

		//The refusal must not need the error
		Test_assert(t, row->label, !PLSamplerInfo_validate(&sampler, NULL));
	}

	//A Bool can only hold 0 or 1, so the invalid enableComparison state is laid as
	// the raw stored byte; PLFile_read memcpys such a byte straight out of a file
	PLSamplerInfo comparison = { };

	((U8 *) &comparison)[offsetof(PLSamplerInfo, enableComparison)] = 2;

	Error comparisonError = Error_none();

	const Bool comparisonRefused = !PLSamplerInfo_validate(&comparison, &comparisonError);

	Test_assert(t, "enableComparison 2", comparisonRefused);
	Test_assert(t, "enableComparison 2", comparisonError.genericError == EGenericError_InvalidState);
	Test_assert(t, "enableComparison 2", comparisonError.errorSubId == 6);
	Test_assert(t, "enableComparison 2", !PLSamplerInfo_validate(&comparison, NULL));

	//A NULL sampler is refused as a null pointer, with and without the error
	Error nullError = Error_none();

	const Bool nullRefused = !PLSamplerInfo_validate(NULL, &nullError);

	Test_assert(t, "nullSampler", nullRefused);
	Test_assert(t, "nullSampler", nullError.genericError == EGenericError_NullPointer);
	Test_assert(t, "nullSampler", nullError.errorSubId == 0);
	Test_assert(t, "nullSampler with NULL e_rr", !PLSamplerInfo_validate(NULL, NULL));
}

//Creates one real file with a pooled string and pushes it into the list; the
// allocation stays tracked, so the suite end leak check sees whatever survives.
static Bool pushPLFile(Test *t, ListPLFile *files, const C8 *name) {

	PLFile pl = { };

	t->err = Error_none();

	if(!PLFile_create(EPLSettingsFlags_None, t->alloc, &pl, &t->err))
		return false;

	CharString str = CharString_createRefCStrConst(name);
	U32 id = U32_MAX;

	if(!PLFile_addString(&pl, &str, t->alloc, &id, &t->err)) {

		PLFile_free(&pl, t->alloc);
		return false;
	}

	const Bool pushed = ListPLFile_pushBack(files, pl, t->alloc, &t->err);

	if(!pushed)
		PLFile_free(&pl, t->alloc);

	return pushed;
}

//ListPLFile_freeUnderlying frees every file in the list and then the list itself;
//the suite end leak check is what proves the per file frees actually happened.
extern "C" void Test_PLListFreeUnderlying(Test *t) {

	Test_setModule(t, "ListPLFile_freeUnderlying: frees every file and zeroes the list");

	//NULL is a no-op: this call is only a crash guard, so it carries no assert.
	ListPLFile_freeUnderlying(NULL, t->alloc);

	//An empty list is zeroed
	ListPLFile empty = { };

	ListPLFile_freeUnderlying(&empty, t->alloc);

	Test_assert(t, "empty list zeroed", empty.length == 0 && empty.ptr == NULL);

	//Three real files, each with a pooled string, pushed into one list
	ListPLFile files = { };

	const Bool verts = pushPLFile(t, &files, "verts");
	const Bool pixels = pushPLFile(t, &files, "pixels");
	const Bool names = pushPLFile(t, &files, "names");

	Test_assert(t, "three files in the list", verts && pixels && names && files.length == 3);

	//Frees all three files and the list buffer; any allocation left live fails the
	// suite end leak check
	ListPLFile_freeUnderlying(&files, t->alloc);

	Test_assert(t, "list zeroed", files.length == 0 && files.ptr == NULL);
}
