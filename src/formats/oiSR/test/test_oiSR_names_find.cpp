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

//formats/oiSR/test/test_oiSR_names_find.cpp

//string.hpp leads so the wrapper discipline holds; <stdlib.h> must first appear at global
// scope, since the vec4.h chain would otherwise pull it into the namespace block below
#include "types/container/string.hpp"
#include <stdlib.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/oiSR/sr_file.h"
	#include "types/base/string_base.h"
	#include "types/base/constants.h"
	#include "types/base/string_read_helper.h"
}}

using namespace oxc::c;

//One expected-name row: the assert section (function + member) and the expected string.
//The tables below are checked against the sr_file.h enums for order, completeness, distinctness and non-emptiness.

typedef struct SRExpectedName {
	const C8 *section;
	const C8 *name;
} SRExpectedName;

//Expected name per enum value, in header enum order.

//ESREnumType: 6 values, _Count == 6, expected strings distinct and non-empty (checked by the script).
static const SRExpectedName srEnumTypeExpected[] = {
	{ "ESREnumType_name: U32", "uint" },
	{ "ESREnumType_name: I32", "int" },
	{ "ESREnumType_name: U64", "uint64_t" },
	{ "ESREnumType_name: I64", "int64_t" },
	{ "ESREnumType_name: U16", "uint16_t" },
	{ "ESREnumType_name: I16", "int16_t" },
};

//ESRInterpolation: 8 values, _Count == 8, expected strings distinct and non-empty (checked by the script).
static const SRExpectedName srInterpolationExpected[] = {
	{ "ESRInterpolation_name: Undefined", "Undefined" },
	{ "ESRInterpolation_name: Constant", "Constant" },
	{ "ESRInterpolation_name: Linear", "Linear" },
	{ "ESRInterpolation_name: LinearCentroid", "LinearCentroid" },
	{ "ESRInterpolation_name: LinearNoperspective", "LinearNoperspective" },
	{ "ESRInterpolation_name: LinearNoperspectiveCentroid", "LinearNoperspectiveCentroid" },
	{ "ESRInterpolation_name: LinearSample", "LinearSample" },
	{ "ESRInterpolation_name: LinearNoperspectiveSample", "LinearNoperspectiveSample" },
};

//ESRResourceType: 14 values, _Count == 14, expected strings distinct and non-empty (checked by the script).
static const SRExpectedName srResourceTypeExpected[] = {
	{ "ESRResourceType_name: CBuffer", "cbuffer" },
	{ "ESRResourceType_name: TBuffer", "tbuffer" },
	{ "ESRResourceType_name: Texture", "Texture" },
	{ "ESRResourceType_name: Sampler", "SamplerState" },
	{ "ESRResourceType_name: UAVRWTyped", "RWTexture" },
	{ "ESRResourceType_name: Structured", "StructuredBuffer" },
	{ "ESRResourceType_name: UAVRWStructured", "RWStructuredBuffer" },
	{ "ESRResourceType_name: ByteAddress", "ByteAddressBuffer" },
	{ "ESRResourceType_name: UAVRWByteAddress", "RWByteAddressBuffer" },
	{ "ESRResourceType_name: UAVAppendStructured", "AppendStructuredBuffer" },
	{ "ESRResourceType_name: UAVConsumeStructured", "ConsumeStructuredBuffer" },
	{ "ESRResourceType_name: UAVRWStructuredWithCounter", "RWStructuredBuffer(counter)" },
	{ "ESRResourceType_name: RaytracingAccelerationStructure", "RaytracingAccelerationStructure" },
	{ "ESRResourceType_name: UAVFeedbackTexture", "FeedbackTexture" },
};

//ESRTypeClass: 8 values, _Count == 8, expected strings distinct and non-empty (checked by the script).
static const SRExpectedName srTypeClassExpected[] = {
	{ "ESRTypeClass_name: Scalar", "Scalar" },
	{ "ESRTypeClass_name: Vector", "Vector" },
	{ "ESRTypeClass_name: MatrixRows", "MatrixRows" },
	{ "ESRTypeClass_name: MatrixColumns", "MatrixColumns" },
	{ "ESRTypeClass_name: Object", "Object" },
	{ "ESRTypeClass_name: Struct", "Struct" },
	{ "ESRTypeClass_name: InterfaceClass", "InterfaceClass" },
	{ "ESRTypeClass_name: InterfacePointer", "InterfacePointer" },
};

//Every value below nameCount: a non-empty string equal to its hand-table expectation (the row
// section names the function and the member). A NULL return fails the row without dereferencing.
static void srCheckNameRows(Test *t, U32 nameCount, const C8 *const *names, const SRExpectedName *expected) {

	for(U32 i = 0; i < nameCount; ++i) {

		CharString got = CharString_createRefCStrConst(names[i] ? names[i] : "");
		CharString exp = CharString_createRefCStrConst(expected[i].name);
		Bool rowOk = names[i] && names[i][0] && CharString_equalsStringSensitive(&got, &exp);

		Test_assert(t, expected[i].section, rowOk);
	}
}

//No two fetched names are equal (the section names the function).
static void srCheckNamesDistinct(Test *t, const C8 *section, U32 nameCount, const C8 *const *names) {

	Bool distinct = true;

	for(U32 i = 1; i < nameCount; ++i) {

		for(U32 k = 0; k < i; ++k) {

			CharString a = CharString_createRefCStrConst(names[i] ? names[i] : "");
			CharString b = CharString_createRefCStrConst(names[k] ? names[k] : "");

			if(CharString_equalsStringSensitive(&a, &b))
				distinct = false;
		}
	}

	Test_assert(t, section, distinct);
}

//Name tables of the four oiSR enums that mirror D3D/HLSL constructs: table size, one row per value,
// distinctness, and the "Invalid" fallback for _Count and 0xFF (the guard in each name function)
extern "C" void Test_ESRNameTables(Test *t) {

	Test_setModule(t, "oiSR: ESR name tables");

	//ESREnumType: mirror of D3D12_HLSL_ENUM_TYPE; the names are the HLSL integer spellings.
	{
		const C8 *names[ESREnumType_Count];

		for(U32 i = 0; i < ESREnumType_Count; ++i)
			names[i] = ESREnumType_name((ESREnumType) i);

		Test_assert(
			t, "ESREnumType_name: table size == _Count",
			sizeof(srEnumTypeExpected) / sizeof(srEnumTypeExpected[0]) == (U64) ESREnumType_Count
		);

		srCheckNameRows(t, ESREnumType_Count, names, srEnumTypeExpected);
		srCheckNamesDistinct(t, "ESREnumType_name: all values distinct", ESREnumType_Count, names);

		CharString inv = CharString_createRefCStrConst("Invalid");
		CharString atCount = CharString_createRefCStrConst(ESREnumType_name(ESREnumType_Count));
		CharString atFF = CharString_createRefCStrConst(ESREnumType_name((ESREnumType) 0xFF));

		Test_assert(t, "ESREnumType_name: Count is Invalid", CharString_equalsStringSensitive(&atCount, &inv));
		Test_assert(t, "ESREnumType_name: 0xFF is Invalid", CharString_equalsStringSensitive(&atFF, &inv));
	}

	//ESRInterpolation: mirror of D3D_INTERPOLATION_MODE; the names are the PascalCase qualifiers.
	{
		const C8 *names[ESRInterpolation_Count];

		for(U32 i = 0; i < ESRInterpolation_Count; ++i)
			names[i] = ESRInterpolation_name((ESRInterpolation) i);

		Test_assert(
			t, "ESRInterpolation_name: table size == _Count",
			sizeof(srInterpolationExpected) / sizeof(srInterpolationExpected[0]) == (U64) ESRInterpolation_Count
		);

		srCheckNameRows(t, ESRInterpolation_Count, names, srInterpolationExpected);
		srCheckNamesDistinct(t, "ESRInterpolation_name: all values distinct", ESRInterpolation_Count, names);

		CharString inv = CharString_createRefCStrConst("Invalid");
		CharString atCount = CharString_createRefCStrConst(ESRInterpolation_name(ESRInterpolation_Count));
		CharString atFF = CharString_createRefCStrConst(ESRInterpolation_name((ESRInterpolation) 0xFF));

		Test_assert(t, "ESRInterpolation_name: Count is Invalid", CharString_equalsStringSensitive(&atCount, &inv));
		Test_assert(t, "ESRInterpolation_name: 0xFF is Invalid", CharString_equalsStringSensitive(&atFF, &inv));
	}

	//ESRResourceType: mirror of D3D_SHADER_INPUT_TYPE; the names are the HLSL resource spellings.
	{
		const C8 *names[ESRResourceType_Count];

		for(U32 i = 0; i < ESRResourceType_Count; ++i)
			names[i] = ESRResourceType_name((ESRResourceType) i);

		Test_assert(
			t, "ESRResourceType_name: table size == _Count",
			sizeof(srResourceTypeExpected) / sizeof(srResourceTypeExpected[0]) == (U64) ESRResourceType_Count
		);

		srCheckNameRows(t, ESRResourceType_Count, names, srResourceTypeExpected);
		srCheckNamesDistinct(t, "ESRResourceType_name: all values distinct", ESRResourceType_Count, names);

		CharString inv = CharString_createRefCStrConst("Invalid");
		CharString atCount = CharString_createRefCStrConst(ESRResourceType_name(ESRResourceType_Count));
		CharString atFF = CharString_createRefCStrConst(ESRResourceType_name((ESRResourceType) 0xFF));

		Test_assert(t, "ESRResourceType_name: Count is Invalid", CharString_equalsStringSensitive(&atCount, &inv));
		Test_assert(t, "ESRResourceType_name: 0xFF is Invalid", CharString_equalsStringSensitive(&atFF, &inv));
	}

	//ESRTypeClass: mirror of D3D_SHADER_VARIABLE_CLASS; the names are the PascalCase classes.
	{
		const C8 *names[ESRTypeClass_Count];

		for(U32 i = 0; i < ESRTypeClass_Count; ++i)
			names[i] = ESRTypeClass_name((ESRTypeClass) i);

		Test_assert(
			t, "ESRTypeClass_name: table size == _Count",
			sizeof(srTypeClassExpected) / sizeof(srTypeClassExpected[0]) == (U64) ESRTypeClass_Count
		);

		srCheckNameRows(t, ESRTypeClass_Count, names, srTypeClassExpected);
		srCheckNamesDistinct(t, "ESRTypeClass_name: all values distinct", ESRTypeClass_Count, names);

		CharString inv = CharString_createRefCStrConst("Invalid");
		CharString atCount = CharString_createRefCStrConst(ESRTypeClass_name(ESRTypeClass_Count));
		CharString atFF = CharString_createRefCStrConst(ESRTypeClass_name((ESRTypeClass) 0xFF));

		Test_assert(t, "ESRTypeClass_name: Count is Invalid", CharString_equalsStringSensitive(&atCount, &inv));
		Test_assert(t, "ESRTypeClass_name: 0xFF is Invalid", CharString_equalsStringSensitive(&atFF, &inv));
	}
}

//One node row for the find file: sentinels for the fields findNodeByName ignores (sr_file.h).
//Parent is U32_MAX throughout; the lookup is a flat scan over SRFile::nodes and never reads it.
static SRNode srFindNode(ESRNodeType type, U32 nameId) {
	SRNode node = {
		.nameId = nameId, .semanticId = U32_MAX, .localId = U32_MAX, .parent = U32_MAX,
		.fwdBckDeclareNode = U32_MAX, .childCount = 0, .annotationStart = U32_MAX, .annotationCount = 0,
		.type = (U8) type, .interpolation = ESRInterpolation_Undefined, .flags = ESRNodeFlag_None
	};

	return node;
}

//Build the 13-node file the findNodeByName rows search; names go through SRFile_addString, and the
// layout includes a duplicate (first wins) and an anonymous node
static Bool srBuildFindFile(Test *t, SRFile *sr) {

	if(!SRFile_create(ESRSettingsFlags_None, ESRFeature_All, t->alloc, sr, &t->err))
		return false;

	enum { srFindStrings = 10 };

	static const C8 *stringRows[srFindStrings] = {
		"MyNS", "Light", "pos", "main", "Shared", "Foo", "FooBar", "light", "Box", "Tail"
	};

	U32 ids[srFindStrings];

	for(U32 i = 0; i < srFindStrings; ++i) {

		CharString s = CharString_createRefCStrConst(stringRows[i]);

		if(!SRFile_addString(sr, &s, t->alloc, &ids[i], &t->err)) {
			SRFile_free(sr, t->alloc);
			return false;
		}
	}

	SRNode nodes[13] = {
		srFindNode(ESRNodeType_Namespace, ids[0]),   //0  MyNS, first node
		srFindNode(ESRNodeType_Struct, ids[1]),      //1  Light
		srFindNode(ESRNodeType_Variable, ids[2]),    //2  pos
		srFindNode(ESRNodeType_Function, ids[3]),    //3  main
		srFindNode(ESRNodeType_Struct, ids[4]),      //4  Shared, first Struct "Shared"
		srFindNode(ESRNodeType_Function, ids[4]),    //5  Shared, same name, other type
		srFindNode(ESRNodeType_Variable, ids[5]),    //6  Foo
		srFindNode(ESRNodeType_Variable, ids[6]),    //7  FooBar
		srFindNode(ESRNodeType_Struct, ids[7]),      //8  light
		srFindNode(ESRNodeType_Union, ids[8]),       //9  Box
		srFindNode(ESRNodeType_Struct, ids[4]),      //10 Shared, duplicate of 4: first wins
		srFindNode(ESRNodeType_Variable, U32_MAX),   //11 anonymous, nameId U32_MAX, skipped by the scan
		srFindNode(ESRNodeType_Struct, ids[9])       //12 Tail, last node
	};

	for(U32 i = 0; i < 13; ++i) {

		if(!ListSRNode_pushBack(&sr->nodes, nodes[i], t->alloc, &t->err)) {
			SRFile_free(sr, t->alloc);
			return false;
		}
	}

	return true;
}

//SRFile_findNodeByName over the 13-node file: first/last hit, absent, type filter, case sensitivity,
// exact-not-prefix, empty and null names; refusals return U32_MAX and touch nothing
extern "C" void Test_SRFileFindNodeByName(Test *t) {

	Test_setModule(t, "SRFile_findNodeByName");

	SRFile sr = { };
	Bool built = srBuildFindFile(t, &sr);

	Test_assert(t, "13-node file builds", built);

	if(built) {

		U32 found;

		//A NULL file holds no nodes.
		found = SRFile_findNodeByName(NULL, CharString_createRefCStrConst("MyNS"), ESRNodeType_Namespace);
		Test_assert(t, "NULL file", found == U32_MAX);

		//A file with no nodes finds nothing (the scan over an empty list).
		{
			SRFile empty = { };
			Bool created = SRFile_create(ESRSettingsFlags_None, ESRFeature_All, t->alloc, &empty, &t->err);

			Test_assert(t, "empty file creates", created);

			if(created) {
				found = SRFile_findNodeByName(&empty, CharString_createRefCStrConst("MyNS"), ESRNodeType_Namespace);
				Test_assert(t, "0 nodes", found == U32_MAX);
			}

			SRFile_free(&empty, t->alloc);
		}

		//First and last node (Tail at 12 lies past the anonymous node at 11: the scan steps over it).
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("MyNS"), ESRNodeType_Namespace);
		Test_assert(t, "first node hit", found == 0);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Tail"), ESRNodeType_Struct);
		Test_assert(t, "last node hit", found == 12);

		//Absent name.
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Nope"), ESRNodeType_Variable);
		Test_assert(t, "absent name", found == U32_MAX);

		//"Shared" exists as Struct (4, first of 4 and 10) and Function (5), but not as Variable.
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Shared"), ESRNodeType_Struct);
		Test_assert(t, "Shared as Struct", found == 4);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Shared"), ESRNodeType_Function);
		Test_assert(t, "Shared as Function", found == 5);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Shared"), ESRNodeType_Variable);
		Test_assert(t, "Shared as Variable", found == U32_MAX);

		//Struct and Union are both record kinds: a Struct query matches the Union node (9)...
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Box"), ESRNodeType_Struct);
		Test_assert(t, "Struct query matches Union", found == 9);

		//...but a Union query matches only Union nodes, not the Struct "Light" (1).
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Light"), ESRNodeType_Union);
		Test_assert(t, "Union query excludes Struct", found == U32_MAX);

		//Case sensitive: "light" (8) and "Light" (1) are different names, "LIGHT" is absent.
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("light"), ESRNodeType_Struct);
		Test_assert(t, "light exact case", found == 8);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Light"), ESRNodeType_Struct);
		Test_assert(t, "Light exact case", found == 1);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("LIGHT"), ESRNodeType_Struct);
		Test_assert(t, "LIGHT no match", found == U32_MAX);

		//Exact match, not prefix: "Foo" (6) does not match "FooBar" (7) and vice versa.
		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("Foo"), ESRNodeType_Variable);
		Test_assert(t, "Foo exact not prefix", found == 6);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst("FooBar"), ESRNodeType_Variable);
		Test_assert(t, "FooBar exact", found == 7);

		//Empty name: neither the null CharString (queried as Variable, the anonymous node's type, so
		// a nameless match would show up) nor "" matches anything.
		found = SRFile_findNodeByName(&sr, CharString_createNull(), ESRNodeType_Variable);
		Test_assert(t, "null name", found == U32_MAX);

		found = SRFile_findNodeByName(&sr, CharString_createRefCStrConst(""), ESRNodeType_Variable);
		Test_assert(t, "empty name", found == U32_MAX);

		SRFile_free(&sr, t->alloc);
	}
}
