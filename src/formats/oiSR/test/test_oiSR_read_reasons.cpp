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

//formats/oiSR/test/test_oiSR_read_reasons.cpp
//SRFile_read refusal reasons: every InvalidState sub id and every names-list InvalidParameter id.

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/container/buffer.h"
	#include "types/test/test.h"
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiSR/sr_file.h"
	#include "test_oiSR_shared.h"
}}

using namespace oxc::c;

struct RefusalRow {
	const C8 *name;
	Bool (*build)(Test *t, SRFile *sr);
	void (*edit)(SRFile &sr);
	U32 subId;
	EGenericError genericError;
};

//-fsanitize=function rejects calling the C builders through a pointer from C++, so the rows use these forwards

static Bool srRowMinimal(Test *t, SRFile *sr) {
	return srBuildMinimal(t, sr);
}

static Bool srRowSample(Test *t, SRFile *sr) {
	return srBuildSample(t, sr);
}

static Bool srRefusalIs(const Error &err, EGenericError genericError, U32 subId) {
	return err.genericError == genericError && err.paramId == 0 && err.errorSubId == subId;
}

static Bool srWriteToStream(Test *t, const SRFile *sr, const RefPtrType *type, StreamRef **s, U64 *off) {
	Bool ok = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, type, s, &t->err);
	return ok && SRFile_write(sr, t->alloc, *s, off, &t->err);
}

static Bool srWriteReadBack(Test *t, const SRFile *sr, const RefPtrType *type, SRFile *result, Error *err) {

	StreamRef *s = nullptr;
	U64 off = 0, ro = 0;
	Bool ok = srWriteToStream(t, sr, type, &s, &off) && SRFile_read(s, &ro, false, t->alloc, result, err);

	RefPtr_dec(&s);
	return ok;
}

static void assertRefusal(Test *t, const RefPtrType *type, const RefusalRow *row) {

	SRFile sr{}, result{};
	Error err = Error_none();
	Bool built = row->build(t, &sr);

	if(built && row->edit)
		row->edit(sr);

	if(built)
		srWriteReadBack(t, &sr, type, &result, &err);

	Test_assert(t, row->name, srRefusalIs(err, row->genericError, row->subId));

	SRFile_free(&result, t->alloc);
	SRFile_free(&sr, t->alloc);
}

static void assertTamper(Test *t, const RefPtrType *type, const C8 *name, U64 byteOff, U8 orVal, U32 subId) {

	SRFile sr{}, result{};
	StreamRef *s = nullptr;
	Error err = Error_none();
	U64 off = 0, ro = 0;
	Bool ok = srBuildMinimal(t, &sr) && srWriteToStream(t, &sr, type, &s, &off);

	if(ok) {
		RefPtr_data(s, MemoryStream)->data.ptrNonConst[byteOff] |= orVal;
		SRFile_read(s, &ro, false, t->alloc, &result, &err);
	}

	Test_assert(t, name, srRefusalIs(err, EGenericError_InvalidState, subId));

	SRFile_free(&result, t->alloc);
	SRFile_free(&sr, t->alloc);
	RefPtr_dec(&s);
}

static void assertTrailing(Test *t, const RefPtrType *type) {

	SRFile sr{}, result{};
	StreamRef *s = nullptr;
	Error err = Error_none();
	U64 off = 0, ro = 0;
	U8 zeros[16]{};
	Bool ok = srBuildMinimal(t, &sr) && srWriteToStream(t, &sr, type, &s, &off);

	if(ok && Stream_write(&RefPtr_data(s, MemoryStream)->parent, off, 16, Buffer_createRef(zeros, 16), t->alloc, &err))
		SRFile_read(s, &ro, false, t->alloc, &result, &err);

	Test_assert(t, "trailing data", srRefusalIs(err, EGenericError_InvalidState, 42));

	SRFile_free(&result, t->alloc);
	SRFile_free(&sr, t->alloc);
	RefPtr_dec(&s);
}

static Bool srBuildPair(Test *t, SRFile *sr) {

	if(!srBuildMinimal(t, sr))
		return false;

	sr->nodes.ptrNonConst[0].type = ESRNodeType_Struct;
	return true;
}

static Bool srAddNodeAndSymbol(Test *t, SRFile *sr, U8 type) {

	SRNode node = { .nameId = U32_MAX, .parent = U32_MAX, .fwdBckDeclareNode = U32_MAX, .type = type };
	SRSymbol sym = { .fileNameId = U32_MAX, .line = 7, .lineCount = 1, .columnStart = 1, .columnEnd = 8 };

	return ListSRNode_pushBack(&sr->nodes, node, t->alloc, &t->err) &&
		ListSRSymbol_pushBack(&sr->symbols, sym, t->alloc, &t->err);
}

static Bool srBuildFwdAnnoPair(Test *t, SRFile *sr) {

	if(!srBuildPair(t, sr))
		return false;

	if(!ListSRAnnotation_pushBack(&sr->annotations, SRAnnotation{ .nameId = 0, .isBuiltin = true }, t->alloc, &t->err))
		return false;

	SRNode &n = sr->nodes.ptrNonConst[0];
	n.flags |= ESRNodeFlag_IsFwdDeclare;
	n.fwdBckDeclareNode = 1;
	n.annotationStart = 0;
	n.annotationCount = 1;
	return true;
}

static Bool srBuildSampleRegister(Test *t, SRFile *sr) {

	if(!srBuildSample(t, sr) || !srAddNodeAndSymbol(t, sr, ESRNodeType_Register))
		return false;

	SRRegister reg = { .nodeId = 6, .type = ESRResourceType_TBuffer, .dimension = ESRResourceDimension_Texture2D,
		.returnType = ESRResourceReturnType_None, .arrayDimCount = 2, .arrayDimStart = 0 };
	return ListSRRegister_pushBack(&sr->registers, reg, t->alloc, &t->err);
}

static Bool srBuildSampleEnumValue(Test *t, SRFile *sr) {

	if(!srBuildSample(t, sr) || !srAddNodeAndSymbol(t, sr, ESRNodeType_EnumValue))
		return false;

	SREnumValue ev = { .nodeId = 6, .enumType = ESREnumType_U32 };
	return ListSREnumValue_pushBack(&sr->enumValues, ev, t->alloc, &t->err);
}

//Names DL created as Data instead of String
static Bool srBuildNamesAsData(Test *t, SRFile *sr) {

	if(!SRFile_create(ESRSettingsFlags_CreateNoReserve, ESRFeature_All, t->alloc, sr, &t->err))
		return false;

	DLFile_free(&sr->names, t->alloc);

	DLSettings settings{ .dataType = EDLDataType_Data, .flags = EDLSettingsFlags_HideMagicNumber };
	return DLFile_create(&settings, 0, t->alloc, &sr->names, &t->err);
}

//SRFile_write refuses a name that can't be read back, so the file is written with valid names first.
//The names oiDL is the last part of the file, so it's then written again at its own offset with the long name added.
static void assertLongName(Test *t, const RefPtrType *type, const C8 *name, U64 len, U32 subId) {

	SRFile sr{}, result{};
	StreamRef *s = nullptr;
	CharString str = CharString_createNull();
	Error err = Error_none();
	U64 off = 0, namesLen = 0, ro = 0;
	U32 id = 0;

	Bool ok = srBuildMinimal(t, &sr) && srWriteToStream(t, &sr, type, &s, &off) &&
		DLFile_write(&sr.names, t->alloc, nullptr, nullptr, I32x4_zero(), &namesLen, &t->err);

	U64 namesStart = off - namesLen;

	ok = ok &&
		CharString_create('x', len, t->alloc, &str, &t->err) &&
		SRFile_addString(&sr, &str, t->alloc, &id, &t->err) &&
		DLFile_write(&sr.names, t->alloc, s, nullptr, I32x4_zero(), &namesStart, &t->err);

	if(ok)
		SRFile_read(s, &ro, false, t->alloc, &result, &err);

	Test_assert(t, name, srRefusalIs(err, EGenericError_InvalidParameter, subId));

	CharString_free(&str, t->alloc);
	SRFile_free(&result, t->alloc);
	SRFile_free(&sr, t->alloc);
	RefPtr_dec(&s);
}

extern "C" void Test_SRReadReasons(Test *t) {

	Test_setModule(t, "SRFile read: refusal sub ids");
	const RefPtrType type = MemoryStream_makeType(t->alloc);

	static const RefusalRow rows[] = {
		{ "node type Count", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].type = ESRNodeType_Count; },
			4, EGenericError_InvalidState
		},
		{ "node interpolation Count", srRowMinimal,
			[](SRFile &s) { s.nodes.ptrNonConst[1].interpolation = ESRInterpolation_Count; },
			5, EGenericError_InvalidState
		},
		{ "node flag bit 5", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags = (U8) (ESRNodeFlag_ParamOut << 1); },
			6, EGenericError_InvalidState
		},
		{ "node nameId OOB", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].nameId = 1; },
			7, EGenericError_InvalidState
		},
		{ "node semanticId OOB", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].semanticId = 1; },
			8, EGenericError_InvalidState
		},
		{ "node parent not earlier", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].parent = 1; },
			9, EGenericError_InvalidState
		},
		{ "node childCount OOB", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].childCount = 2; },
			10, EGenericError_InvalidState
		},
		{ "node fwdBck OOB", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 9; },
			11, EGenericError_InvalidState
		},
		{ "node type Interface", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].type = ESRNodeType_Interface; },
			12, EGenericError_InvalidState
		},
		{ "fwd on namespace", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[0].flags |= ESRNodeFlag_IsFwdDeclare; },
			13, EGenericError_InvalidState
		},
		{ "HasReturn on struct", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_HasReturn; },
			14, EGenericError_InvalidState
		},
		{ "ParamReturn flag", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_ParamReturn; },
			15, EGenericError_InvalidState
		},
		{ "ParamIn on struct", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_ParamIn; },
			16, EGenericError_InvalidState
		},
		{ "node annotation range", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].annotationCount = 1; },
			17, EGenericError_InvalidState
		},
		{ "fwdBck links to itself", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 1; },
			18, EGenericError_InvalidState
		},
		{ "fwd link type mismatch", srRowMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 0; },
			19, EGenericError_InvalidState
		},
		{ "fwd link name mismatch", srRowSample, [](SRFile &s) { s.nodes.ptrNonConst[2].fwdBckDeclareNode = 3; },
			20, EGenericError_InvalidState
		},
		{ "fwd points backward", srBuildPair,
			[](SRFile &s) {
				s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_IsFwdDeclare;
				s.nodes.ptrNonConst[1].fwdBckDeclareNode = 0;
			},
			21, EGenericError_InvalidState
		},
		{ "fwd with annotations", srBuildFwdAnnoPair, nullptr, 22, EGenericError_InvalidState },
		{ "fwd with children", srBuildPair,
			[](SRFile &s) {
				s.nodes.ptrNonConst[0].flags |= ESRNodeFlag_IsFwdDeclare;
				s.nodes.ptrNonConst[0].fwdBckDeclareNode = 1;
			},
			23, EGenericError_InvalidState
		},
		{ "definition back-link", srBuildPair, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 0; },
			24, EGenericError_InvalidState
		},
		{ "symbol fileNameId OOB", srRowSample, [](SRFile &s) { s.symbols.ptrNonConst[0].fileNameId = 99; },
			25, EGenericError_InvalidState
		},
		{ "annotation nameId OOB", srRowSample, [](SRFile &s) { s.annotations.ptrNonConst[0].nameId = 99; },
			26, EGenericError_InvalidState
		},
		{ "register nodeId OOB", srBuildSampleRegister, [](SRFile &s) { s.registers.ptrNonConst[0].nodeId = 99; },
			27, EGenericError_InvalidState
		},
		{ "register type Count", srBuildSampleRegister,
			[](SRFile &s) { s.registers.ptrNonConst[0].type = ESRResourceType_Count; },
			28, EGenericError_InvalidState
		},
		{ "register arrayDim bad", srBuildSampleRegister, [](SRFile &s) { s.registers.ptrNonConst[0].arrayDimCount = 1; },
			29, EGenericError_InvalidState
		},
		{ "register arrayDim OOB", srBuildSampleRegister, [](SRFile &s) { s.registers.ptrNonConst[0].arrayDimCount = 3; },
			30, EGenericError_InvalidState
		},
		{ "enum value nodeId OOB", srBuildSampleEnumValue, [](SRFile &s) { s.enumValues.ptrNonConst[0].nodeId = 99; },
			31, EGenericError_InvalidState
		},
		{ "enum value type Count", srBuildSampleEnumValue,
			[](SRFile &s) { s.enumValues.ptrNonConst[0].enumType = ESREnumType_Count; },
			32, EGenericError_InvalidState
		},
		{ "type nodeId OOB", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].nodeId = 99; },
			33, EGenericError_InvalidState
		},
		{ "type on non-value node", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].nodeId = 0; },
			34, EGenericError_InvalidState
		},
		{ "type class Count", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].typeClass = ESRTypeClass_Count; },
			35, EGenericError_InvalidState
		},
		{ "type typeNameId OOB", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].typeNameId = 99; },
			36, EGenericError_InvalidState
		},
		{ "type displayNameId OOB", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].displayNameId = 99; },
			37, EGenericError_InvalidState
		},
		{ "type defNodeId OOB", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].defNodeId = 99; },
			38, EGenericError_InvalidState
		},
		{ "type baseNodeId OOB", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].baseNodeId = 99; },
			39, EGenericError_InvalidState
		},
		{ "type arrayDim disagree", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].arrayDimCount = 1; },
			40, EGenericError_InvalidState
		},
		{ "type arrayDimStart 2", srRowSample, [](SRFile &s) { s.types.ptrNonConst[0].arrayDimStart = 2; },
			41, EGenericError_InvalidState
		},
		{ "names not strings", srBuildNamesAsData, nullptr, 1, EGenericError_InvalidParameter }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		assertRefusal(t, &type, &rows[i]);

	assertLongName(t, &type, "name over medLen not loaded", DLFile_medLen + 1, 2);
	assertLongName(t, &type, "name length 32768", DLFile_smallLen, 3);

	assertTamper(t, &type, "corrupt magic", 0, 0xFF, 0);
	assertTamper(t, &type, "wrong version", 4, 0xFF, 1);
	assertTamper(t, &type, "unsupported feature bit", 10, 0x02, 2);
	assertTamper(t, &type, "symbol flag without feature", 5, 0x01, 3);
	assertTrailing(t, &type);

	//Malformed SRFile with OOB indices must not read out of bounds in SRFile_print or SRFile_findNodeByName

	{
		SRFile bad{};

		SRNode n0 = {
			.nameId = 99, .semanticId = 99, .parent = 99, .fwdBckDeclareNode = U32_MAX,
			.annotationStart = U32_MAX, .annotationCount = 2, .type = ESRNodeType_Variable
		};

		SRSymbol s0 = { .fileNameId = 99, .line = 1, .lineCount = 1, .columnStart = 1, .columnEnd = 2 };

		SRType t0{};
		t0.nodeId = 0;
		t0.typeNameId = 99;
		t0.displayNameId = 99;
		t0.defNodeId = U32_MAX;
		t0.baseNodeId = 0;
		t0.typeClass = ESRTypeClass_Scalar;
		SRAnnotation a0 = { .nameId = 99, .isBuiltin = false };

		bad.flags = ESRSettingsFlags_HasSymbols;

		const Bool builtBad =
			ListSRNode_pushBack(&bad.nodes, n0, t->alloc, &t->err) &&
			ListSRSymbol_pushBack(&bad.symbols, s0, t->alloc, &t->err) &&
			ListSRType_pushBack(&bad.types, t0, t->alloc, &t->err) &&
			ListSRAnnotation_pushBack(&bad.annotations, a0, t->alloc, &t->err);

		if(Test_assert(t, "build malformed SRFile", builtBad)) {
			CharString query = CharString_createRefCStrConst("x");
			Test_assert(t, "findNodeByName OOB nameId safe",
				SRFile_findNodeByName(&bad, query, ESRNodeType_Variable) == U32_MAX
			);

			SRFile_print(&bad, 0, true, true, t->alloc);
			bad.nodes.ptrNonConst[0].annotationStart = 0;
			SRFile_print(&bad, 0, true, true, t->alloc);

			//Non-string names DLFile union must not be read as entryStrings
			DLSettings dataSet = { .dataType = EDLDataType_Data, .flags = EDLSettingsFlags_HideMagicNumber };
			Buffer dataEntry = Buffer_createRefConst("abc", 3);
			const Bool builtData =
				DLFile_create(&dataSet, 0, t->alloc, &bad.names, &t->err) &&
				DLFile_addEntry(&bad.names, &dataEntry, t->alloc, &t->err);

			if(Test_assert(t, "build Data names DLFile", builtData)) {
				bad.nodes.ptrNonConst[0].nameId = 0;
				Test_assert(t, "findNodeByName rejects Data names",
					SRFile_findNodeByName(&bad, query, ESRNodeType_Variable) == U32_MAX
				);

				SRFile_print(&bad, 0, true, true, t->alloc);
			}
		}

		SRFile_free(&bad, t->alloc);
	}

	//Pre-populated auxiliary lists in output SRFile must be rejected without freeing caller allocations

	{
		SRFile src{}, filled{};
		StreamRef *s = nullptr;
		U64 off = 0, ro = 0;
		Error err = Error_none();

		if(srBuildMinimal(t, &src) && srWriteToStream(t, &src, &type, &s, &off)) {
			SRAnnotation ann = { .nameId = 0, .isBuiltin = true };

			if(Test_assert(t, "prep filled ann", ListSRAnnotation_pushBack(&filled.annotations, ann, t->alloc, &t->err))) {
				Test_assert(t, "create rejects pre-populated annotations",
					!SRFile_create(ESRSettingsFlags_None, ESRFeature_All, t->alloc, &filled, &err) &&
					err.genericError == EGenericError_InvalidOperation && filled.annotations.length == 1
				);

				err = Error_none();
				Test_assert(t, "createCopy rejects pre-populated annotations",
					!SRFile_createCopy(&src, t->alloc, &filled, &err) &&
					err.genericError == EGenericError_InvalidParameter && filled.annotations.length == 1
				);

				err = Error_none();
				Test_assert(t, "read rejects pre-populated annotations",
					!SRFile_read(s, &ro, false, t->alloc, &filled, &err) &&
					err.genericError == EGenericError_InvalidParameter && filled.annotations.length == 1
				);
			}
		}

		SRFile_free(&filled, t->alloc);
		SRFile_free(&src, t->alloc);
		RefPtr_dec(&s);
	}
}
