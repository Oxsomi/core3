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

//platforms/windows/wplatform.c

#include "types/container/list_impl.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "platforms/keyboard.h"
#include "types/container/string_unicode.h"
#include "types/container/list_basic_types.h"
#include "types/base/string_read_helper.h"
#include "types/container/file_base.h"
#include "types/base/string_read_helper.h"
#include "types/base/string_mut_helper.h"
#include "types/base/constants.h"
#include "types/base/guard_alloc.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

void *Platform_allocPages(U64 size) {
	return VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

void Platform_freePages(void *ptr, U64 size) {

	(void) size;

	if(ptr)
		VirtualFree(ptr, 0, MEM_RELEASE);
}

#include <stdlib.h>

#if _ARCH == ARCH_ARM64

	#include <string.h>

	static Bool Platform_cpuVendorHas(const CharString *s, const C8 *needle) {
		const CharString other = CharString_createRefCStrConst(needle);
		return CharString_containsStringSensitive(s, &other, 0, 0);
	}

	//Map a registry VendorIdentifier / brand string to a vendor (Windows-on-ARM has no cpuid).
	static ECPUVendor Platform_cpuVendorFromString(const C8 *str) {

		if(!str)
			return ECPUVendor_Unknown;

		const CharString s = CharString_createRefCStrConst(str);

		if(Platform_cpuVendorHas(&s, "Qualcomm") || Platform_cpuVendorHas(&s, "Snapdragon")) return ECPUVendor_Qualcomm;
		if(Platform_cpuVendorHas(&s, "NVIDIA")   || Platform_cpuVendorHas(&s, "Nvidia"))     return ECPUVendor_Nvidia;
		if(Platform_cpuVendorHas(&s, "Ampere"))                                              return ECPUVendor_Ampere;
		if(Platform_cpuVendorHas(&s, "Samsung"))                                             return ECPUVendor_Samsung;
		if(Platform_cpuVendorHas(&s, "Apple"))                                               return ECPUVendor_Apple;
		if(Platform_cpuVendorHas(&s, "ARM")      || Platform_cpuVendorHas(&s, "Arm"))        return ECPUVendor_Arm;

		return ECPUVendor_Unknown;
	}

#endif

U64 Platform_getThreads() {
	SYSTEM_INFO systemInfo;
	GetSystemInfo(&systemInfo);
	return systemInfo.dwNumberOfProcessors;
}

U64 Platform_getPhysicalRAM() {
	MEMORYSTATUSEX status = (MEMORYSTATUSEX) { 0 };
	status.dwLength = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys : 0;
}

U64 Platform_getAvailableRAM() {
	MEMORYSTATUSEX status = (MEMORYSTATUSEX) { 0 };
	status.dwLength = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? status.ullAvailPhys : 0;
}

U64 Platform_getAvailableCommit() {
	MEMORYSTATUSEX status = (MEMORYSTATUSEX) { 0 };
	status.dwLength = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? status.ullAvailPageFile : 0;
}

typedef DWORD (WINAPI *PowerGetEffectiveOverlaySchemeFunc)(GUID *scheme);

//The platform's ext bytes: loaded by Platform_initExt, freed by Platform_cleanupExt.

typedef struct WindowsPlatformExt {
	HMODULE powrprof;
	PowerGetEffectiveOverlaySchemeFunc getOverlayScheme;
} WindowsPlatformExt;

static_assert(sizeof(WindowsPlatformExt) <= sizeof(((Platform*) 0)->ext), "WindowsPlatformExt must fit Platform::ext");

static WindowsPlatformExt *Platform_ext() {
	return (WindowsPlatformExt*) Platform_instance->ext;
}

PlatformPowerState Platform_getPowerState() {

	PlatformPowerState state = { 0 };
	SYSTEM_POWER_STATUS status = { 0 };

	if(!GetSystemPowerStatus(&status))
		return state;

	if (status.ACLineStatus == 0) {
		state.source = EPowerSource_Battery;
	}

	if (status.ACLineStatus == 1) {
		state.source = EPowerSource_AC;
	}

	state.saver = status.SystemStatusFlag != 0;

	GUID scheme = { 0 };
	WindowsPlatformExt *ext = Platform_ext();

	if(!ext->getOverlayScheme || ext->getOverlayScheme(&scheme) != ERROR_SUCCESS)
		return state;

	state.scheme = EPowerScheme_Other;
	state.schemeData1 = scheme.Data1;
	state.schemeData2 = scheme.Data2;
	state.schemeData3 = scheme.Data3;

	for(U64 i = 0; i < 8; ++i)
		state.schemeData4[i] = scheme.Data4[i];

	//The GUIDs Windows gives the schemes its power options name

	static const struct {
		EPowerScheme scheme;
		U32 data1;
		U16 data2, data3;
		U8 data4[8];
	} known[] = {
		{ EPowerScheme_BestPowerEfficiency, 0x961cc777, 0x2547, 0x4f9d, { 0x81, 0x74, 0x7d, 0x86, 0x18, 0x1b, 0x8a, 0x7a } },
		{ EPowerScheme_Balanced,            0x00000000, 0x0000, 0x0000, { 0, 0, 0, 0, 0, 0, 0, 0 } },
		{ EPowerScheme_BestPerformance,     0xded574b5, 0x45a0, 0x4f42, { 0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38 } }
	};

	for(U64 i = 0; i < sizeof(known) / sizeof(known[0]); ++i) {

		Bool same = known[i].data1 == scheme.Data1 && known[i].data2 == scheme.Data2 && known[i].data3 == scheme.Data3;

		for(U64 b = 0; b < 8; ++b)
			same = same && known[i].data4[b] == scheme.Data4[b];

		if(same)
			state.scheme = known[i].scheme;
	}

	return state;
}

static Bool Platform_versionValue(const C8 *name, DWORD type, void *value, DWORD size) {
	const C8 *key = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
	return RegGetValueA(HKEY_LOCAL_MACHINE, key, name, type, NULL, value, &size) == ERROR_SUCCESS;
}

//The registry holds the version a manifest can't change, and the update revision Windows Update raises within a build.
//A registry that can't be read, as in a locked down sandbox, leaves the system's name alone, which names the record.

Bool Platform_getOSVersion(const Allocator *alloc, CharString *text, Error *e_rr) {

	DWORD major = 0, minor = 0, revision = 0;
	C8 build[32] = { 0 };

	if (
		!Platform_versionValue("CurrentMajorVersionNumber", RRF_RT_REG_DWORD, &major, sizeof(major)) ||
		!Platform_versionValue("CurrentMinorVersionNumber", RRF_RT_REG_DWORD, &minor, sizeof(minor)) ||
		!Platform_versionValue("CurrentBuildNumber", RRF_RT_REG_SZ, build, sizeof(build)) ||
		!Platform_versionValue("UBR", RRF_RT_REG_DWORD, &revision, sizeof(revision))
	)
		return CharString_appendFormat(alloc, text, e_rr, "Windows");

	return CharString_appendFormat(
		alloc, text, e_rr, "Windows %"PRIu32".%"PRIu32".%s.%"PRIu32, (U32) major, (U32) minor, build, (U32) revision
	);
}

//The wide call reads the process block itself, which SetEnvironmentVariableW writes; the CRT's getenv reads
// its own ANSI copy, where anything outside the active code page is already lost.
//Sizing and reading are two calls, so a variable that grew in between is simply sized again.

Bool Platform_getEnvExt(CharString name, const Allocator *alloc, CharString *result, Error *e_rr) {

	Bool s_uccess = true;
	ListU16 nameW = (ListU16) { 0 };
	ListU16 valueW = (ListU16) { 0 };

	gotoIfError3(clean, CharString_toUTF16(name, alloc, &nameW, e_rr));

	for(U32 attempt = 0; attempt < 8; ++attempt) {

		const DWORD capacity = (DWORD) valueW.length;

		SetLastError(ERROR_SUCCESS);

		const DWORD len = GetEnvironmentVariableW(
			(const wchar_t*) nameW.ptr, capacity ? (wchar_t*) valueW.ptrNonConst : NULL, capacity
		);

		//Zero with no error is an empty variable, which Platform_getEnv reads as unset anyway.

		if(!len) {

			const DWORD err = GetLastError();

			if(err != ERROR_SUCCESS && err != ERROR_ENVVAR_NOT_FOUND)
				retError(clean, Error_platformError(0, err, "Platform_getEnvExt() GetEnvironmentVariableW failed"));

			goto clean;
		}

		//Within capacity, len is the character count without the terminator; otherwise it is the size required.

		if(len < capacity) {
			gotoIfError3(clean, CharString_createFromUTF16(valueW.ptr, len, alloc, result, e_rr));
			goto clean;
		}

		gotoIfError3(clean, ListU16_resize(&valueW, len, alloc, e_rr));
	}

	retError(clean, Error_loopLimit(0, 8, "Platform_getEnvExt() variable kept growing while being read"));

clean:
	ListU16_free(&nameW, alloc);
	ListU16_free(&valueW, alloc);
	return s_uccess;
}

//A hybrid CPU's cores by class, the fastest being performance; a CPU with one class leaves both empty

static Bool Platform_detectCoreClasses(PlatformCPUInfo *out, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	Buffer buf = Buffer_createNull();
	ULONG len = 0;

	GetSystemCpuSetInformation(NULL, 0, &len, GetCurrentProcess(), 0);

	if(!len)
		goto clean;

	gotoIfError3(clean, Buffer_createUninitializedBytes(len, alloc, &buf, e_rr));

	if(!GetSystemCpuSetInformation((PSYSTEM_CPU_SET_INFORMATION) buf.ptrNonConst, len, &len, GetCurrentProcess(), 0))
		retError(clean, Error_platformError(0, GetLastError(), "Platform_detectCoreClasses() couldn't list the CPU sets"));

	BYTE lowest = U8_MAX, highest = 0;

	for(const U8 *at = buf.ptr; at < buf.ptr + len; at += ((const SYSTEM_CPU_SET_INFORMATION*) at)->Size) {

		const SYSTEM_CPU_SET_INFORMATION *info = (const SYSTEM_CPU_SET_INFORMATION*) at;

		if(info->Type != CpuSetInformation)
			continue;

		lowest = info->CpuSet.EfficiencyClass < lowest ? info->CpuSet.EfficiencyClass : lowest;
		highest = info->CpuSet.EfficiencyClass > highest ? info->CpuSet.EfficiencyClass : highest;
	}

	if(lowest >= highest)
		goto clean;

	for(const U8 *at = buf.ptr; at < buf.ptr + len; at += ((const SYSTEM_CPU_SET_INFORMATION*) at)->Size) {

		const SYSTEM_CPU_SET_INFORMATION *info = (const SYSTEM_CPU_SET_INFORMATION*) at;

		if(info->Type != CpuSetInformation)
			continue;

		PlatformCPUClass *c = info->CpuSet.EfficiencyClass == highest ? &out->performance : &out->efficiency;
		gotoIfError3(clean, ListU32_pushBack(&c->cpus, (U32) info->CpuSet.Id, alloc, e_rr));
		++c->logicalCores;

		//SMT siblings share a core index within their group; the first of them counts the core

		Bool sibling = false;

		for(const U8 *prev = buf.ptr; prev < at && !sibling; prev += ((const SYSTEM_CPU_SET_INFORMATION*) prev)->Size) {
			const SYSTEM_CPU_SET_INFORMATION *p = (const SYSTEM_CPU_SET_INFORMATION*) prev;
			sibling =
				p->Type == CpuSetInformation &&
				p->CpuSet.Group == info->CpuSet.Group && p->CpuSet.CoreIndex == info->CpuSet.CoreIndex;
		}

		c->physicalCores += !sibling;
	}

clean:
	Buffer_free(&buf, alloc);
	return s_uccess;
}

Bool Platform_detectCPUInfo(PlatformCPUInfo *out, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	if(!out)
		retError(clean, Error_nullPointer(0, "Platform_detectCPUInfo()::out is required"));

	*out = (PlatformCPUInfo) { 0 };
	out->logicalCores = (U32) Platform_getThreads();

	//Vendor + brand string via cpuid (x86 only; compare the vendor registers as raw U32s to avoid <string.h>)

	#if _ARCH == ARCH_X86_64

		U32 reg[4] = { 0 };
		Platform_getCPUId(0, reg);

		if(reg[1] == 0x756E6547 && reg[3] == 0x49656E69 && reg[2] == 0x6C65746E)        //"GenuineIntel"
			out->vendor = ECPUVendor_Intel;
		else if(reg[1] == 0x68747541 && reg[3] == 0x69746E65 && reg[2] == 0x444D4163)   //"AuthenticAMD"
			out->vendor = ECPUVendor_AMD;

		U32 brand[12] = { 0 };
		Platform_getCPUId((int) 0x80000002, &brand[0]);
		Platform_getCPUId((int) 0x80000003, &brand[4]);
		Platform_getCPUId((int) 0x80000004, &brand[8]);

		for(U64 i = 0; i < sizeof(brand) && i < sizeof(out->brand) - 1; ++i)
			out->brand[i] = ((const C8*) brand)[i];

	#else

		//Windows-on-ARM has no cpuid; the brand + vendor live in the registry instead.

		HKEY key;

		if(RegOpenKeyExA(
			HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key
		) == ERROR_SUCCESS) {

			DWORD size = (DWORD) sizeof(out->brand);

			//A name that doesn't fit leaves brand undefined, so it reads as unknown instead
			if(RegQueryValueExA(key, "ProcessorNameString", NULL, NULL, (LPBYTE) out->brand, &size) != ERROR_SUCCESS)
				out->brand[0] = 0;

			out->brand[sizeof(out->brand) - 1] = 0;

			C8 vendorId[64] = { 0 };
			size = (DWORD) sizeof(vendorId) - 1;

			if(RegQueryValueExA(key, "VendorIdentifier", NULL, NULL, (LPBYTE) vendorId, &size) == ERROR_SUCCESS)
				out->vendor = Platform_cpuVendorFromString(vendorId);

			//VendorIdentifier is often generic ("ARM Limited"), so fall back to the marketing brand string
			if(out->vendor == ECPUVendor_Unknown || out->vendor == ECPUVendor_Arm)
				out->vendor = Platform_cpuVendorFromString(out->brand);

			RegCloseKey(key);
		}

		if(out->vendor == ECPUVendor_Unknown)
			out->vendor = ECPUVendor_Arm;

	#endif

	//Topology (physical cores, cache sizes, NUMA nodes) via GetLogicalProcessorInformationEx

	DWORD len = 0;
	GetLogicalProcessorInformationEx(RelationAll, NULL, &len);

	if(len) {

		U8 *buffer = (U8*) malloc(len);

		if(buffer && GetLogicalProcessorInformationEx(RelationAll, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX) buffer, &len)) {

			for(U8 *ptr = buffer; ptr < buffer + len; ) {

				const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *info = (const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*) ptr;

				switch(info->Relationship) {

					case RelationProcessorCore:
						++out->physicalCores;
						break;

					case RelationCache: {
						const CACHE_RELATIONSHIP *c = &info->Cache;

						if(c->Level == 1 && (c->Type == CacheData || c->Type == CacheUnified))
							out->l1DataCacheBytes = c->CacheSize;
						else if(c->Level == 2)
							out->l2CacheBytes = c->CacheSize;
						else if(c->Level == 3)
							out->l3CacheBytes = c->CacheSize;
						break;
					}

					case RelationNumaNode:
						++out->numaNodes;
						break;

					default:
						break;
				}

				ptr += info->Size;
			}
		}

		free(buffer);
	}

	if(!out->numaNodes)
		out->numaNodes = 1;

	gotoIfError3(clean, Platform_detectCoreClasses(out, alloc, e_rr));

clean:
	return s_uccess;
}

//No on screen keyboard here, so there's nothing a hardware one would have to be weighed against.

Bool Platform_hasPhysicalKeyboard() { return true; }

Bool Platform_setKeyboardVisibleForced(Bool isVisible, Bool force) {
	(void) isVisible;
	(void) force;
	return true;
}

void *Platform_allocate(void *allocator, U64 length) {

	(void) allocator;

	if(GuardAlloc_enabled())
		return GuardAlloc_alloc(length);

	return malloc(length);
}

void Platform_free(void *allocator, void *ptr, U64 length) {

	(void) allocator;

	if(GuardAlloc_enabled())
		GuardAlloc_free(ptr, length);

	else free(ptr);
}

void Platform_cleanupExt() {

	WindowsPlatformExt *ext = Platform_ext();

	if(ext->powrprof)
		FreeLibrary(ext->powrprof);

	*ext = (WindowsPlatformExt) { 0 };
}

typedef struct EnumerateFiles {
	ListVirtualSection *sections;
	Bool b;
} EnumerateFiles;

//Signature matches ENUMRESNAMEPROCW exactly rather than taking the EnumerateFiles* directly.
//Calling a function through a pointer of a different type is undefined however well it works in
//practice, and newer clang rejects the cast outright under -Wcast-function-type-mismatch.

BOOL enumerateFiles(HMODULE mod, LPCWSTR unused, LPWSTR name, LONG_PTR param) {

	(void) mod; (void) unused;

	EnumerateFiles *sections = (EnumerateFiles*) param;

	CharString str = CharString_createNull();
	Bool s_uccess = true;
	gotoIfError3(clean, CharString_createFromUTF16((const U16*) name, MAX_OXC_PATH, Platform_instance->alloc, &str, NULL));

	if(CharString_countAllSensitive(&str, '/', 0) != 1) {
		Log_warnLnx("Executable contained unrecognized RCDATA. Ignoring it...");
		CharString_free(&str, Platform_instance->alloc);
	}

	else {
		const VirtualSection section = (VirtualSection) { .path = str };
		gotoIfError3(clean, ListVirtualSection_pushBack(sections->sections, section, Platform_instance->alloc, NULL));
	}

clean:

	if(!s_uccess) {
		sections->b = true;            //Signal that we failed
		CharString_free(&str, Platform_instance->alloc);
	}

	return s_uccess;
}

void *Platform_getDataImpl(void *ptr) {
	(void) ptr;
	return GetModuleHandleW(NULL);
}

Bool Platform_initExt(Error *e_rr) {

	Bool s_uccess = true;

	//Init app dir

	wchar_t buff[MAX_OXC_PATH + 1];
	U32 chars = GetModuleFileNameW(NULL, buff, MAX_OXC_PATH);

	if(!chars || chars > MAX_OXC_PATH)
		retError(clean, Error_platformError(0, GetLastError(), "Platform_initExt() GetModuleFileName failed"));

	buff[chars] = 0;

	U64 lastSlash = U64_MAX;

	for (U64 i = 0; i < chars; ++i) {

		Bool slash = buff[i] == '\\';

		if (slash)
			buff[i] = '/';

		else if (buff[i] == '/')
			slash = true;

		if (slash)
			lastSlash = i;
	}

	if(lastSlash == U64_MAX)
		retError(clean, Error_invalidState(0, "Platform_initExt() couldn't find exe name"));

	buff[lastSlash + 1] = '\0';
	gotoIfError3(clean, CharString_createFromUTF16(
		(const U16*) buff, lastSlash + 1, Platform_instance->alloc, &Platform_instance->appDirectory, e_rr
	));

	SetDllDirectoryW(buff);

	//Init working dir

	chars = GetCurrentDirectoryW(MAX_OXC_PATH + 1, buff);

	if(!chars || chars > MAX_OXC_PATH)
		retError(clean, Error_platformError(0, GetLastError(), "Platform_initExt() GetCurrentDirectory failed"));

	buff[chars] = 0;

	gotoIfError3(clean, CharString_createFromUTF16(
		(const U16*) buff, chars, Platform_instance->alloc, &Platform_instance->workDirectory, e_rr
	));

	CharString_replaceAllSensitive(&Platform_instance->workDirectory, '\\', '/', 0, 0);
	gotoIfError3(clean, CharString_append(&Platform_instance->workDirectory, '/', Platform_instance->alloc, e_rr));

	//Make default path

	Platform_instance->defaultDir = CharString_createRefStrConst(
		Platform_instance->useWorkingDir ? Platform_instance->workDirectory : Platform_instance->appDirectory
	);

	//Init virtual files

	EnumerateFiles files = (EnumerateFiles) { .sections = &Platform_instance->virtualSections };

	if (!EnumResourceNamesW(NULL, RT_RCDATA, enumerateFiles, (LONG_PTR)&files)) {

		//Enum resource names also fails if we don't have any resources.
		//To counter this, enumerateFiles sets b if the reason it returned false was because of the function.

		if(files.b)
			retError(clean, Error_invalidState(1, "Platform_initExt() EnumResourceNames failed"));
	}

	//Optional: a machine without it just has no power mode

	WindowsPlatformExt *ext = Platform_ext();
	ext->powrprof = LoadLibraryExW(L"powrprof.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);

	if(ext->powrprof)
		ext->getOverlayScheme = (PowerGetEffectiveOverlaySchemeFunc) (void*) GetProcAddress(
			ext->powrprof, "PowerGetEffectiveOverlayScheme"
		);

clean:
	return s_uccess;
}

Bool Keyboard_remap(const Keyboard *keyboard, EKey key, const Allocator *alloc, CharString *result, Error *e_rr) {

	(void) keyboard;

	Bool s_uccess = true;
	U32 vkey = 0, scanCode = 0;
	const C8 *raw = NULL;

	if(!result)
		retError(clean, Error_nullPointer(3, "Keyboard_remap()::result is required"));

	if(result->ptr)
		retError(clean, Error_invalidParameter(3, 0, "Keyboard_remap()::result is non empty, indicating memleak"));

	switch(key) {

		case EKey_PrintScreen:     raw = "Print screen";            break;        //TODO: Weird behavior
		case EKey_ScrollLock:      vkey = VK_SCROLL;                                                      break;
		case EKey_NumLock:         vkey = VK_NUMLOCK;                                                     break;
		case EKey_Pause:           raw = "Break";                    break;        //TODO: Weird behavior
		case EKey_Insert:          vkey = VK_INSERT;                                                      break;
		case EKey_Home:            vkey = VK_HOME;                                                        break;
		case EKey_PageUp:          vkey = VK_PRIOR;                                                       break;
		case EKey_PageDown:        vkey = VK_NEXT;                                                        break;
		case EKey_Delete:          vkey = VK_DELETE;                                                      break;
		case EKey_End:             vkey = VK_END;                                                         break;

		case EKey_Up:              vkey = VK_UP;                      break;
		case EKey_Left:            vkey = VK_LEFT;                    break;
		case EKey_Down:            vkey = VK_DOWN;                    break;
		case EKey_Right:           vkey = VK_RIGHT;                   break;

		case EKey_Back:            vkey = VK_BROWSER_BACK;            break;
		case EKey_Forward:         vkey = VK_BROWSER_FORWARD;         break;
		case EKey_Sleep:           vkey = VK_SLEEP;                   break;
		case EKey_Refresh:         vkey = VK_BROWSER_REFRESH;         break;
		case EKey_Search:          vkey = VK_BROWSER_SEARCH;          break;
		case EKey_Mute:            vkey = VK_VOLUME_MUTE;             break;
		case EKey_VolumeDown:      vkey = VK_VOLUME_DOWN;             break;
		case EKey_VolumeUp:        vkey = VK_VOLUME_UP;               break;
		case EKey_Skip:            vkey = VK_MEDIA_NEXT_TRACK;        break;
		case EKey_Previous:        vkey = VK_MEDIA_PREV_TRACK;        break;
		case EKey_Clear:           vkey = VK_CLEAR;                   break;
		case EKey_Enter:           vkey = VK_RETURN;                  break;
		case EKey_Help:            vkey = VK_HELP;                    break;

		case EKey_NumpadMul:    vkey = VK_MULTIPLY;                break;
		case EKey_NumpadAdd:    vkey = VK_ADD;                     break;
		case EKey_NumpadDot:    vkey = VK_DECIMAL;                 break;
		case EKey_NumpadDiv:    vkey = VK_DIVIDE;                  break;
		case EKey_NumpadSub:    vkey = VK_SUBTRACT;                break;

		case EKey_Numpad0:        vkey = VK_NUMPAD0;                break;
		case EKey_Numpad1:        vkey = VK_NUMPAD1;                break;
		case EKey_Numpad2:        vkey = VK_NUMPAD2;                break;
		case EKey_Numpad3:        vkey = VK_NUMPAD3;                break;
		case EKey_Numpad4:        vkey = VK_NUMPAD4;                break;
		case EKey_Numpad5:        vkey = VK_NUMPAD5;                break;
		case EKey_Numpad6:        vkey = VK_NUMPAD6;                break;
		case EKey_Numpad7:        vkey = VK_NUMPAD7;                break;
		case EKey_Numpad8:        vkey = VK_NUMPAD8;                break;
		case EKey_Numpad9:        vkey = VK_NUMPAD9;                break;

		//Row 0

		case EKey_Escape:        scanCode = 0x01;                break;

		case EKey_F1:             scanCode = 0x3B;                break;
		case EKey_F2:             scanCode = 0x3C;                break;
		case EKey_F3:             scanCode = 0x3D;                break;
		case EKey_F4:             scanCode = 0x3E;                break;
		case EKey_F5:             scanCode = 0x3F;                break;
		case EKey_F6:             scanCode = 0x40;                break;
		case EKey_F7:             scanCode = 0x41;                break;
		case EKey_F8:             scanCode = 0x42;                break;
		case EKey_F9:             scanCode = 0x43;                break;
		case EKey_F10:            scanCode = 0x44;                break;
		case EKey_F11:            scanCode = 0x57;                break;
		case EKey_F12:            scanCode = 0x58;                break;

		//Row 1

		case EKey_Backtick:        scanCode = 0x29;                break;
		case EKey_1:               scanCode = 0x02;                break;
		case EKey_2:               scanCode = 0x03;                break;
		case EKey_3:               scanCode = 0x04;                break;
		case EKey_4:               scanCode = 0x05;                break;
		case EKey_5:               scanCode = 0x06;                break;
		case EKey_6:               scanCode = 0x07;                break;
		case EKey_7:               scanCode = 0x08;                break;
		case EKey_8:               scanCode = 0x09;                break;
		case EKey_9:               scanCode = 0x0A;                break;

		case EKey_0:             scanCode = 0xB;                    break;
		case EKey_Minus:         scanCode = 0xC;                    break;
		case EKey_Equals:        scanCode = 0xD;                    break;
		case EKey_Backspace:     scanCode = 0xE;                    break;

		//Row 2

		case EKey_Tab:             scanCode = 0x0F;                break;
		case EKey_Q:               scanCode = 0x10;                break;
		case EKey_W:               scanCode = 0x11;                break;
		case EKey_E:               scanCode = 0x12;                break;
		case EKey_R:               scanCode = 0x13;                break;
		case EKey_T:               scanCode = 0x14;                break;
		case EKey_Y:               scanCode = 0x15;                break;
		case EKey_U:               scanCode = 0x16;                break;
		case EKey_I:               scanCode = 0x17;                break;
		case EKey_O:               scanCode = 0x18;                break;
		case EKey_P:               scanCode = 0x19;                break;
		case EKey_LBracket:        scanCode = 0x1A;                break;
		case EKey_RBracket:        scanCode = 0x1B;                break;

		//Row 3

		case EKey_Caps:            scanCode = 0x3A;                break;
		case EKey_A:               scanCode = 0x1E;                break;
		case EKey_S:               scanCode = 0x1F;                break;
		case EKey_D:               scanCode = 0x20;                break;
		case EKey_F:               scanCode = 0x21;                break;
		case EKey_G:               scanCode = 0x22;                break;
		case EKey_H:               scanCode = 0x23;                break;
		case EKey_J:               scanCode = 0x24;                break;
		case EKey_K:               scanCode = 0x25;                break;
		case EKey_L:               scanCode = 0x26;                break;
		case EKey_Semicolon:       scanCode = 0x27;                break;
		case EKey_Quote:           scanCode = 0x28;                break;
		case EKey_Backslash:       scanCode = 0x2B;                break;

		//Row 4

		case EKey_LShift:         scanCode = 0x2A;                break;
		case EKey_Bar:            scanCode = 0x56;                break;
		case EKey_Z:              scanCode = 0x2C;                break;
		case EKey_X:              scanCode = 0x2D;                break;
		case EKey_C:              scanCode = 0x2E;                break;
		case EKey_V:              scanCode = 0x2F;                break;
		case EKey_B:              scanCode = 0x30;                break;
		case EKey_N:              scanCode = 0x31;                break;
		case EKey_M:              scanCode = 0x32;                break;
		case EKey_Comma:          scanCode = 0x33;                break;
		case EKey_Period:         scanCode = 0x34;                break;
		case EKey_Slash:          scanCode = 0x35;                break;
		case EKey_RShift:         scanCode = 0x36;                break;

		//Row 5

		case EKey_LCtrl:           scanCode = 0x1D;                  break;
		case EKey_LMenu:           scanCode = 0xE05B;                break;
		case EKey_LAlt:            scanCode = 0x38;                  break;
		case EKey_Space:           scanCode = 0x39;                  break;
		case EKey_RAlt:            scanCode = 0xE038;                break;
		case EKey_RMenu:           scanCode = 0xE05C;                break;
		case EKey_Options:         scanCode = 0xE05D;                break;
		case EKey_RCtrl:           scanCode = 0xE01D;                break;

		//Unknown key

		default:                break;
	}

	if(raw) {
		*result = CharString_createRefCStrConst(raw);
		goto clean;
	}

	if(!scanCode && vkey)
		scanCode = MapVirtualKeyExW(vkey, MAPVK_VK_TO_VSC_EX, 0);

	//Special keys that need some hackery with the scan codes
	//https://www.setnode.com/blog/mapvirtualkey-getkeynametext-and-a-story-of-how-to/
	switch (vkey) {

		case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
		case VK_PRIOR: case VK_NEXT:
		case VK_END: case VK_HOME:
		case VK_INSERT: case VK_DELETE:
		case VK_DIVIDE:
		case VK_NUMLOCK:
			scanCode |= 0x100;
			break;

		default:
			break;
	}

	if(!scanCode)
		retError(clean, Error_notFound(0, 0, "Keyboard_remap() scancode not found"));

	wchar_t name[32];
	I32 res = GetKeyNameTextW(scanCode << 16, name, sizeof(name));

	if(res > 0) {
		gotoIfError3(clean, CharString_createFromUTF16((const U16*) name, res, alloc, result, e_rr));
		goto clean;
	}

	retError(clean, Error_notFound(0, 0, "Keyboard_remap() key not found"));

clean:
	return s_uccess;
}
