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

//platforms/platform.h

#pragma once
#include "formats/oiCA/ca_file.h"
#include "types/container/string.h"
#include "types/container/list_basic_types.h"
#include "types/container/ref_ptr.h"
#include "types/base/platform_types.h"
#include "types/base/string_base.h"
#include "types/base/lock.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Thread Thread;
typedef struct CAFile CAFile;

typedef struct VirtualSection {

	CharString path;

	const void *dataExt;       //Information about how to load the virtual file

	U64 loadedAndId;           //(loaded << 63) | id (0 indicates not loaded)

	U64 lenExt;                //Dependent on platform if it contains the length of the section

} VirtualSection;

TList(VirtualSection);

typedef enum ECPUVendor {
	ECPUVendor_Unknown,
	ECPUVendor_Intel,
	ECPUVendor_AMD,
	ECPUVendor_Apple,
	ECPUVendor_Arm,
	ECPUVendor_Qualcomm,
	ECPUVendor_Nvidia,
	ECPUVendor_Ampere,          //Ampere Computing (ARM64 server CPUs: Altra/AmpereOne)
	ECPUVendor_Samsung,
	ECPUVendor_Count
} ECPUVendor;

//One class of a hybrid CPU's cores. cpus are its logical CPUs as Thread_setAffinity takes them (CPU set ids on
// Windows, cpu indices on Linux and Android), empty where a thread can't pick its cores (Apple, the web).

typedef struct PlatformCPUClass {
	ListU32 cpus;
	U32 physicalCores;
	U32 logicalCores;
} PlatformCPUClass;

//Richer CPU topology, gathered once at Platform_create (see Platform_detectCPUInfo).
//Fields that couldn't be determined on the current OS/arch are left 0.
//Cache sizes are in bytes. Both classes are empty when the CPU isn't hybrid or the split is unknown; a CPU with more
// than two classes counts its fastest as performance and the rest as efficiency.

typedef struct PlatformCPUInfo {

	ECPUVendor vendor;
	U32 numaNodes;                      //NUMA node count (0/1 if not applicable)

	U32 logicalCores;                   //Hardware threads (== Platform_getThreads)
	U32 physicalCores;                  //Physical cores (0 if unknown)

	PlatformCPUClass performance;
	PlatformCPUClass efficiency;

	U64 l1DataCacheBytes;               //Per physical core L1 data cache
	U64 l2CacheBytes;                   //Per physical core / per cluster L2 cache
	U64 l3CacheBytes;                   //Total shared L3 cache

	C8 brand[64];                       //CPU brand string (null-terminated; empty if unknown)

} PlatformCPUInfo;

//The RefPtrTypes a file call uses when it's given NULL for one (see file.h).
//Platform_create makes them from the platform's allocator, and they stay until Platform_cleanup.

typedef struct PlatformTypes {
	RefPtrType memoryStream, encryptionStream, fileHandle, fileStream;
} PlatformTypes;

typedef struct Platform {

	EPlatform platformType;
	ECPUFeatures cpuFeatures;            //Detected once at Platform_create (see Platform_detectCPUFeatures)

	Bool useWorkingDir;        //TODO: Find a better solution for this for dlls
	U8 pad1[7];

	PlatformCPUInfo cpuInfo;             //Detected once at Platform_create (see Platform_detectCPUInfo)

	ListCharString args;
	CharString defaultDir;              //Either workDir or appDir based on 'useWorkingDir'
	CharString workDirectory;           //Contains a trailing slash to make file stuff easier
	CharString appDirectory;            //Installation location if useWorkingDir, otherwise same as workDirectory

	const Allocator *alloc;

	ListVirtualSection virtualSections;
	ListCAFile archives;

	void *data;

	void *data1;                        //If present can contain the executable file
	U64 size1;

	PlatformTypes types;                //What a file call given a NULL type uses

	//Backend state the public fields don't show. Each platform defines its struct in its own source and checks it fits here.
	alignas(8) U8 ext[40];

	SpinLock virtualSectionsLock;

	U64 hashSeed;                       //HashIndex seed, adopted by modules that link their own types/container

} Platform;

extern Platform *Platform_instance;     //DLLs that call this need to also call Platform_create or get the same pointer passed.

//UseWorkingDir resolves files under the working directory instead of the application directory.
//PrepareAES runs AES-GCM's known answer test here instead of at the first AES use (see Buffer_aesEnabled).
//A failure there disables AES with a warning; the platform is still created.

typedef enum EPlatformCreateFlags {
	EPlatformCreateFlags_None            = 0,
	EPlatformCreateFlags_UseWorkingDir   = 1 << 0,
	EPlatformCreateFlags_PrepareAES      = 1 << 1,
	EPlatformCreateFlags_Count           = 2,
	EPlatformCreateFlags_Invalid         = 0xFFFFFFFF << EPlatformCreateFlags_Count
} EPlatformCreateFlags;

//Refused without touching an existing platform when flags has a bit outside EPlatformCreateFlags.
Bool Platform_create(int cmdArgc, const C8 *cmdArgs[], void *data, void *allocator, EPlatformCreateFlags flags, Error *e_rr);

//True once an interrupt (Ctrl+C, SIGINT) or SIGTERM arrived. The first only sets this, so the application stops at a
// point of its choosing: WindowManager_wait returns at its next step. A second ends the process at once.
Bool Platform_interruptRequested();

//While deferred, the first SIGINT or SIGTERM only raises the flag above (a loop that checks it then unwinds); otherwise
// an interrupt ends the process as before. WindowManager_wait defers for as long as it runs.
//Calls nest and must come in pairs: true adds a deferral, false removes one (never going below none), and interrupts
// stay deferred while any caller holds one, so two waiting loops on two threads don't undo each other.

void Platform_deferInterrupts(Bool defer);

impl void Platform_cleanupExt();
impl Bool Platform_initExt(Error *e_rr);

impl Bool Platform_checkCPUSupport();   //SIMD dependent: SSE, None, NEON
impl U64 Platform_getThreads();
impl U64 Platform_getPhysicalRAM();     //Total installed physical memory in bytes (0 if unknown)
impl U64 Platform_getAvailableRAM();    //Currently free/available physical memory in bytes (0 if unknown)

//What the process can still commit in bytes, where the system enforces a commit limit (Windows: GlobalMemoryStatusEx).
//0 where there is no such limit or it is unknown, as on the unix platforms.

impl U64 Platform_getAvailableCommit();

//How the OS says the machine is powered. Unknown where it says nothing, as on the web and on macOS.
typedef enum EPowerSource {
	EPowerSource_Unknown,
	EPowerSource_Battery,
	EPowerSource_AC
} EPowerSource;

//Windows' power schemes that its power options name. EPowerScheme_Other is any other scheme, identified by the GUID
//fields of the state; EPowerScheme_None is for a platform with no schemes.
typedef enum EPowerScheme {
	EPowerScheme_None,
	EPowerScheme_BestPowerEfficiency,
	EPowerScheme_Balanced,
	EPowerScheme_BestPerformance,
	EPowerScheme_Other
} EPowerScheme;

typedef struct PlatformPowerState {
	EPowerSource source;
	EPowerScheme scheme;
	Bool saver;                 //Energy saver is on, Windows only
	U32 schemeData1;            //The GUID of an EPowerScheme_Other scheme, laid out as its GUID struct
	U16 schemeData2, schemeData3;
	U8 schemeData4[8];
} PlatformPowerState;

impl PlatformPowerState Platform_getPowerState();

//Appends the OS and its version, starting with the system's name: "Windows <major>.<minor>.<build>.<update revision>" on
// Windows, uname's system, release and machine elsewhere. Windows gives its name alone where it can't read its version, and
// appends nothing elsewhere when the OS doesn't say.
impl Bool Platform_getOSVersion(const Allocator *alloc, CharString *text, Error *e_rr);

impl Bool Platform_detectCPUInfo(PlatformCPUInfo *out, const Allocator *alloc, Error *e_rr);   //Called once at Platform_create

//Reads an environment variable as UTF-8 on every platform; Windows converts from its UTF-16 block.
//An unset variable is not an error: *result is left null and the call succeeds.
//An empty one reads as unset too, because Windows cannot hold one ("set X=" removes the variable), and a
// script has to mean the same thing everywhere.
//The name must be non-empty and hold no '='.
//POSIX leaves a read racing a setenv on another thread undefined; OxC3 never writes the environment.
Bool Platform_getEnv(CharString name, const Allocator *alloc, CharString *result, Error *e_rr);

//The backend of Platform_getEnv, handed a validated, null terminated name. Empty or unset, it returns null.
impl Bool Platform_getEnvExt(CharString name, const Allocator *alloc, CharString *result, Error *e_rr);

//Typed readers over Platform_getEnv.
//Each leaves *result untouched when the variable is unset, so the caller stores its default first.
//A variable that is set but does not parse is an error rather than the default: a typo must not pass for
// the value it failed to set.
//  Bool  0, 1, true, false, case insensitive
//  U64   decimal, or hex behind 0x (a leading 0 is NOT octal)
//  I64   decimal with an optional minus
//  F64   decimal with an optional minus, fraction and exponent

//The grammar the typed readers apply, for a caller parsing part of a variable itself, such as one entry of a list.
//False when the value doesn't parse; *result is then untouched.

Bool Platform_parseEnvBool(CharString value, Bool *result);
Bool Platform_parseEnvU64(CharString value, U64 *result);
Bool Platform_parseEnvI64(CharString value, I64 *result);
Bool Platform_parseEnvF64(CharString value, F64 *result);

Bool Platform_hasEnv(CharString name, const Allocator *alloc, Bool *result, Error *e_rr);
Bool Platform_getEnvBool(CharString name, const Allocator *alloc, Bool *result, Error *e_rr);
Bool Platform_getEnvU64(CharString name, const Allocator *alloc, U64 *result, Error *e_rr);
Bool Platform_getEnvI64(CharString name, const Allocator *alloc, I64 *result, Error *e_rr);
Bool Platform_getEnvF64(CharString name, const Allocator *alloc, F64 *result, Error *e_rr);

//Whether the user has a hardware keyboard they can type on right now.
//True on platforms that have no on screen keyboard at all, since then there's nothing to weigh it against.
//Query it per use rather than caching: a bluetooth keyboard can appear or disappear mid session.
impl Bool Platform_hasPhysicalKeyboard();

//If the device has an on screen keyboard (e.g. Android) you need to call this before handling text input.
//Also make sure to hide it later with isVisible=false to avoid having a keyboard taking up half of your screen.
//Showing is skipped when a physical keyboard is usable, which is what you want by default: covering half the
// screen with a second keyboard is worse than not offering one.
//force overrides that for the cases where the on screen keyboard is the point rather than a fallback.
//Hiding always goes through, so a hide can never be left stranded by a keyboard being plugged in meanwhile.
impl Bool Platform_setKeyboardVisibleForced(Bool isVisible, Bool force);

static inline Bool Platform_setKeyboardVisible(Bool isVisible) {
	return Platform_setKeyboardVisibleForced(isVisible, false);
}

void Platform_cleanup();                //Call on exit

//Whole pages from the OS, page aligned and outside the allocator: for memory a driver imports or maps (a graphics
// device's breadcrumbs) rather than memory the app works in. NULL on failure; free with the size that was asked.

void *Platform_allocPages(U64 size);
void Platform_freePages(void *ptr, U64 size);

impl void *Platform_getDataImpl(void *ptr);

#if _PLATFORM_TYPE == PLATFORM_ANDROID
	typedef struct android_app android_app;
	#define Platform_defineEntrypoint() void android_main(android_app *state)
	#define Platform_getData() (state)
	#define Platform_argc (0)
	#define Platform_argv (NULL)

	//android_main returns nothing, so the exit code is normally dropped.
	//A test bundled into the android test APK (see OXC3_TEST_ENTRY in types/test/test.h) isn't the entry point though;
	// it hands its result back to the runner, which is what reports pass/fail.

	#ifdef _OXC3_TEST_BUNDLED
		#define Platform_return(...) return __VA_ARGS__
	#else
		#define Platform_return(x) return
	#endif
#elif _PLATFORM_TYPE == PLATFORM_WEB && defined(_OXC3_TEST_BUNDLED)

	//A bundled web suite is entered through OXC3_TEST_ENTRY's (void *state) signature, not through main, so
	// argc/argv are genuinely not in scope and state is the parameter - the same situation android's bundle
	// is in, which is why these three agree with the branch above.
	//Platform_defineEntrypoint is deliberately NOT defined: unlike android there is no single platform entry
	// to generate, because test/web/wtest_main.c owns main() and calls the suites itself. Leaving it
	// undefined turns any attempt to use it here into a compile error rather than a wrong entry point.

	#define Platform_getData() (state)
	#define Platform_argc (0)
	#define Platform_argv (NULL)
	#define Platform_return(...) return __VA_ARGS__
#else
	#define Platform_defineEntrypoint() int main(int argc, const char *argv[])
	#define Platform_getData() Platform_getDataImpl(NULL)
	#define Platform_argc argc
	#define Platform_argv argv
	#define Platform_return(...) return __VA_ARGS__
#endif

//Call this on allocate to make sure the platform's allocator tracks allocations

Bool Platform_onAllocate(void *ptr, U64 length, Error *e_rr);
Bool Platform_onFree(void *ptr, U64 length);

//Default allocator

impl void *Platform_allocate(void *allocator, U64 length);
impl void Platform_free(void *allocator, void *ptr, U64 length);

//Debugging to see where allocations came from and how many are active

void Platform_printAllocations(U64 offset, U64 length, U64 minAllocationSize);

//Get active allocations (to detect leaks) minAllocationSize is only respected in Debug mode.
U64 Platform_getActiveAllocations(U64 minAllocationSize);

#ifdef __cplusplus
	}
#endif
