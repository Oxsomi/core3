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

//types/container/test/test_types_container_typeid_strings.cpp

#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c (after the wrapper,
// which already pulled its C-header deps into oxc::c; type_id.h arrives through string.h).
namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;

//makeObjectId is a macro whose expansion refers to bare U32 and EDataType_Object, and those names only
// exist inside oxc::c, so the two are brought into file scope to keep the macro usable as written.
using c::U32;
using c::EDataType_Object;

//Tests for CharString_createFromETypeId, CharString_createFromETypeIdHLSL and ETypeId_parse over every
// named ETypeId plus invalid inputs. The expected name tables below are constants checked against the
// ETypeId enum and bit layout in include/types/base/type_id.h; HLSL names follow docs/shader_compiler.md
// and the EHLSLStringifyFlags enum. CharString_createFromETypeId has no validation path: any id is
// formatted from its bits and succeeds (the Undefined id formats as "C8"), the docs are silent on that,
// so invalid ids are not asserted here.

typedef struct TestTypeIdName {
	c::TypeId id;
	const c::C8 *name;
} TestTypeIdName;

/* The C name table below is a constant: 193 rows in enum order, ids from the type_id.h bit layout,
	checked against the ETypeId_arr rows in include/types/base/type_id.h. */

static const TestTypeIdName typeIdNames[] = {
	{ 0xE1800006u, "C8" },
	{ 0xE1800004u, "B1" },
	{ 0xE1800001u, "I8" },
	{ 0xE1800009u, "I16" },
	{ 0xE1800011u, "I32" },
	{ 0xE1800019u, "I64" },
	{ 0xE1800000u, "U8" },
	{ 0xE1800008u, "U16" },
	{ 0xE1800010u, "U32" },
	{ 0xE1800018u, "U64" },
	{ 0xE180000Bu, "F16" },
	{ 0xE1800013u, "F32" },
	{ 0xE180001Bu, "F64" },
	{ 0xE1800084u, "B1x2" },
	{ 0xE1800104u, "B1x3" },
	{ 0xE1800184u, "B1x4" },
	{ 0xE1800081u, "I8x2" },
	{ 0xE1800089u, "I16x2" },
	{ 0xE1800091u, "I32x2" },
	{ 0xE1800099u, "I64x2" },
	{ 0xE1800101u, "I8x3" },
	{ 0xE1800109u, "I16x3" },
	{ 0xE1800111u, "I32x3" },
	{ 0xE1800119u, "I64x3" },
	{ 0xE1800181u, "I8x4" },
	{ 0xE1800189u, "I16x4" },
	{ 0xE1800191u, "I32x4" },
	{ 0xE1800199u, "I64x4" },
	{ 0xE1800080u, "U8x2" },
	{ 0xE1800088u, "U16x2" },
	{ 0xE1800090u, "U32x2" },
	{ 0xE1800098u, "U64x2" },
	{ 0xE1800100u, "U8x3" },
	{ 0xE1800108u, "U16x3" },
	{ 0xE1800110u, "U32x3" },
	{ 0xE1800118u, "U64x3" },
	{ 0xE1800180u, "U8x4" },
	{ 0xE1800188u, "U16x4" },
	{ 0xE1800190u, "U32x4" },
	{ 0xE1800198u, "U64x4" },
	{ 0xE180008Bu, "F16x2" },
	{ 0xE1800093u, "F32x2" },
	{ 0xE180009Bu, "F64x2" },
	{ 0xE180010Bu, "F16x3" },
	{ 0xE1800113u, "F32x3" },
	{ 0xE180011Bu, "F64x3" },
	{ 0xE180018Bu, "F16x4" },
	{ 0xE1800193u, "F32x4" },
	{ 0xE180019Bu, "F64x4" },
	{ 0xE1800024u, "B1x1x2" },
	{ 0xE18000A4u, "B1x2x2" },
	{ 0xE1800124u, "B1x3x2" },
	{ 0xE18001A4u, "B1x4x2" },
	{ 0xE1800044u, "B1x1x3" },
	{ 0xE18000C4u, "B1x2x3" },
	{ 0xE1800144u, "B1x3x3" },
	{ 0xE18001C4u, "B1x4x3" },
	{ 0xE1800064u, "B1x1x4" },
	{ 0xE18000E4u, "B1x2x4" },
	{ 0xE1800164u, "B1x3x4" },
	{ 0xE18001E4u, "B1x4x4" },
	{ 0xE1800021u, "I8x1x2" },
	{ 0xE1800029u, "I16x1x2" },
	{ 0xE1800031u, "I32x1x2" },
	{ 0xE1800039u, "I64x1x2" },
	{ 0xE18000A1u, "I8x2x2" },
	{ 0xE18000A9u, "I16x2x2" },
	{ 0xE18000B1u, "I32x2x2" },
	{ 0xE18000B9u, "I64x2x2" },
	{ 0xE1800121u, "I8x3x2" },
	{ 0xE1800129u, "I16x3x2" },
	{ 0xE1800131u, "I32x3x2" },
	{ 0xE1800139u, "I64x3x2" },
	{ 0xE18001A1u, "I8x4x2" },
	{ 0xE18001A9u, "I16x4x2" },
	{ 0xE18001B1u, "I32x4x2" },
	{ 0xE18001B9u, "I64x4x2" },
	{ 0xE1800041u, "I8x1x3" },
	{ 0xE1800049u, "I16x1x3" },
	{ 0xE1800051u, "I32x1x3" },
	{ 0xE1800059u, "I64x1x3" },
	{ 0xE18000C1u, "I8x2x3" },
	{ 0xE18000C9u, "I16x2x3" },
	{ 0xE18000D1u, "I32x2x3" },
	{ 0xE18000D9u, "I64x2x3" },
	{ 0xE1800141u, "I8x3x3" },
	{ 0xE1800149u, "I16x3x3" },
	{ 0xE1800151u, "I32x3x3" },
	{ 0xE1800159u, "I64x3x3" },
	{ 0xE18001C1u, "I8x4x3" },
	{ 0xE18001C9u, "I16x4x3" },
	{ 0xE18001D1u, "I32x4x3" },
	{ 0xE18001D9u, "I64x4x3" },
	{ 0xE1800061u, "I8x1x4" },
	{ 0xE1800069u, "I16x1x4" },
	{ 0xE1800071u, "I32x1x4" },
	{ 0xE1800079u, "I64x1x4" },
	{ 0xE18000E1u, "I8x2x4" },
	{ 0xE18000E9u, "I16x2x4" },
	{ 0xE18000F1u, "I32x2x4" },
	{ 0xE18000F9u, "I64x2x4" },
	{ 0xE1800161u, "I8x3x4" },
	{ 0xE1800169u, "I16x3x4" },
	{ 0xE1800171u, "I32x3x4" },
	{ 0xE1800179u, "I64x3x4" },
	{ 0xE18001E1u, "I8x4x4" },
	{ 0xE18001E9u, "I16x4x4" },
	{ 0xE18001F1u, "I32x4x4" },
	{ 0xE18001F9u, "I64x4x4" },
	{ 0xE1800020u, "U8x1x2" },
	{ 0xE1800028u, "U16x1x2" },
	{ 0xE1800030u, "U32x1x2" },
	{ 0xE1800038u, "U64x1x2" },
	{ 0xE18000A0u, "U8x2x2" },
	{ 0xE18000A8u, "U16x2x2" },
	{ 0xE18000B0u, "U32x2x2" },
	{ 0xE18000B8u, "U64x2x2" },
	{ 0xE1800120u, "U8x3x2" },
	{ 0xE1800128u, "U16x3x2" },
	{ 0xE1800130u, "U32x3x2" },
	{ 0xE1800138u, "U64x3x2" },
	{ 0xE18001A0u, "U8x4x2" },
	{ 0xE18001A8u, "U16x4x2" },
	{ 0xE18001B0u, "U32x4x2" },
	{ 0xE18001B8u, "U64x4x2" },
	{ 0xE1800040u, "U8x1x3" },
	{ 0xE1800048u, "U16x1x3" },
	{ 0xE1800050u, "U32x1x3" },
	{ 0xE1800058u, "U64x1x3" },
	{ 0xE18000C0u, "U8x2x3" },
	{ 0xE18000C8u, "U16x2x3" },
	{ 0xE18000D0u, "U32x2x3" },
	{ 0xE18000D8u, "U64x2x3" },
	{ 0xE1800140u, "U8x3x3" },
	{ 0xE1800148u, "U16x3x3" },
	{ 0xE1800150u, "U32x3x3" },
	{ 0xE1800158u, "U64x3x3" },
	{ 0xE18001C0u, "U8x4x3" },
	{ 0xE18001C8u, "U16x4x3" },
	{ 0xE18001D0u, "U32x4x3" },
	{ 0xE18001D8u, "U64x4x3" },
	{ 0xE1800060u, "U8x1x4" },
	{ 0xE1800068u, "U16x1x4" },
	{ 0xE1800070u, "U32x1x4" },
	{ 0xE1800078u, "U64x1x4" },
	{ 0xE18000E0u, "U8x2x4" },
	{ 0xE18000E8u, "U16x2x4" },
	{ 0xE18000F0u, "U32x2x4" },
	{ 0xE18000F8u, "U64x2x4" },
	{ 0xE1800160u, "U8x3x4" },
	{ 0xE1800168u, "U16x3x4" },
	{ 0xE1800170u, "U32x3x4" },
	{ 0xE1800178u, "U64x3x4" },
	{ 0xE18001E0u, "U8x4x4" },
	{ 0xE18001E8u, "U16x4x4" },
	{ 0xE18001F0u, "U32x4x4" },
	{ 0xE18001F8u, "U64x4x4" },
	{ 0xE180002Bu, "F16x1x2" },
	{ 0xE1800033u, "F32x1x2" },
	{ 0xE180003Bu, "F64x1x2" },
	{ 0xE18000ABu, "F16x2x2" },
	{ 0xE18000B3u, "F32x2x2" },
	{ 0xE18000BBu, "F64x2x2" },
	{ 0xE180012Bu, "F16x3x2" },
	{ 0xE1800133u, "F32x3x2" },
	{ 0xE180013Bu, "F64x3x2" },
	{ 0xE18001ABu, "F16x4x2" },
	{ 0xE18001B3u, "F32x4x2" },
	{ 0xE18001BBu, "F64x4x2" },
	{ 0xE180004Bu, "F16x1x3" },
	{ 0xE1800053u, "F32x1x3" },
	{ 0xE180005Bu, "F64x1x3" },
	{ 0xE18000CBu, "F16x2x3" },
	{ 0xE18000D3u, "F32x2x3" },
	{ 0xE18000DBu, "F64x2x3" },
	{ 0xE180014Bu, "F16x3x3" },
	{ 0xE1800153u, "F32x3x3" },
	{ 0xE180015Bu, "F64x3x3" },
	{ 0xE18001CBu, "F16x4x3" },
	{ 0xE18001D3u, "F32x4x3" },
	{ 0xE18001DBu, "F64x4x3" },
	{ 0xE180006Bu, "F16x1x4" },
	{ 0xE1800073u, "F32x1x4" },
	{ 0xE180007Bu, "F64x1x4" },
	{ 0xE18000EBu, "F16x2x4" },
	{ 0xE18000F3u, "F32x2x4" },
	{ 0xE18000FBu, "F64x2x4" },
	{ 0xE180016Bu, "F16x3x4" },
	{ 0xE1800173u, "F32x3x4" },
	{ 0xE180017Bu, "F64x3x4" },
	{ 0xE18001EBu, "F16x4x4" },
	{ 0xE18001F3u, "F32x4x4" },
	{ 0xE18001FBu, "F64x4x4" },
};

/* HLSL names under EHLSLStringifyFlags_Has16Bit | EHLSLStringifyFlags_HasF64 |
	EHLSLStringifyFlags_HasI64; ETypeId_C8 has no HLSL name (the function errors on chars). */

static const TestTypeIdName typeIdHlsl[] = {
	{ 0xE1800004u, "bool" },
	{ 0xE1800001u, "int16_t" },
	{ 0xE1800009u, "int16_t" },
	{ 0xE1800011u, "int" },
	{ 0xE1800019u, "int64_t" },
	{ 0xE1800000u, "uint16_t" },
	{ 0xE1800008u, "uint16_t" },
	{ 0xE1800010u, "uint" },
	{ 0xE1800018u, "uint64_t" },
	{ 0xE180000Bu, "float16_t" },
	{ 0xE1800013u, "float" },
	{ 0xE180001Bu, "double" },
	{ 0xE1800084u, "bool2" },
	{ 0xE1800104u, "bool3" },
	{ 0xE1800184u, "bool4" },
	{ 0xE1800081u, "int16_t2" },
	{ 0xE1800089u, "int16_t2" },
	{ 0xE1800091u, "int2" },
	{ 0xE1800099u, "int64_t2" },
	{ 0xE1800101u, "int16_t3" },
	{ 0xE1800109u, "int16_t3" },
	{ 0xE1800111u, "int3" },
	{ 0xE1800119u, "int64_t3" },
	{ 0xE1800181u, "int16_t4" },
	{ 0xE1800189u, "int16_t4" },
	{ 0xE1800191u, "int4" },
	{ 0xE1800199u, "int64_t4" },
	{ 0xE1800080u, "uint16_t2" },
	{ 0xE1800088u, "uint16_t2" },
	{ 0xE1800090u, "uint2" },
	{ 0xE1800098u, "uint64_t2" },
	{ 0xE1800100u, "uint16_t3" },
	{ 0xE1800108u, "uint16_t3" },
	{ 0xE1800110u, "uint3" },
	{ 0xE1800118u, "uint64_t3" },
	{ 0xE1800180u, "uint16_t4" },
	{ 0xE1800188u, "uint16_t4" },
	{ 0xE1800190u, "uint4" },
	{ 0xE1800198u, "uint64_t4" },
	{ 0xE180008Bu, "float16_t2" },
	{ 0xE1800093u, "float2" },
	{ 0xE180009Bu, "double2" },
	{ 0xE180010Bu, "float16_t3" },
	{ 0xE1800113u, "float3" },
	{ 0xE180011Bu, "double3" },
	{ 0xE180018Bu, "float16_t4" },
	{ 0xE1800193u, "float4" },
	{ 0xE180019Bu, "double4" },
	{ 0xE1800024u, "bool1x2" },
	{ 0xE18000A4u, "bool2x2" },
	{ 0xE1800124u, "bool3x2" },
	{ 0xE18001A4u, "bool4x2" },
	{ 0xE1800044u, "bool1x3" },
	{ 0xE18000C4u, "bool2x3" },
	{ 0xE1800144u, "bool3x3" },
	{ 0xE18001C4u, "bool4x3" },
	{ 0xE1800064u, "bool1x4" },
	{ 0xE18000E4u, "bool2x4" },
	{ 0xE1800164u, "bool3x4" },
	{ 0xE18001E4u, "bool4x4" },
	{ 0xE1800021u, "int16_t1x2" },
	{ 0xE1800029u, "int16_t1x2" },
	{ 0xE1800031u, "int1x2" },
	{ 0xE1800039u, "int64_t1x2" },
	{ 0xE18000A1u, "int16_t2x2" },
	{ 0xE18000A9u, "int16_t2x2" },
	{ 0xE18000B1u, "int2x2" },
	{ 0xE18000B9u, "int64_t2x2" },
	{ 0xE1800121u, "int16_t3x2" },
	{ 0xE1800129u, "int16_t3x2" },
	{ 0xE1800131u, "int3x2" },
	{ 0xE1800139u, "int64_t3x2" },
	{ 0xE18001A1u, "int16_t4x2" },
	{ 0xE18001A9u, "int16_t4x2" },
	{ 0xE18001B1u, "int4x2" },
	{ 0xE18001B9u, "int64_t4x2" },
	{ 0xE1800041u, "int16_t1x3" },
	{ 0xE1800049u, "int16_t1x3" },
	{ 0xE1800051u, "int1x3" },
	{ 0xE1800059u, "int64_t1x3" },
	{ 0xE18000C1u, "int16_t2x3" },
	{ 0xE18000C9u, "int16_t2x3" },
	{ 0xE18000D1u, "int2x3" },
	{ 0xE18000D9u, "int64_t2x3" },
	{ 0xE1800141u, "int16_t3x3" },
	{ 0xE1800149u, "int16_t3x3" },
	{ 0xE1800151u, "int3x3" },
	{ 0xE1800159u, "int64_t3x3" },
	{ 0xE18001C1u, "int16_t4x3" },
	{ 0xE18001C9u, "int16_t4x3" },
	{ 0xE18001D1u, "int4x3" },
	{ 0xE18001D9u, "int64_t4x3" },
	{ 0xE1800061u, "int16_t1x4" },
	{ 0xE1800069u, "int16_t1x4" },
	{ 0xE1800071u, "int1x4" },
	{ 0xE1800079u, "int64_t1x4" },
	{ 0xE18000E1u, "int16_t2x4" },
	{ 0xE18000E9u, "int16_t2x4" },
	{ 0xE18000F1u, "int2x4" },
	{ 0xE18000F9u, "int64_t2x4" },
	{ 0xE1800161u, "int16_t3x4" },
	{ 0xE1800169u, "int16_t3x4" },
	{ 0xE1800171u, "int3x4" },
	{ 0xE1800179u, "int64_t3x4" },
	{ 0xE18001E1u, "int16_t4x4" },
	{ 0xE18001E9u, "int16_t4x4" },
	{ 0xE18001F1u, "int4x4" },
	{ 0xE18001F9u, "int64_t4x4" },
	{ 0xE1800020u, "uint16_t1x2" },
	{ 0xE1800028u, "uint16_t1x2" },
	{ 0xE1800030u, "uint1x2" },
	{ 0xE1800038u, "uint64_t1x2" },
	{ 0xE18000A0u, "uint16_t2x2" },
	{ 0xE18000A8u, "uint16_t2x2" },
	{ 0xE18000B0u, "uint2x2" },
	{ 0xE18000B8u, "uint64_t2x2" },
	{ 0xE1800120u, "uint16_t3x2" },
	{ 0xE1800128u, "uint16_t3x2" },
	{ 0xE1800130u, "uint3x2" },
	{ 0xE1800138u, "uint64_t3x2" },
	{ 0xE18001A0u, "uint16_t4x2" },
	{ 0xE18001A8u, "uint16_t4x2" },
	{ 0xE18001B0u, "uint4x2" },
	{ 0xE18001B8u, "uint64_t4x2" },
	{ 0xE1800040u, "uint16_t1x3" },
	{ 0xE1800048u, "uint16_t1x3" },
	{ 0xE1800050u, "uint1x3" },
	{ 0xE1800058u, "uint64_t1x3" },
	{ 0xE18000C0u, "uint16_t2x3" },
	{ 0xE18000C8u, "uint16_t2x3" },
	{ 0xE18000D0u, "uint2x3" },
	{ 0xE18000D8u, "uint64_t2x3" },
	{ 0xE1800140u, "uint16_t3x3" },
	{ 0xE1800148u, "uint16_t3x3" },
	{ 0xE1800150u, "uint3x3" },
	{ 0xE1800158u, "uint64_t3x3" },
	{ 0xE18001C0u, "uint16_t4x3" },
	{ 0xE18001C8u, "uint16_t4x3" },
	{ 0xE18001D0u, "uint4x3" },
	{ 0xE18001D8u, "uint64_t4x3" },
	{ 0xE1800060u, "uint16_t1x4" },
	{ 0xE1800068u, "uint16_t1x4" },
	{ 0xE1800070u, "uint1x4" },
	{ 0xE1800078u, "uint64_t1x4" },
	{ 0xE18000E0u, "uint16_t2x4" },
	{ 0xE18000E8u, "uint16_t2x4" },
	{ 0xE18000F0u, "uint2x4" },
	{ 0xE18000F8u, "uint64_t2x4" },
	{ 0xE1800160u, "uint16_t3x4" },
	{ 0xE1800168u, "uint16_t3x4" },
	{ 0xE1800170u, "uint3x4" },
	{ 0xE1800178u, "uint64_t3x4" },
	{ 0xE18001E0u, "uint16_t4x4" },
	{ 0xE18001E8u, "uint16_t4x4" },
	{ 0xE18001F0u, "uint4x4" },
	{ 0xE18001F8u, "uint64_t4x4" },
	{ 0xE180002Bu, "float16_t1x2" },
	{ 0xE1800033u, "float1x2" },
	{ 0xE180003Bu, "double1x2" },
	{ 0xE18000ABu, "float16_t2x2" },
	{ 0xE18000B3u, "float2x2" },
	{ 0xE18000BBu, "double2x2" },
	{ 0xE180012Bu, "float16_t3x2" },
	{ 0xE1800133u, "float3x2" },
	{ 0xE180013Bu, "double3x2" },
	{ 0xE18001ABu, "float16_t4x2" },
	{ 0xE18001B3u, "float4x2" },
	{ 0xE18001BBu, "double4x2" },
	{ 0xE180004Bu, "float16_t1x3" },
	{ 0xE1800053u, "float1x3" },
	{ 0xE180005Bu, "double1x3" },
	{ 0xE18000CBu, "float16_t2x3" },
	{ 0xE18000D3u, "float2x3" },
	{ 0xE18000DBu, "double2x3" },
	{ 0xE180014Bu, "float16_t3x3" },
	{ 0xE1800153u, "float3x3" },
	{ 0xE180015Bu, "double3x3" },
	{ 0xE18001CBu, "float16_t4x3" },
	{ 0xE18001D3u, "float4x3" },
	{ 0xE18001DBu, "double4x3" },
	{ 0xE180006Bu, "float16_t1x4" },
	{ 0xE1800073u, "float1x4" },
	{ 0xE180007Bu, "double1x4" },
	{ 0xE18000EBu, "float16_t2x4" },
	{ 0xE18000F3u, "float2x4" },
	{ 0xE18000FBu, "double2x4" },
	{ 0xE180016Bu, "float16_t3x4" },
	{ 0xE1800173u, "float3x4" },
	{ 0xE180017Bu, "double3x4" },
	{ 0xE18001EBu, "float16_t4x4" },
	{ 0xE18001F3u, "float4x4" },
	{ 0xE18001FBu, "double4x4" },
};

//The section string names the table row a failing assert belongs to ("prefix<row> name"), so a Failed line
// points at the id and not only at the test. No banned formatters are used here, hence the manual copies.
static void Test_sectionRow(c::C8 *out, c::U64 capacity, const c::C8 *prefix, c::U64 row, const c::C8 *name) {

	c::C8 digits[4];
	c::U64 digitCount = 0, i = 0, k = 0;

	do {
		digits[digitCount++] = (c::C8) ('0' + row % 10);
		row /= 10;
	} while (row && digitCount < sizeof(digits));

	while (i + 1 < capacity && prefix[i]) {
		out[i] = prefix[i];
		++i;
	}

	while (digitCount && i + 1 < capacity) {
		out[i] = digits[--digitCount];
		++i;
	}

	if (i + 1 < capacity)
		out[i++] = ' ';

	while (i + 1 < capacity && name[k]) {
		out[i] = name[k];
		++i;
		++k;
	}

	out[i] = '\0';
}

static void Test_typeIdCNames(c::Test *t) {

	c::Test_setModule(t, "CharString typeid C names");

	const c::U64 rowCount = sizeof(typeIdNames) / sizeof(typeIdNames[0]);

	Test_assert(t, "name table has one row per ETypeId", rowCount == c::ETypeId_Max);
	Test_assert(t, "HLSL table drops only ETypeId_C8", sizeof(typeIdHlsl) / sizeof(typeIdHlsl[0]) == c::ETypeId_Max - 1);

	c::C8 section[80];

	c::Bool tableMatches = true;

	for (c::U64 i = 0; i < rowCount; ++i) {

		const c::TypeId id = typeIdNames[i].id;
		const c::C8 *name = typeIdNames[i].name;

		tableMatches = tableMatches && id == (c::TypeId) c::ETypeId_arr[i];

		Test_sectionRow(section, sizeof(section), "createFromETypeId ", i, name);

		c::CharString result = c::CharString_createNull();
		const c::Bool named = c::CharString_createFromETypeId(id, t->alloc, &result, &t->err) &&
			c::CharString_equalsCStringSensitive(&result, name);
		c::CharString_free(&result, t->alloc);

		Test_assert(t, section, named);

		Test_sectionRow(section, sizeof(section), "parse ", i, name);
		Test_assert(t, section, c::ETypeId_parse(c::CharString_createRefCStrConst(name)) == id);
	}

	Test_assert(t, "table ids match ETypeId_arr", tableMatches);
}

static void Test_typeIdHlslNames(c::Test *t) {

	c::Test_setModule(t, "CharString typeid HLSL names");

	//The flags are ORed, and the int result of enum arithmetic is cast back to the enum (C++ has no
	// implicit int-to-enum conversion)
	const c::EHLSLStringifyFlags fullFlags = (c::EHLSLStringifyFlags)(
		c::EHLSLStringifyFlags_Has16Bit | c::EHLSLStringifyFlags_HasF64 | c::EHLSLStringifyFlags_HasI64);

	const c::U64 rowCount = sizeof(typeIdHlsl) / sizeof(typeIdHlsl[0]);

	c::C8 section[80];

	for (c::U64 i = 0; i < rowCount; ++i) {

		const c::TypeId id = typeIdHlsl[i].id;
		const c::C8 *name = typeIdHlsl[i].name;

		Test_sectionRow(section, sizeof(section), "HLSL ", i, name);

		c::CharString result = c::CharString_createNull();
		const c::Bool named = c::CharString_createFromETypeIdHLSL(id, fullFlags, t->alloc, &result, &t->err) &&
			c::CharString_equalsCStringSensitive(&result, name);
		c::CharString_free(&result, t->alloc);

		Test_assert(t, section, named);
	}
}

static c::Bool Test_hlslIs(c::Test *t, c::TypeId id, c::EHLSLStringifyFlags flags, const c::C8 *expected) {

	c::CharString result = c::CharString_createNull();
	const c::Bool named = c::CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, &t->err) &&
		c::CharString_equalsCStringSensitive(&result, expected);
	c::CharString_free(&result, t->alloc);

	return named;
}

//A failing HLSL call is run once with a real Error and once with e_rr NULL; the output must stay untouched.
static c::Bool Test_hlslErrors(c::Test *t, c::TypeId id, c::EHLSLStringifyFlags flags) {

	c::CharString result = c::CharString_createNull();
	c::Error err = c::Error_none();

	const c::Bool reported = !c::CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, &err) &&
		err.genericError == c::EGenericError_InvalidState && !result.ptr;
	c::CharString_free(&result, t->alloc);

	const c::Bool nullErr = !c::CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, NULL) && !result.ptr;
	c::CharString_free(&result, t->alloc);

	return reported && nullErr;
}

static void Test_typeIdHlslFlags(c::Test *t) {

	c::Test_setModule(t, "CharString typeid HLSL flags");

	const c::EHLSLStringifyFlags none = c::EHLSLStringifyFlags_None;
	const c::EHLSLStringifyFlags has16 = c::EHLSLStringifyFlags_Has16Bit;
	const c::EHLSLStringifyFlags hasF64 = c::EHLSLStringifyFlags_HasF64;
	const c::EHLSLStringifyFlags hasI64 = c::EHLSLStringifyFlags_HasI64;
	const c::EHLSLStringifyFlags strict = c::EHLSLStringifyFlags_IsStrict;
	const c::EHLSLStringifyFlags all = (c::EHLSLStringifyFlags)(has16 | hasF64 | hasI64 | strict);

	//No 16/64-bit support: 8 and 16-bit ints soft-promote to int/uint, F16 to float, 64-bit types error

	Test_assert(t, "HLSL none I8 promotes to int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8, none, "int"));
	Test_assert(t, "HLSL none U8 promotes to uint", Test_hlslIs(t, (c::TypeId) c::ETypeId_U8, none, "uint"));
	Test_assert(t, "HLSL none I16 promotes to int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, none, "int"));
	Test_assert(t, "HLSL none U16 promotes to uint", Test_hlslIs(t, (c::TypeId) c::ETypeId_U16, none, "uint"));
	Test_assert(t, "HLSL none F16 promotes to float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, none, "float"));
	Test_assert(t, "HLSL none B1 is bool", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1, none, "bool"));
	Test_assert(t, "HLSL none I32 is int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, none, "int"));
	Test_assert(t, "HLSL none U32 is uint", Test_hlslIs(t, (c::TypeId) c::ETypeId_U32, none, "uint"));
	Test_assert(t, "HLSL none F32 is float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, none, "float"));
	Test_assert(t, "HLSL none I8x2 is int2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8x2, none, "int2"));
	Test_assert(t, "HLSL none F16x4 is float4", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16x4, none, "float4"));
	Test_assert(t, "HLSL none B1x3 is bool3", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1x3, none, "bool3"));
	Test_assert(t, "HLSL none I32x2x3 is int2x3", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32x2x3, none, "int2x3"));
	Test_assert(t, "HLSL none I32x1x2 is int1x2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32x1x2, none, "int1x2"));
	Test_assert(t, "HLSL none I64 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I64, none));
	Test_assert(t, "HLSL none U64 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_U64, none));
	Test_assert(t, "HLSL none F64 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_F64, none));
	Test_assert(t, "HLSL none C8 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_C8, none));
	Test_assert(t, "HLSL none Undefined errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_Undefined, none));
	Test_assert(t, "HLSL none object id errors", Test_hlslErrors(t, makeObjectId(LIBRARYID_DEFAULT, 3, 0), none));

	//Has16Bit gives the 16-bit names for 8 and 16-bit ints and F16, and leaves 32-bit types alone

	Test_assert(t, "HLSL 16bit I8 is int16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8, has16, "int16_t"));
	Test_assert(t, "HLSL 16bit U8 is uint16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_U8, has16, "uint16_t"));
	Test_assert(t, "HLSL 16bit I16 is int16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, has16, "int16_t"));
	Test_assert(t, "HLSL 16bit U16 is uint16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_U16, has16, "uint16_t"));
	Test_assert(t, "HLSL 16bit F16 is float16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, has16, "float16_t"));
	Test_assert(t, "HLSL 16bit I32 stays int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, has16, "int"));
	Test_assert(t, "HLSL 16bit F32 stays float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, has16, "float"));
	Test_assert(t, "HLSL 16bit I8x2 is int16_t2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8x2, has16, "int16_t2"));
	Test_assert(t, "HLSL 16bit F16x3 is float16_t3", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16x3, has16, "float16_t3"));
	Test_assert(t, "HLSL 16bit I64 still errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I64, has16));
	Test_assert(t, "HLSL 16bit F64 still errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_F64, has16));

	//IsStrict denies every soft promotion: 8-bit and 16-bit and F16 error without Has16Bit, 32-bit stays

	Test_assert(t, "HLSL strict I8 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I8, strict));
	Test_assert(t, "HLSL strict I16 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I16, strict));
	Test_assert(t, "HLSL strict U16 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_U16, strict));
	Test_assert(t, "HLSL strict F16 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_F16, strict));
	Test_assert(t, "HLSL strict I32 is int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, strict, "int"));
	Test_assert(t, "HLSL strict F32 is float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, strict, "float"));
	Test_assert(t, "HLSL strict B1 is bool", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1, strict, "bool"));

	//Strict plus Has16Bit still denies the 8-bit type but accepts the 16-bit ones

	Test_assert(t, "HLSL strict 16bit I8 errors",
		Test_hlslErrors(t, (c::TypeId) c::ETypeId_I8, (c::EHLSLStringifyFlags)(has16 | strict))
	);

	Test_assert(t, "HLSL strict 16bit I16 is int16_t",
		Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, (c::EHLSLStringifyFlags)(has16 | strict), "int16_t")
	);

	Test_assert(t, "HLSL strict 16bit F16 is float16_t",
		Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, (c::EHLSLStringifyFlags)(has16 | strict), "float16_t")
	);

	//HasI64 and HasF64 unlock the 64-bit names only

	Test_assert(t, "HLSL 64int I64 is int64_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I64, hasI64, "int64_t"));
	Test_assert(t, "HLSL 64int U64 is uint64_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_U64, hasI64, "uint64_t"));
	Test_assert(t, "HLSL 64int I64x2 is int64_t2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I64x2, hasI64, "int64_t2"));
	Test_assert(t, "HLSL 64int U64x1x2 is uint64_t1x2", Test_hlslIs(t, (c::TypeId) c::ETypeId_U64x1x2, hasI64, "uint64_t1x2"));
	Test_assert(t, "HLSL 64int I32 stays int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, hasI64, "int"));
	Test_assert(t, "HLSL 64float F64 is double", Test_hlslIs(t, (c::TypeId) c::ETypeId_F64, hasF64, "double"));
	Test_assert(t, "HLSL 64float F64x2x3 is double2x3", Test_hlslIs(t, (c::TypeId) c::ETypeId_F64x2x3, hasF64, "double2x3"));
	Test_assert(t, "HLSL 64float F32 stays float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, hasF64, "float"));
	Test_assert(t, "HLSL 64float I64 still errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I64, hasF64));

	//All flags together: everything except the 8-bit type, which IsStrict denies even with Has16Bit

	Test_assert(t, "HLSL all I8 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I8, all));
	Test_assert(t, "HLSL all I16 is int16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, all, "int16_t"));
	Test_assert(t, "HLSL all F16 is float16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, all, "float16_t"));
	Test_assert(t, "HLSL all I64 is int64_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I64, all, "int64_t"));
	Test_assert(t, "HLSL all F64 is double", Test_hlslIs(t, (c::TypeId) c::ETypeId_F64, all, "double"));
	Test_assert(t, "HLSL all B1 is bool", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1, all, "bool"));
	Test_assert(t, "HLSL all I32x2x3 is int2x3", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32x2x3, all, "int2x3"));
}

//A success call with e_rr NULL: every e_rr write in both functions goes through retError, which guards
// the pointer, so the success path never touches it.
static void Test_typeIdNullErr(c::Test *t) {

	c::Test_setModule(t, "CharString typeid NULL e_rr");

	c::CharString result = c::CharString_createNull();
	const c::Bool cNamed = c::CharString_createFromETypeId((c::TypeId) c::ETypeId_F32, t->alloc, &result, NULL) &&
		c::CharString_equalsCStringSensitive(&result, "F32");
	c::CharString_free(&result, t->alloc);
	Test_assert(t, "createFromETypeId succeeds with NULL e_rr", cNamed);

	result = c::CharString_createNull();
	const c::Bool hNamed = c::CharString_createFromETypeIdHLSL(
		(c::TypeId) c::ETypeId_F32, c::EHLSLStringifyFlags_None, t->alloc, &result, NULL
	) && c::CharString_equalsCStringSensitive(&result, "float");
	c::CharString_free(&result, t->alloc);
	Test_assert(t, "createFromETypeIdHLSL succeeds with NULL e_rr", hNamed);
}

static void Test_typeIdParseInvalid(c::Test *t) {

	c::Test_setModule(t, "ETypeId_parse invalid");

	//Every string the grammar does not accept must give ETypeId_Undefined; the valid names themselves round
	// trip in the C names test above.

	static const c::C8 *invalid[] = {
		"",                          //Empty
		"C", "I", "U", "F", "B",     //Prefix only
		"c8", "i8", "u8", "f16", "b1",   //Lower case is not accepted
		"C88", "C8x", "C8 ",         //Trailing after C8
		"I1", "U3", "F6", "B2",      //Bad scalar
		"I0", "I5", "I9", "U7", "F2", "B0",   //Bad first digit
		"I15", "I10", "I38", "I18", "F65",    //Bad second digit
		"F8",                        //F8 is not a type
		"I80", "I8x", "U32x44", "I8x22",      //Trailing digit or lone x
		"I8x0", "I8x1", "I8x5",      //Bad vector width
		"I8xx2", "I8x2x",            //Bad x placement
		"I8x2x0", "I8x2x1", "I8x2x5",         //Bad matrix height
		"B1x", "B1x0", "B1x1", "B1x5", "B1x22", "B1x2x1", "B1x2x5", "B1x2x",
		"F16x2x", "F32x0x2", "U64x1x5",
	};

	c::C8 section[80];

	for (c::U64 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {

		Test_sectionRow(section, sizeof(section), "parse ", i, invalid[i]);

		Test_assert(t, section,
			c::ETypeId_parse(c::CharString_createRefCStrConst(invalid[i])) == (c::TypeId) c::ETypeId_Undefined
		);
	}
}

static void Test_typeIdParseNul(c::Test *t) {

	c::Test_setModule(t, "ETypeId_parse embedded NUL");

	//The grammar sees the CharString length, not a C string stop: an embedded NUL is just another byte.

	static const c::C8 nulI8[] = { 'I', '8', '\0', '\0' };       //Length 3: NUL where 'x' should follow
	static const c::C8 nulDigit[] = { 'I', '\0', '8', '\0' };    //Length 3: NUL where a digit should be
	static const c::C8 nulC8[] = { 'C', '8', '\0', '\0' };       //Length 3: trailing NUL after a full name
	static const c::C8 nulLead[] = { '\0', 'I', '8', '\0' };     //Length 3: NUL lead

	const c::CharString nulTests[] = {
		c::CharString_createRefSizedConst(nulI8, 3, true),
		c::CharString_createRefSizedConst(nulDigit, 3, true),
		c::CharString_createRefSizedConst(nulC8, 3, true),
		c::CharString_createRefSizedConst(nulLead, 3, true),
	};

	c::C8 section[80];

	for (c::U64 i = 0; i < sizeof(nulTests) / sizeof(nulTests[0]); ++i) {

		Test_sectionRow(section, sizeof(section), "parse NUL ", i, "(embedded)");

		Test_assert(t, section, c::ETypeId_parse(nulTests[i]) == (c::TypeId) c::ETypeId_Undefined);
	}
}

typedef struct TestTypeIdFailAllocator {
	const c::Allocator *alloc;
	c::U64 calls, live, failAt;
} TestTypeIdFailAllocator;

//The Allocator stores these pointers and the C code calls them through them, so they are defined with
// C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function
// type, the same reason test_platforms_hpp.cpp defines its File_foreach callback here.
extern "C" {
	static c::Bool TestTypeIdFail_alloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		c::Bool s_uccess = true;
		TestTypeIdFailAllocator *state = (TestTypeIdFailAllocator*) allocator;

		if(++state->calls == state->failAt)
			retError(clean, c::Error_outOfMemory(0, "TypeIdFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void TestTypeIdFail_free(void *allocator, c::Buffer buffer) {

		TestTypeIdFailAllocator *state = (TestTypeIdFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

static void Test_typeIdFailures(c::Test *t) {

	c::Test_setModule(t, "CharString typeid allocation failure");

	//The suffix append fails after a successful prefix copy: the prefix must be released and the output cleared

	TestTypeIdFailAllocator cState = { .alloc = t->alloc, .failAt = 2 };
	const c::Allocator cAlloc = { .ptr = &cState, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	c::CharString result = c::CharString_createNull();
	c::Error err = c::Error_none();

	Test_assert(t, "C suffix allocation fails", !c::CharString_createFromETypeId(
		(c::TypeId) c::ETypeId_U32x2, &cAlloc, &result, &err
	));

	Test_assert(t, "C suffix failure reports allocation error", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "C failure follows a successful prefix allocation", cState.calls == 2);
	Test_assert(t, "C failure releases the prefix allocation", !cState.live);
	Test_assert(t, "C failure clears the output", !result.ptr && !c::CharString_length(result));

	c::CharString_free(&result, &cAlloc);

	Test_assert(t, "C failed output cleanup is safe", !cState.live);

	//The same function with the very first allocation failing: nothing is created, nothing leaks

	TestTypeIdFailAllocator hState = { .alloc = t->alloc, .failAt = 1 };
	const c::Allocator hAlloc = { .ptr = &hState, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	result = c::CharString_createNull();
	err = c::Error_none();

	Test_assert(t, "HLSL prefix allocation fails", !c::CharString_createFromETypeIdHLSL(
		(c::TypeId) c::ETypeId_F32, c::EHLSLStringifyFlags_None, &hAlloc, &result, &err
	));

	Test_assert(t, "HLSL prefix failure reports allocation error", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "HLSL prefix failure makes no allocation", hState.calls == 1);
	Test_assert(t, "HLSL prefix failure leaks nothing", !hState.live);
	Test_assert(t, "HLSL prefix failure clears the output", !result.ptr && !c::CharString_length(result));

	c::CharString_free(&result, &hAlloc);

	Test_assert(t, "HLSL failed output cleanup is safe", !hState.live);

	//The HLSL suffix append fails after a successful prefix copy: the string the function created must be
	// released by its cleanup and the output cleared

	TestTypeIdFailAllocator hState2 = { .alloc = t->alloc, .failAt = 2 };
	const c::Allocator hAlloc2 = { .ptr = &hState2, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	result = c::CharString_createNull();
	err = c::Error_none();

	Test_assert(t, "HLSL suffix allocation fails", !c::CharString_createFromETypeIdHLSL(
		(c::TypeId) c::ETypeId_F32x2, c::EHLSLStringifyFlags_None, &hAlloc2, &result, &err
	));

	Test_assert(t, "HLSL suffix failure reports allocation error", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "HLSL suffix failure follows a successful prefix allocation", hState2.calls == 2);
	Test_assert(t, "HLSL suffix failure releases the prefix allocation", !hState2.live);
	Test_assert(t, "HLSL suffix failure clears the output", !result.ptr && !c::CharString_length(result));

	c::CharString_free(&result, &hAlloc2);

	Test_assert(t, "HLSL suffix failed output cleanup is safe", !hState2.live);
}

extern "C" void Test_typeIdStrings(c::Test *t) {
	Test_typeIdCNames(t);
	Test_typeIdHlslNames(t);
	Test_typeIdHlslFlags(t);
	Test_typeIdNullErr(t);
	Test_typeIdParseInvalid(t);
	Test_typeIdParseNul(t);
	Test_typeIdFailures(t);
}
