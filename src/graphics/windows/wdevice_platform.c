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

//graphics/windows/wdevice_platform.c

#include "types/base/platform_types.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>
#include <winternl.h>
#include <d3dkmthk.h>

//The platform part of a Windows device: the kernel's per process video memory statistics, queried through
// D3DKMTQueryStatistics, which gdi32.dll exports. The entry is looked up from gdi32 once, when the device is
// created, together with the process handle the query names; the adapter LUID is already device state (info.luid),
// so the block holds nothing else. A gdi32 without the export is not a failure: the device records "unsupported"
// and GraphicsDeviceRef_getResidency returns false.

typedef NTSTATUS (APIENTRY *GraphicsDevice_queryStatisticsFunc)(const D3DKMT_QUERYSTATISTICS *query);

static_assert(
	EGraphicsResidencyClass_Count == D3DKMT_QUERYSTATISTICS_ALLOCATION_PRIORITY_CLASS_MAX,
	"GraphicsDeviceResidency::demotedByClass mirrors the kernel's residency priority classes"
);

//Defined here only: the device holds the block inline (the U64 platform field in device.h), and nothing outside
// this file touches its contents.

typedef struct GraphicsDevicePlatform {
	GraphicsDevice_queryStatisticsFunc queryStatistics;   //NULL where gdi32 has no such export: the query is unsupported
	HMODULE gdi32;                                        //This device's own reference to the module, given back at free
	HANDLE process;                                       //The process handle the query names, taken at setup
} GraphicsDevicePlatform;

//The struct must fit the inline platform block in the device, and not need more alignment than the block has.
static_assert(
	sizeof(GraphicsDevicePlatform) <= sizeof(((GraphicsDevice*) 0)->platform),
	"GraphicsDevicePlatform must fit the device's inline platform block"
);

static_assert(
	alignof(GraphicsDevicePlatform) <= alignof(((GraphicsDevice*) 0)->platform),
	"GraphicsDevicePlatform must not need more alignment than the device's inline platform block"
);

Bool GraphicsDevice_initPlatform(GraphicsDevice *device, Error *e_rr) {

	//The device memory is zeroed when the device is created, so the block starts out all NULL. Nothing here can
	// fail: a gdi32 without the export records "unsupported" instead of failing the device.

	(void) e_rr;

	GraphicsDevicePlatform *platform = GraphicsDevice_platformBlock(device);

	//This device takes its own reference to gdi32, so the entry stays valid for as long as the device lives,
	// whatever else the process does with the module. Through void*, because casting GetProcAddress's FARPROC
	// straight to the entry's own signature is a cast between incompatible function types, which clang rejects.

	platform->gdi32 = LoadLibraryW(L"gdi32.dll");

	if(platform->gdi32)
		platform->queryStatistics = (GraphicsDevice_queryStatisticsFunc) (void*)
			GetProcAddress(platform->gdi32, "D3DKMTQueryStatistics");

	platform->process = GetCurrentProcess();

	return true;
}

void GraphicsDevice_freePlatform(GraphicsDevice *device) {

	GraphicsDevicePlatform *platform = GraphicsDevice_platformBlock(device);

	//The module reference this device took at setup goes back with it, so the entry stays valid for exactly as
	// long as the device lives.

	if(platform->gdi32)
		FreeLibrary(platform->gdi32);

	//The process handle is a pseudo handle with nothing to give back; zeroing the block leaves no stale state.
	platform->queryStatistics = NULL;
	platform->gdi32 = NULL;
	platform->process = NULL;
}

Bool GraphicsDevice_queryResidencyPlatform(const GraphicsDevice *device, GraphicsDeviceResidency *result) {

	const GraphicsDevicePlatform *platform = GraphicsDevice_platformBlockConst(device);

	if(!platform->queryStatistics)
		return false;

	D3DKMT_QUERYSTATISTICS stats = (D3DKMT_QUERYSTATISTICS) { 0 };
	stats.Type = D3DKMT_QUERYSTATISTICS_PROCESS_SEGMENT_GROUP;
	stats.AdapterLuid.LowPart = (DWORD) device->info.luid;
	stats.AdapterLuid.HighPart = (LONG) (device->info.luid >> 32);
	stats.hProcess = platform->process;
	stats.QueryProcessSegmentGroup = D3DKMT_MEMORY_SEGMENT_GROUP_LOCAL;

	if(platform->queryStatistics(&stats) < 0)
		return false;

	const D3DKMT_QUERYSTATISTICS_PROCESS_SEGMENT_GROUP_INFORMATION *info =
		&stats.QueryResult.ProcessSegmentGroupInformation;

	result->budget = info->Budget;
	result->usage = info->Usage;

	for(U32 i = 0; i < EGraphicsResidencyClass_Count; ++i) {
		result->demotedByClass[i] = info->Demoted[i];
		result->demoted += info->Demoted[i];
	}

	return true;
}
