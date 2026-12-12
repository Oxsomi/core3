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
	#include "formats/oiSR/sr_file.h"
	#include "test_oiSR_shared.h"
}}

using namespace oxc::c;

static const EGenericError kInvalidState = EGenericError_InvalidState;
static const EGenericError kInvalidParameter = EGenericError_InvalidParameter;

struct RefusalRow {
	const C8 *name;
	Bool (*build)(Test *t, SRFile *sr);
	void (*edit)(SRFile &sr);
	U32 subId;
	EGenericError genericError;
};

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

static Bool srBuildNameLen(Test *t, SRFile *sr, U64 len) {

	if(!srBuildMinimal(t, sr))
		return false;

	CharString s = CharString_createNull();
	U32 id = 0;
	Bool ok = CharString_create('x', len, t->alloc, &s, &t->err) && SRFile_addString(sr, &s, t->alloc, &id, &t->err);
	CharString_free(&s, t->alloc);
	return ok;
}

static Bool srBuildNameAtLimit(Test *t, SRFile *sr) { return srBuildNameLen(t, sr, DLFile_smallLen); }

static Bool srBuildNameOverLimit(Test *t, SRFile *sr) { return srBuildNameLen(t, sr, DLFile_medLen + 1); }

extern "C" void Test_SRReadReasons(Test *t) {

	Test_setModule(t, "SRFile read: refusal sub ids");
	const RefPtrType type = MemoryStream_makeType(t->alloc);

	static const RefusalRow rows[] = {
		{ "node type Count", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].type = ESRNodeType_Count; },
			4, kInvalidState },
		{ "node interpolation Count", srBuildMinimal,
			[](SRFile &s) { s.nodes.ptrNonConst[1].interpolation = ESRInterpolation_Count; }, 5, kInvalidState },
		{ "node flag bit 5", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags = (U8) (ESRNodeFlag_ParamOut << 1); },
			6, kInvalidState },
		{ "node nameId OOB", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].nameId = 1; }, 7, kInvalidState },
		{ "node semanticId OOB", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].semanticId = 1; }, 8, kInvalidState },
		{ "node parent not earlier", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].parent = 1; }, 9, kInvalidState },
		{ "node childCount OOB", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].childCount = 2; }, 10, kInvalidState },
		{ "node fwdBck OOB", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 9; },
			11, kInvalidState },
		{ "node type Interface", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].type = ESRNodeType_Interface; },
			12, kInvalidState },
		{ "fwd on namespace", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[0].flags |= ESRNodeFlag_IsFwdDeclare; },
			13, kInvalidState },
		{ "HasReturn on struct", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_HasReturn; },
			14, kInvalidState },
		{ "ParamReturn flag", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_ParamReturn; },
			15, kInvalidState },
		{ "ParamIn on struct", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_ParamIn; },
			16, kInvalidState },
		{ "node annotation range", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].annotationCount = 1; },
			17, kInvalidState },
		{ "fwdBck links to itself", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 1; },
			18, kInvalidState },
		{ "fwd link type mismatch", srBuildMinimal, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 0; },
			19, kInvalidState },
		{ "fwd link name mismatch", srBuildSample, [](SRFile &s) { s.nodes.ptrNonConst[2].fwdBckDeclareNode = 3; },
			20, kInvalidState },
		{ "fwd points backward", srBuildPair,
			[](SRFile &s) {
				s.nodes.ptrNonConst[1].flags |= ESRNodeFlag_IsFwdDeclare;
				s.nodes.ptrNonConst[1].fwdBckDeclareNode = 0;
			}, 21, kInvalidState },
		{ "fwd with annotations", srBuildFwdAnnoPair, nullptr, 22, kInvalidState },
		{ "fwd with children", srBuildPair,
			[](SRFile &s) {
				s.nodes.ptrNonConst[0].flags |= ESRNodeFlag_IsFwdDeclare;
				s.nodes.ptrNonConst[0].fwdBckDeclareNode = 1;
			}, 23, kInvalidState },
		{ "definition back-link", srBuildPair, [](SRFile &s) { s.nodes.ptrNonConst[1].fwdBckDeclareNode = 0; },
			24, kInvalidState },
		{ "symbol fileNameId OOB", srBuildSample, [](SRFile &s) { s.symbols.ptrNonConst[0].fileNameId = 99; },
			25, kInvalidState },
		{ "annotation nameId OOB", srBuildSample, [](SRFile &s) { s.annotations.ptrNonConst[0].nameId = 99; },
			26, kInvalidState },
		{ "register nodeId OOB", srBuildSampleRegister, [](SRFile &s) { s.registers.ptrNonConst[0].nodeId = 99; },
			27, kInvalidState },
		{ "register type Count", srBuildSampleRegister,
			[](SRFile &s) { s.registers.ptrNonConst[0].type = ESRResourceType_Count; }, 28, kInvalidState },
		{ "register arrayDim bad", srBuildSampleRegister, [](SRFile &s) { s.registers.ptrNonConst[0].arrayDimCount = 1; },
			29, kInvalidState },
		{ "register arrayDim OOB", srBuildSampleRegister, [](SRFile &s) { s.registers.ptrNonConst[0].arrayDimCount = 3; },
			30, kInvalidState },
		{ "enum value nodeId OOB", srBuildSampleEnumValue, [](SRFile &s) { s.enumValues.ptrNonConst[0].nodeId = 99; },
			31, kInvalidState },
		{ "enum value type Count", srBuildSampleEnumValue,
			[](SRFile &s) { s.enumValues.ptrNonConst[0].enumType = ESREnumType_Count; }, 32, kInvalidState },
		{ "type nodeId OOB", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].nodeId = 99; }, 33, kInvalidState },
		{ "type on non-value node", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].nodeId = 0; }, 34, kInvalidState },
		{ "type class Count", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].typeClass = ESRTypeClass_Count; },
			35, kInvalidState },
		{ "type typeNameId OOB", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].typeNameId = 99; }, 36, kInvalidState },
		{ "type displayNameId OOB", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].displayNameId = 99; },
			37, kInvalidState },
		{ "type defNodeId OOB", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].defNodeId = 99; }, 38, kInvalidState },
		{ "type baseNodeId OOB", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].baseNodeId = 99; }, 39, kInvalidState },
		{ "type arrayDim disagree", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].arrayDimCount = 1; },
			40, kInvalidState },
		{ "type arrayDimStart 2", srBuildSample, [](SRFile &s) { s.types.ptrNonConst[0].arrayDimStart = 2; },
			41, kInvalidState },
		{ "names not strings", srBuildNamesAsData, nullptr, 1, kInvalidParameter },
		{ "name over medLen not loaded", srBuildNameOverLimit, nullptr, 2, kInvalidParameter },
		{ "name length 32768", srBuildNameAtLimit, nullptr, 3, kInvalidParameter }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		assertRefusal(t, &type, &rows[i]);

	assertTamper(t, &type, "corrupt magic", 0, 0xFF, 0);
	assertTamper(t, &type, "wrong version", 4, 0xFF, 1);
	assertTamper(t, &type, "unsupported feature bit", 10, 0x02, 2);
	assertTamper(t, &type, "symbol flag without feature", 5, 0x01, 3);
	assertTrailing(t, &type);
}
