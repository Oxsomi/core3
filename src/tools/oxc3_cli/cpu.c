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

//tools/oxc3_cli/cpu.c

#include "tools/oxc3_cli/cli.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "types/base/error.h"
#include "types/base/constants.h"

//Lists the current CPU: logical cores, physical memory,
// and the ECPUFeatures capability flags detected once at Platform_create.
//This lets you see, at a glance, which operations have a hardware / wide-SIMD "full speed" path on this machine
// (mirrors "OxC3 graphics devices" for the CPU side).

//The cpus a class's workers are placed on, as ranges ("256-263, 272"); nothing where they can't be placed

static Bool CLI_logCpus(const C8 *name, ListU32 cpus, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	CharString line = CharString_createNull();

	if(!cpus.length)
		goto clean;

	for(U64 i = 0; i < cpus.length; ) {

		U64 last = i;

		while(last + 1 < cpus.length && cpus.ptr[last + 1] == cpus.ptr[last] + 1)
			++last;

		gotoIfError3(clean, CharString_appendFormat(
			alloc, &line, e_rr, i == last ? "%s%"PRIu32 : "%s%"PRIu32"-%"PRIu32,
			i ? ", " : "", cpus.ptr[i], cpus.ptr[last]
		));

		i = last + 1;
	}

	Log_debugLnx(
		"\t%s CPUs%s: %.*s", name, _PLATFORM_TYPE == PLATFORM_WINDOWS ? " (CPU set ids)" : "",
		(int) CharString_length(line), line.ptr
	);

clean:
	CharString_free(&line, alloc);
	return s_uccess;
}

//A perf record compares this text with the one it keeps, so rewording it makes every record before it incomparable

Bool CLI_powerTextFor(const Allocator *alloc, const PlatformPowerState *state, CharString *text, Error *e_rr) {

	Bool s_uccess = true;

	static const C8 *sources[] = { "unknown", "battery", "ac" };
	static const C8 *schemes[] = { "", "best power efficiency", "balanced", "best performance" };

	gotoIfError3(clean, CharString_appendFormat(alloc, text, e_rr, "%s", sources[state->source]));

	if(state->scheme == EPowerScheme_Other)
		gotoIfError3(clean, CharString_appendFormat(
			alloc, text, e_rr,
			", power mode %08"PRIx32"-%04"PRIx16"-%04"PRIx16"-%02"PRIx8"%02"PRIx8"-"
			"%02"PRIx8"%02"PRIx8"%02"PRIx8"%02"PRIx8"%02"PRIx8"%02"PRIx8,
			state->schemeData1, state->schemeData2, state->schemeData3,
			state->schemeData4[0], state->schemeData4[1], state->schemeData4[2], state->schemeData4[3],
			state->schemeData4[4], state->schemeData4[5], state->schemeData4[6], state->schemeData4[7]
		));
	else if(state->scheme != EPowerScheme_None)
		gotoIfError3(clean, CharString_appendFormat(alloc, text, e_rr, ", %s", schemes[state->scheme]));

	if(state->saver)
		gotoIfError3(clean, CharString_appendFormat(alloc, text, e_rr, ", energy saver"));

clean:
	return s_uccess;
}

Bool CLI_powerText(const Allocator *alloc, CharString *text, Error *e_rr) {
	const PlatformPowerState state = Platform_getPowerState();
	return CLI_powerTextFor(alloc, &state, text, e_rr);
}

Bool CLI_cpuDevices(const ParsedArgs *args) {

	if(!args)
		return false;

	const ECPUFeatures f = Platform_instance->cpuFeatures;
	const PlatformCPUInfo *info = &Platform_instance->cpuInfo;

	static const C8 *vendorNames[] = {
		"Unknown", "Intel", "AMD", "Apple", "ARM", "Qualcomm", "NVIDIA", "Ampere", "Samsung"
	};

	Log_debugLnx("CPU:");

	if(info->brand[0])
		Log_debugLnx("\t%s", info->brand);

	Log_debugLnx("\tVendor: %s", vendorNames[info->vendor < ECPUVendor_Count ? info->vendor : ECPUVendor_Unknown]);

	if(info->physicalCores)
		Log_debugLnx("\tCores: %"PRIu32" physical, %"PRIu32" logical", info->physicalCores, info->logicalCores);
	else
		Log_debugLnx("\tLogical cores: %"PRIu32, info->logicalCores);

	if(info->performance.logicalCores || info->efficiency.logicalCores) {

		Log_debugLnx(
			"\tHybrid: %"PRIu32" performance cores (%"PRIu32" threads) + "
			"%"PRIu32" efficiency cores (%"PRIu32" threads)",
			info->performance.physicalCores, info->performance.logicalCores,
			info->efficiency.physicalCores, info->efficiency.logicalCores
		);

		if (
			!CLI_logCpus("Performance", info->performance.cpus, NULL) ||
			!CLI_logCpus("Efficiency", info->efficiency.cpus, NULL)
		)
			return false;
	}

	if(info->numaNodes > 1)
		Log_debugLnx("\tNUMA nodes: %"PRIu32, info->numaNodes);

	if(info->l1DataCacheBytes)
		Log_debugLnx("\tL1 data cache: %"PRIu64" KiB (per core)", info->l1DataCacheBytes / 1024);

	if(info->l2CacheBytes)
		Log_debugLnx("\tL2 cache: %"PRIu64" KiB (per core)", info->l2CacheBytes / 1024);

	if(info->l3CacheBytes)
		Log_debugLnx("\tL3 cache: %"PRIu64" MiB (shared)", info->l3CacheBytes / (1024 * 1024));

	const U64 ram = Platform_getPhysicalRAM();
	const U64 avail = Platform_getAvailableRAM();

	if(ram)
		Log_debugLnx("\tMemory: %"PRIu64" MiB total", ram / (1024 * 1024));

	if(avail)
		Log_debugLnx("\tMemory available: %"PRIu64" MiB", avail / (1024 * 1024));

	CharString power = CharString_createNull();
	Error err = Error_none();
	Bool s_uccess = CLI_powerText(Platform_instance->alloc, &power, &err);

	if(s_uccess)
		Log_debugLnx("\tPower: %.*s", (int) CharString_length(power), power.ptr);

	else Error_print(Platform_instance->alloc, &err, ELogLevel_Error, ELogOptions_Default);

	CharString_free(&power, Platform_instance->alloc);

	Log_debugLnx("\tCapabilities (full-speed hardware paths):");

	static const struct { ECPUFeatures bit; const C8 *name; } caps[] = {
		{ ECPUFeatures_HwCRC32C,  "CRC32C (hardware)" },
		{ ECPUFeatures_HwAES,     "AES128 (hardware)" },
		{ ECPUFeatures_HwAES256,  "AES256 (full-speed, wide)" },
		{ ECPUFeatures_HwSHA256,  "SHA-256 (hardware)" },
		{ ECPUFeatures_F16C,      "F16 <-> F32 conversion" },
		{ ECPUFeatures_Vec8i,     "256-bit integer SIMD (vec8i / AVX2)" },
		{ ECPUFeatures_Vec16i,    "512-bit integer SIMD (vec16i / AVX512)" },
		{ ECPUFeatures_Int8Dot,   "int8 dot-product (VNNI / DotProd)" },
		{ ECPUFeatures_PCLMULQDQ, "Carry-less multiply (GHASH / GCM)" },
		{ ECPUFeatures_FMA,       "Fused multiply-add" },
		{ ECPUFeatures_AVX,       "256-bit float SIMD (AVX)" },
		{ ECPUFeatures_F16Arith,  "F16 arithmetic lanes (FP16)" }
	};

	for(U64 i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i)
		Log_debugLnx("\t\t%-40s %s", caps[i].name, (f & caps[i].bit) ? "yes" : "no");

	return s_uccess;
}

//One-shot diagnostic dump: CPU + graphics devices + audio devices.
//Handy for "please run OxC3 devices all and paste the output" support requests.

Bool CLI_infoAll(const ParsedArgs *args) {

	if(!args)
		return false;

	//Force the verbose device print so a pasted dump includes each GPU's full capability/feature list.

	ParsedArgs verbose = *args;
	verbose.flags |= EOperationFlags_Verbose;

	const Bool cpu = CLI_cpuDevices(args);

	Log_debugLnx("");
	const Bool gpu = CLI_devicesGpu(&verbose);

	Log_debugLnx("");
	const Bool audio = CLI_audioDevices(args);

	return cpu && gpu && audio;
}
