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

//graphics/generic/device_residency.c

#include "types/base/platform_types.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/device.h"
#include "types/base/atomic.h"

//Windows reports a process's video memory per segment group to any api on its video memory manager, through the kernel's
// statistics (D3DKMTQueryStatistics, exported by gdi32.dll and looked up at run time, so nothing links against it).

#if _PLATFORM_TYPE == PLATFORM_WINDOWS

	#define UNICODE
	#define WIN32_LEAN_AND_MEAN
	#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
	#define NOMINMAX
	#include <Windows.h>
	#include <winternl.h>
	#include <d3dkmthk.h>

	typedef NTSTATUS (APIENTRY *GraphicsDevice_queryStatisticsFunc)(const D3DKMT_QUERYSTATISTICS *query);

	static_assert(
		EGraphicsResidencyClass_Count == D3DKMT_QUERYSTATISTICS_ALLOCATION_PRIORITY_CLASS_MAX,
		"GraphicsDeviceResidency::demotedByClass mirrors the kernel's residency priority classes"
	);

	//Looked up once: 0 not yet, 1 found, 2 missing

	static AtomicI64 GraphicsDevice_queryStatisticsState;
	static GraphicsDevice_queryStatisticsFunc GraphicsDevice_queryStatistics;

	static GraphicsDevice_queryStatisticsFunc GraphicsDevice_queryStatisticsGet(void) {

		const I64 state = AtomicI64_load(&GraphicsDevice_queryStatisticsState);

		if(state)
			return state == 1 ? GraphicsDevice_queryStatistics : NULL;

		const HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
		const HMODULE module = gdi ? gdi : LoadLibraryW(L"gdi32.dll");
		GraphicsDevice_queryStatisticsFunc func = NULL;

		if(module)
			func = (GraphicsDevice_queryStatisticsFunc) (void*) GetProcAddress(module, "D3DKMTQueryStatistics");

		//Two threads may both look it up; they find the same function, so either store is right

		GraphicsDevice_queryStatistics = func;
		AtomicI64_store(&GraphicsDevice_queryStatisticsState, func ? 1 : 2);
		return func;
	}

#endif

Bool GraphicsDeviceRef_getResidency(GraphicsDeviceRef *deviceRef, GraphicsDeviceResidency *result) {

	if(!result)
		return false;

	*result = (GraphicsDeviceResidency) { 0 };

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_GraphicsDevice)
		return false;

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if (
		device->info.type != EGraphicsDeviceType_Dedicated ||
		!(device->info.capabilities.flags.features & EGraphicsFeatures_LUID)
	)
		return false;

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		const GraphicsDevice_queryStatisticsFunc query = GraphicsDevice_queryStatisticsGet();

		if(!query)
			return false;

		D3DKMT_QUERYSTATISTICS stats = (D3DKMT_QUERYSTATISTICS) { 0 };
		stats.Type = D3DKMT_QUERYSTATISTICS_PROCESS_SEGMENT_GROUP;
		stats.AdapterLuid.LowPart = (DWORD) device->info.luid;
		stats.AdapterLuid.HighPart = (LONG) (device->info.luid >> 32);
		stats.hProcess = GetCurrentProcess();
		stats.QueryProcessSegmentGroup = D3DKMT_MEMORY_SEGMENT_GROUP_LOCAL;

		if(query(&stats) < 0)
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

	#else
		return false;
	#endif
}
