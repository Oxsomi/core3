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

//formats/oiSH/test/test_oiSH_entry_ext.cpp

#include "formats/oiSH.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the
// wrapper, which already pulled sh_file.h (and with it the string and stream C headers) in there.

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/test/basic_alloc.h"
}}

using namespace oxc::c;

static const struct {

	const C8 *section;
	U16 value;
	Bool expected;

} kWaveSpot[] = {
	{ "SHEntry_isValidWaveSize 0x0000 all zero, none", 0x0000, true },
	{ "SHEntry_isValidWaveSize 0x0003 required only, 4 lanes", 0x0003, true },
	{ "SHEntry_isValidWaveSize 0x0008 required only, 128 lanes", 0x0008, true },
	{ "SHEntry_isValidWaveSize 0x0002 required code 2, not a wave size", 0x0002, false },
	{ "SHEntry_isValidWaveSize 0x0009 required code 9, not a wave size", 0x0009, false },
	{ "SHEntry_isValidWaveSize 0x0330 min equals max, 4 lanes", 0x0330, true },
	{ "SHEntry_isValidWaveSize 0x0880 min equals max, 128 lanes", 0x0880, true },
	{ "SHEntry_isValidWaveSize 0x0380 min above max", 0x0380, false },
	{ "SHEntry_isValidWaveSize 0x0300 min zero, max set", 0x0300, false },
	{ "SHEntry_isValidWaveSize 0x0030 min set, max zero", 0x0030, false },
	{ "SHEntry_isValidWaveSize 0x3000 preferred without bounds", 0x3000, false },
	{ "SHEntry_isValidWaveSize 0x3830 preferred equals min", 0x3830, true },
	{ "SHEntry_isValidWaveSize 0x8830 preferred equals max", 0x8830, true },
	{ "SHEntry_isValidWaveSize 0x5830 preferred inside", 0x5830, true },
	{ "SHEntry_isValidWaveSize 0x3540 preferred below min", 0x3540, false },
	{ "SHEntry_isValidWaveSize 0x8540 preferred above max", 0x8540, false },
	{ "SHEntry_isValidWaveSize 0x2830 preferred code 2, not a wave size", 0x2830, false },
	{ "SHEntry_isValidWaveSize 0x9830 preferred code 9, not a wave size", 0x9830, false },
	{ "SHEntry_isValidWaveSize 0x3333 required mixed with others", 0x3333, false },
	//0x3003: required 4 lanes with a preferred size only and no range, which the required rule refuses.
	{ "SHEntry_isValidWaveSize 0x3003 required with preferred only", 0x3003, false },
	{ "SHEntry_isValidWaveSize 0xFFFF all codes 15, not wave sizes", 0xFFFF, false },
	{ "SHEntry_isValidWaveSize 0xF830 preferred code 15, not a wave size", 0xF830, false },
};

static const struct {

	const C8 *section;
	ESHExtension extensions;
	U16 expected;

} kMinShaderModel[] = {
	//None: no bit set, the base 6.5 model is returned untouched.
	{ "ESHExtension_minShaderModel None", ESHExtension_None, 0x0605 },
	//AtomicI64: one bit of the 6.6 group (AtomicI64, ComputeDeriv, PAQ, DescriptorHeap).
	{ "ESHExtension_minShaderModel AtomicI64", ESHExtension_AtomicI64, 0x0606 },
	//ComputeDeriv: alone, it pins the ComputeDeriv bit of the 6.6 mask.
	{ "ESHExtension_minShaderModel ComputeDeriv", ESHExtension_ComputeDeriv, 0x0606 },
	//PAQ: alone, it pins the PAQ bit of the 6.6 mask.
	{ "ESHExtension_minShaderModel PAQ", ESHExtension_PAQ, 0x0606 },
	//DescriptorHeap: alone, it pins the DescriptorHeap bit of the 6.6 mask.
	{ "ESHExtension_minShaderModel DescriptorHeap", ESHExtension_DescriptorHeap, 0x0606 },
	//WriteMSTexture: the only extension that bumps to 6.7 on its own.
	{ "ESHExtension_minShaderModel WriteMSTexture", ESHExtension_WriteMSTexture, 0x0607 },
	//RayMicromapOpacity: one bit of the 6.9 ray group (RayReorder, RayMicromapOpacity).
	{ "ESHExtension_minShaderModel RayMicromapOpacity", ESHExtension_RayMicromapOpacity, 0x0609 },
	//RayReorder: alone, it pins the RayReorder bit of the 6.9 mask.
	{ "ESHExtension_minShaderModel RayReorder", ESHExtension_RayReorder, 0x0609 },
	//CoopVec: one bit of the 6.10 group (CoopVec, CoopMat, CoopFP8, CoopVecTraining, RayTriPosition).
	{ "ESHExtension_minShaderModel CoopVec", ESHExtension_CoopVec, 0x060A },
	//CoopMat: alone, it pins the CoopMat bit of the 6.10 mask.
	{ "ESHExtension_minShaderModel CoopMat", ESHExtension_CoopMat, 0x060A },
	//CoopFP8: alone, it pins the CoopFP8 bit of the 6.10 mask.
	{ "ESHExtension_minShaderModel CoopFP8", ESHExtension_CoopFP8, 0x060A },
	//CoopVecTraining: alone, it pins the CoopVecTraining bit of the 6.10 mask.
	{ "ESHExtension_minShaderModel CoopVecTraining", ESHExtension_CoopVecTraining, 0x060A },
	//RayTriPosition: alone, it pins the RayTriPosition bit of the 6.10 mask.
	{ "ESHExtension_minShaderModel RayTriPosition", ESHExtension_RayTriPosition, 0x060A },
	//AtomicI64 | WriteMSTexture: a 6.6 bit under a 6.7 bit, the higher bump wins.
	{ "ESHExtension_minShaderModel AtomicI64 | WriteMSTexture",
		(ESHExtension) (ESHExtension_AtomicI64 | ESHExtension_WriteMSTexture), 0x0607
	},
	//WriteMSTexture | CoopVec: a 6.7 bit under a 6.10 bit, the higher bump wins.
	{ "ESHExtension_minShaderModel WriteMSTexture | CoopVec",
		(ESHExtension) (ESHExtension_WriteMSTexture | ESHExtension_CoopVec), 0x060A
	},
	//RayReorder | RayMicromapOpacity: both bits of the 6.9 ray group together.
	{ "ESHExtension_minShaderModel RayReorder | RayMicromapOpacity",
		(ESHExtension) (ESHExtension_RayReorder | ESHExtension_RayMicromapOpacity), 0x0609
	},
	//DescriptorHeap | RayTriPosition: a 6.6 bit under a 6.10 bit from two different groups.
	{ "ESHExtension_minShaderModel DescriptorHeap | RayTriPosition",
		(ESHExtension) (ESHExtension_DescriptorHeap | ESHExtension_RayTriPosition), 0x060A
	},
	//ESHExtension_All: every bit set, the highest bump of all four groups wins.
	{ "ESHExtension_minShaderModel ESHExtension_All", ESHExtension_All, 0x060A },
	//bit 30: a bit past the named extensions matches no group, the base model stays.
	{ "ESHExtension_minShaderModel bit 30", (ESHExtension) (1u << 30), 0x0605 },
	//bit 31: the topmost bit matches no group either, the base model stays.
	{ "ESHExtension_minShaderModel bit 31", (ESHExtension) (1u << 31), 0x0605 },
};

static const struct {

	const C8 *section;
	TypeId typeId;
	EHLSLStringifyFlags flags;
	SHValue value;
	const C8 *expected;

} kStringifyHLSL[] = {
	{ "SHValue_stringifyHLSL B1 false", (TypeId) ETypeId_B1, EHLSLStringifyFlags_None,
		SHValue { .vu64 = { 0 } },
		"false"
	},
	{ "SHValue_stringifyHLSL B1 true", (TypeId) ETypeId_B1, EHLSLStringifyFlags_None,
		SHValue { .vu64 = { 1 } },
		"true"
	},
	{ "SHValue_stringifyHLSL I8 -128", (TypeId) ETypeId_I8, EHLSLStringifyFlags_None,
		SHValue { .vi8 = { -128 } },
		"-128"
	},
	{ "SHValue_stringifyHLSL I8 0", (TypeId) ETypeId_I8, EHLSLStringifyFlags_None,
		SHValue { .vi8 = { 0 } },
		"0"
	},
	{ "SHValue_stringifyHLSL I8 127", (TypeId) ETypeId_I8, EHLSLStringifyFlags_None,
		SHValue { .vi8 = { 127 } },
		"127"
	},
	{ "SHValue_stringifyHLSL I16 -32768", (TypeId) ETypeId_I16, EHLSLStringifyFlags_None,
		SHValue { .vi16 = { -32768 } },
		"-32768"
	},
	{ "SHValue_stringifyHLSL I16 32767", (TypeId) ETypeId_I16, EHLSLStringifyFlags_None,
		SHValue { .vi16 = { 32767 } },
		"32767"
	},
	{ "SHValue_stringifyHLSL I32 -2147483648", (TypeId) ETypeId_I32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x80000000 } },
		"-2147483648"
	},
	{ "SHValue_stringifyHLSL I32 2147483647", (TypeId) ETypeId_I32, EHLSLStringifyFlags_None,
		SHValue { .vi32 = { 2147483647 } },
		"2147483647"
	},
	{ "SHValue_stringifyHLSL I64 -9223372036854775808", (TypeId) ETypeId_I64, EHLSLStringifyFlags_None,
		SHValue { .vu64 = { (U64) 1 << 63 } },
		"-9223372036854775808"
	},
	{ "SHValue_stringifyHLSL I64 9223372036854775807", (TypeId) ETypeId_I64, EHLSLStringifyFlags_None,
		SHValue { .vi64 = { 9223372036854775807 } },
		"9223372036854775807"
	},
	{ "SHValue_stringifyHLSL U8 255", (TypeId) ETypeId_U8, EHLSLStringifyFlags_None,
		SHValue { .vu8 = { 255 } },
		"255"
	},
	{ "SHValue_stringifyHLSL U16 65535", (TypeId) ETypeId_U16, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 65535 } },
		"65535"
	},
	{ "SHValue_stringifyHLSL U32 4294967295", (TypeId) ETypeId_U32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 4294967295 } },
		"4294967295"
	},
	{ "SHValue_stringifyHLSL U64 18446744073709551615", (TypeId) ETypeId_U64, EHLSLStringifyFlags_None,
		SHValue { .vu64 = { ~(U64) 0 } },
		"18446744073709551615"
	},
	{ "SHValue_stringifyHLSL F32 0.0", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x00000000 } },
		"asfloat(0x00000000u)"
	},
	{ "SHValue_stringifyHLSL F32 -0.0", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x80000000 } },
		"asfloat(0x80000000u)"
	},
	{ "SHValue_stringifyHLSL F32 1.0", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x3F800000 } },
		"asfloat(0x3F800000u)"
	},
	{ "SHValue_stringifyHLSL F32 -1.0", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0xBF800000 } },
		"asfloat(0xBF800000u)"
	},
	{ "SHValue_stringifyHLSL F32 FLT_MAX", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x7F7FFFFF } },
		"asfloat(0x7F7FFFFFu)"
	},
	{ "SHValue_stringifyHLSL F32 min subnormal", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x00000001 } },
		"asfloat(0x00000001u)"
	},
	{ "SHValue_stringifyHLSL F32 inf", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x7F800000 } },
		"asfloat(0x7F800000u)"
	},
	{ "SHValue_stringifyHLSL F64 0.0 with HasF64", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { 0.0 } },
		"asdouble(0x00000000u, 0x00000000u)"
	},
	{ "SHValue_stringifyHLSL F64 1.0 with HasF64", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { 1.0 } },
		"asdouble(0x00000000u, 0x3FF00000u)"
	},
	{ "SHValue_stringifyHLSL F64 -1.0 with HasF64", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { -1.0 } },
		"asdouble(0x00000000u, 0xBFF00000u)"
	},
	{ "SHValue_stringifyHLSL F64 1e300 with HasF64", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { 1e300 } },
		"asdouble(0x8800759Cu, 0x7E37E43Cu)"
	},
	{ "SHValue_stringifyHLSL F64 DBL_MAX with HasF64", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { 1.7976931348623157e308 } },
		"asdouble(0xFFFFFFFFu, 0x7FEFFFFFu)"
	},
	{ "SHValue_stringifyHLSL F64 min subnormal with HasF64", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { 5e-324 } },
		"asdouble(0x00000001u, 0x00000000u)"
	},
	{ "SHValue_stringifyHLSL F16 1.0 with Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_Has16Bit,
		SHValue { .vu16 = { 0x3C00 } },
		"asfloat16((uint16_t) 0x3C00)"
	},
	{ "SHValue_stringifyHLSL F16 -1.0 with Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_Has16Bit,
		SHValue { .vu16 = { 0xBC00 } },
		"asfloat16((uint16_t) 0xBC00)"
	},
	{ "SHValue_stringifyHLSL F16 inf with Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_Has16Bit,
		SHValue { .vu16 = { 0x7C00 } },
		"asfloat16((uint16_t) 0x7C00)"
	},
	{ "SHValue_stringifyHLSL F16 1.0 without Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 0x3C00 } },
		"asfloat(0x3F800000u)"
	},
	{ "SHValue_stringifyHLSL F16 -2.0 without Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 0xC000 } },
		"asfloat(0xC0000000u)"
	},
	{ "SHValue_stringifyHLSL F16 65504 without Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 0x7BFF } },
		"asfloat(0x477FE000u)"
	},
	{ "SHValue_stringifyHLSL F16 min subnormal without Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 0x0001 } },
		"asfloat(0x33800000u)"
	},
	{ "SHValue_stringifyHLSL F16 inf without Has16Bit", (TypeId) ETypeId_F16, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 0x7C00 } },
		"asfloat(0x7F800000u)"
	},
	{ "SHValue_stringifyHLSL F32x2 1.0 -2.0", (TypeId) ETypeId_F32x2, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x3F800000, 0xC0000000 } },
		"float2(asfloat(0x3F800000u), asfloat(0xC0000000u))"
	},
	{ "SHValue_stringifyHLSL F32x3 1 2 3", (TypeId) ETypeId_F32x3, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x3F800000, 0x40000000, 0x40400000 } },
		"float3(asfloat(0x3F800000u), asfloat(0x40000000u), asfloat(0x40400000u))"
	},
	{ "SHValue_stringifyHLSL F32x4 zeros", (TypeId) ETypeId_F32x4, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x00000000, 0x00000000, 0x00000000, 0x00000000 } },
		"float4(asfloat(0x00000000u), asfloat(0x00000000u), asfloat(0x00000000u), asfloat(0x00000000u))"
	},
	{ "SHValue_stringifyHLSL F16x2 with Has16Bit", (TypeId) ETypeId_F16x2, EHLSLStringifyFlags_Has16Bit,
		SHValue { .vu16 = { 0x3C00, 0xBC00 } },
		"float16_t2(asfloat16((uint16_t) 0x3C00), asfloat16((uint16_t) 0xBC00))"
	},
	{ "SHValue_stringifyHLSL F16x2 without Has16Bit", (TypeId) ETypeId_F16x2, EHLSLStringifyFlags_None,
		SHValue { .vu16 = { 0x3C00, 0xC000 } },
		"float2(asfloat(0x3F800000u), asfloat(0xC0000000u))"
	},
	{ "SHValue_stringifyHLSL F64x2 with HasF64", (TypeId) ETypeId_F64x2, EHLSLStringifyFlags_HasF64,
		SHValue { .vf64 = { 1.0, -1.0 } },
		"double2(asdouble(0x00000000u, 0x3FF00000u), asdouble(0x00000000u, 0xBFF00000u))"
	},
	{ "SHValue_stringifyHLSL I32x2 1 -1", (TypeId) ETypeId_I32x2, EHLSLStringifyFlags_None,
		SHValue { .vi32 = { 1, -1 } },
		"int2(1, -1)"
	},
	{ "SHValue_stringifyHLSL U32x3 0 1 max", (TypeId) ETypeId_U32x3, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x00000000, 0x00000001, 0xFFFFFFFF } },
		"uint3(0, 1, 4294967295)"
	},
	{ "SHValue_stringifyHLSL I64x2 with HasI64", (TypeId) ETypeId_I64x2, EHLSLStringifyFlags_HasI64,
		SHValue { .vi64 = { 1, -1 } },
		"int64_t2(1, -1)"
	},
	{ "SHValue_stringifyHLSL I16x2 with Has16Bit", (TypeId) ETypeId_I16x2, EHLSLStringifyFlags_Has16Bit,
		SHValue { .vi16 = { -32768, 32767 } },
		"int16_t2(-32768, 32767)"
	},
	{ "SHValue_stringifyHLSL I16x2 without Has16Bit", (TypeId) ETypeId_I16x2, EHLSLStringifyFlags_None,
		SHValue { .vi16 = { -2, 2 } },
		"int2(-2, 2)"
	},
	{ "SHValue_stringifyHLSL I8x2 without IsStrict", (TypeId) ETypeId_I8x2, EHLSLStringifyFlags_None,
		SHValue { .vi8 = { -128, 127 } },
		"int2(-128, 127)"
	},
	{ "SHValue_stringifyHLSL B1x2", (TypeId) ETypeId_B1x2, EHLSLStringifyFlags_None,
		SHValue { .vu64 = { 1 } },
		"bool2(true, false)"
	},
	{ "SHValue_stringifyHLSL F32x2x2", (TypeId) ETypeId_F32x2x2, EHLSLStringifyFlags_None,
		SHValue { .vu32 = { 0x3F800000, 0x40000000, 0x40400000, 0x40800000 } },
		"float2x2(float2(asfloat(0x3F800000u), asfloat(0x40000000u)), "
		"float2(asfloat(0x40400000u), asfloat(0x40800000u)))"
	},
	{ "SHValue_stringifyHLSL F16x2x2 with Has16Bit", (TypeId) ETypeId_F16x2x2, EHLSLStringifyFlags_Has16Bit,
		SHValue { .vu16 = { 0x3C00, 0x4000, 0x4200, 0x4400 } },
		"float16_t2x2(float16_t2(asfloat16((uint16_t) 0x3C00), asfloat16((uint16_t) 0x4000)), "
		"float16_t2(asfloat16((uint16_t) 0x4200), asfloat16((uint16_t) 0x4400)))"
	},
};

//An allocator that always fails, for the out-of-memory rows; the callbacks travel to the C
// Allocator struct, so they keep C linkage

static U64 failingAllocCalls = 0;

extern "C" {

static Bool failingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;
	++failingAllocCalls;

	retError(clean, Error_outOfMemory(0, "test_oiSH_entry_ext() failingAlloc() simulated OOM"));

clean:
	return s_uccess;
}

static void failingFree(void *allocator, Buffer buf) {
	(void) allocator;
	(void) buf;
}

}

static const Allocator kFailingAllocator = {
	.ptr = NULL,
	.alloc = failingAlloc,
	.free = failingFree
};

//Counts allocations while delegating to the tracked BasicAllocator, so the
// leak check in main still sees every buffer this test allocates.

static U64 countingAllocs = 0;

extern "C" {

static Bool countingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {
	(void) allocator;
	++countingAllocs;
	return BasicAllocator_instance.alloc(BasicAllocator_instance.ptr, length, output, e_rr);
}

static void countingFree(void *allocator, Buffer buf) {
	(void) allocator;
	BasicAllocator_instance.free(BasicAllocator_instance.ptr, buf);
}

}

static const Allocator kCountingAllocator = {
	.ptr = NULL,
	.alloc = countingAlloc,
	.free = countingFree
};

//A valid value for the rows that fail for reasons other than the value.
static const SHValue kStringifyAnyValue = { .vu32 = { 0x3F800000 } };

//A Bool scalar value for the out-of-memory row.
static const SHValue kStringifyOomValue = { .vu64 = { 1 } };

typedef struct StringifyFailCase {

	const C8 *section;
	const C8 *sectionNullErr;
	const SHValue *value;
	TypeId typeId;
	EHLSLStringifyFlags flags;
	const Allocator *allocator;
	EGenericError expected;
	const C8 *seed;
	Bool nullVal;

} StringifyFailCase;

static const StringifyFailCase kStringifyFail[] = {
	//F1: a missing value is a null pointer
	{ "SHValue_stringifyHLSL null value rejected",
		"SHValue_stringifyHLSL null value rejected with null e_rr",
		NULL, (TypeId) ETypeId_F32, EHLSLStringifyFlags_None, NULL, EGenericError_NullPointer, NULL, false
	},
	//F2: a null output is rejected before anything is written
	{ "SHValue_stringifyHLSL null val rejected",
		"SHValue_stringifyHLSL null val rejected with null e_rr",
		&kStringifyAnyValue, (TypeId) ETypeId_F32, EHLSLStringifyFlags_None, NULL, EGenericError_InvalidState,
		NULL, true
	},
	//F3: a val that is not empty is rejected and keeps its content
	{ "SHValue_stringifyHLSL non-empty val rejected",
		"SHValue_stringifyHLSL non-empty val rejected with null e_rr",
		&kStringifyAnyValue, (TypeId) ETypeId_F32, EHLSLStringifyFlags_None, NULL, EGenericError_InvalidState,
		"keep", false
	},
	//F4: an F64x2 without HasF64 is refused by the prefix check
	{ "SHValue_stringifyHLSL F64x2 without HasF64 rejected",
		"SHValue_stringifyHLSL F64x2 without HasF64 rejected with null e_rr",
		&kStringifyAnyValue, (TypeId) ETypeId_F64x2, EHLSLStringifyFlags_None, NULL, EGenericError_InvalidState,
		NULL, false
	},
	//F5: an I64x2 without HasI64 is refused by the prefix check
	{ "SHValue_stringifyHLSL I64x2 without HasI64 rejected",
		"SHValue_stringifyHLSL I64x2 without HasI64 rejected with null e_rr",
		&kStringifyAnyValue, (TypeId) ETypeId_I64x2, EHLSLStringifyFlags_None, NULL, EGenericError_InvalidState,
		NULL, false
	},
	//F6: strict mode refuses 8-bit integers outright
	{ "SHValue_stringifyHLSL I8x2 with IsStrict rejected",
		"SHValue_stringifyHLSL I8x2 with IsStrict rejected with null e_rr",
		&kStringifyAnyValue, (TypeId) ETypeId_I8x2, EHLSLStringifyFlags_IsStrict, NULL, EGenericError_InvalidState,
		NULL, false
	},
	//F7: strict mode without 16-bit types refuses halves
	{ "SHValue_stringifyHLSL F16x2 with IsStrict without Has16Bit rejected",
		"SHValue_stringifyHLSL F16x2 with IsStrict without Has16Bit rejected with null e_rr",
		&kStringifyAnyValue, (TypeId) ETypeId_F16x2, EHLSLStringifyFlags_IsStrict, NULL, EGenericError_InvalidState,
		NULL, false
	},
	//F8: the failing allocator fails the first append of a Bool scalar
	{ "SHValue_stringifyHLSL out of memory rejected",
		"SHValue_stringifyHLSL out of memory rejected with null e_rr",
		&kStringifyOomValue, (TypeId) ETypeId_B1, EHLSLStringifyFlags_None, &kFailingAllocator,
		EGenericError_OutOfMemory, NULL, false
	},
};
//Runs one failing row twice, with a real Error and with e_rr NULL: a rejection must leave val as
// it was seeded, and a failing-allocator row must see at least one allocation attempt first
static void runStringifyFailCase(Test *t, const StringifyFailCase *row) {

	const Allocator *alloc = row->allocator ? row->allocator : t->alloc;
	CharString val = row->seed ? CharString_createRefCStrConst(row->seed) : CharString_createNull();
	Error err = Error_none();
	CharString *valPtr = row->nullVal ? NULL : &val;
	const Bool ok = SHValue_stringifyHLSL(row->value, row->typeId, row->flags, alloc, valPtr, &err);
	const Bool okNull = SHValue_stringifyHLSL(row->value, row->typeId, row->flags, alloc, valPtr, NULL);
	const Bool seedKept = row->seed
		? CharString_equalsCStringSensitive(&val, row->seed)
		: CharString_length(val) == 0;
	const Bool untouched = row->nullVal || seedKept;
	const Bool allocTried = alloc != &kFailingAllocator || failingAllocCalls > 0;

	Test_assert(t, row->section, !ok && err.genericError == row->expected && untouched && allocTried);
	Test_assert(t, row->sectionNullErr, !okNull && untouched);

	CharString_free(&val, t->alloc);
}

//The four entry points below keep their C names and C linkage; the shared header declares them
// with C linkage for the C registration line in test_oiSH_main.c.

extern "C" void Test_SHEntryIsValidWaveSize(Test *t) {

	Test_setModule(t, "SHEntry_isValidWaveSize");

	//The spot rows pin each edge of the rule: the four lane-count codes, the required-code exclusion,
	// the min/max ordering, and the preferred code falling inside the bounds

	for(U64 i = 0; i < sizeof(kWaveSpot) / sizeof(kWaveSpot[0]); ++i)
		Test_assert(t, kWaveSpot[i].section,
			SHEntry_isValidWaveSize(kWaveSpot[i].value) == kWaveSpot[i].expected
		);
}

extern "C" void Test_ESHExtensionMinShaderModel(Test *t) {

	Test_setModule(t, "ESHExtension_minShaderModel");

	//The empty set, every bit of every bump group on its own, combinations stacking to the highest
	// model they name, all bits set, and bits no group names (30 and 31), which leave the base model

	for(U64 i = 0; i < sizeof(kMinShaderModel) / sizeof(kMinShaderModel[0]); ++i)
		Test_assert(t, kMinShaderModel[i].section,
			ESHExtension_minShaderModel(kMinShaderModel[i].extensions) == kMinShaderModel[i].expected
		);
}

extern "C" void Test_SHValueStringifyHLSL(Test *t) {

	Test_setModule(t, "SHValue_stringifyHLSL");

	//Every success row states the HLSL literal the function must produce for the value and flags;
	//the expected strings never come from the function under test

	for(U64 i = 0; i < sizeof(kStringifyHLSL) / sizeof(kStringifyHLSL[0]); ++i) {

		CharString val = CharString_createNull();
		Error err = Error_none();
		const Bool ok = SHValue_stringifyHLSL(
			&kStringifyHLSL[i].value, kStringifyHLSL[i].typeId, kStringifyHLSL[i].flags, t->alloc, &val, &err
		);

		Test_assert(t, kStringifyHLSL[i].section,
			ok && CharString_equalsCStringSensitive(&val, kStringifyHLSL[i].expected)
		);

		CharString_free(&val, t->alloc);
	}

	//The table above lists every failing case; each runs twice inside runStringifyFailCase, and the
	// failing allocator counts its calls, so start the count from zero

	failingAllocCalls = 0;

	for(U64 i = 0; i < sizeof(kStringifyFail) / sizeof(kStringifyFail[0]); ++i)
		runStringifyFailCase(t, &kStringifyFail[i]);
}

extern "C" void Test_SHExtensionSetLogNames(Test *t) {

	Test_setModule(t, "SHExtensionSet_logNames");

	//The function only logs, so the rows check that it runs clean: an empty set allocates nothing, a
	// full set allocates through the tracked allocator, and a failing allocator is survived

	countingAllocs = 0;

	const SHExtensionSet noneSet = { ESHExtension_None, ESHExtension2_None };
	SHExtensionSet_logNames(noneSet, &kCountingAllocator);

	Test_assert(t, "SHExtensionSet_logNames empty set allocates nothing", countingAllocs == 0);

	countingAllocs = 0;

	const SHExtensionSet allSet = { ESHExtension_All, ESHExtension2_All };
	SHExtensionSet_logNames(allSet, &kCountingAllocator);

	Test_assert(t, "SHExtensionSet_logNames full set allocates through the allocator", countingAllocs > 0);

	failingAllocCalls = 0;

	SHExtensionSet_logNames(allSet, &kFailingAllocator);

	Test_assert(t, "SHExtensionSet_logNames survives a failing allocator", failingAllocCalls > 0);
}
