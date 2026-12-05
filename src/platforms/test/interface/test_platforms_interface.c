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

//platforms/test/interface/test_platforms_interface.c

//Platform interface (non-functional) unit tests.
//
//What is covered:
//  1. WindowManager   - lifecycle, magic, thread ownership
//  2. Window          - create / destroy (virtual), flags, format support
//  3. InputDevice     - keyboard + mouse creation, handle logic, state machine,
//                       axis values, flag helpers
//  4. File (physical) - add/has/getInfo/write/read/rename/move/remove, round-trip
//  5. File (virtual)  - load section embedded via add_virtual_files,
//                       has / getInfo / read / foreach / unload
//  6. DynamicLibrary  - path validation (+ load/free when SUPPORTS_DYNAMIC_LINKING)
//  7. Allocator       - the platform allocator meets OxC3's own alignment requirement, and in debug builds its
//                       tracker refuses a free inside a live allocation and keeps one record per address
//  8. Environment     - UTF-8 round trip, unset and empty, name validation, typed readers, the C++ layer
//  9. Interrupts      - Platform_deferInterrupts nests, checked with a real SIGINT
//
//Run in CI, no display, no human interaction required.

#include "platforms/platform.h"
#include "platforms/window_manager.h"
#include "platforms/window.h"
#include "platforms/keyboard.h"
#include "platforms/mouse.h"
#include "platforms/file.h"
#include "platforms/dynamic_library.h"
#include "formats/oiCA/ca_lookup.h"
#include "formats/oiCA/ca_props.h"
#include "types/test/test.h"
#include "types/container/string.h"
#include "types/container/buffer.h"
#include "types/container/memory_stream.h"
#include "types/container/encryption_stream.h"
#include "types/base/string_read_helper.h"
#include "types/base/error.h"
#include "types/base/thread.h"
#include "types/base/time.h"
#include "types/container/string_unicode.h"
#include "types/container/list_basic_types.h"

#include <signal.h>

#if _PLATFORM_TYPE == PLATFORM_WINDOWS
	#define WIN32_LEAN_AND_MEAN
	#define NOMINMAX
	#include <Windows.h>
#else
	#include <stdlib.h>
#endif

//Tmp physical path used for File tests (relative to working dir)
static const char *testDir         = "platform_test_tmp";
static const char *testFile        = "platform_test_tmp/data.bin";
static const char *testFileRenamed = "data_renamed.bin";
static const char *testFile2       = "platform_test_tmp/move_src.bin";
static const char *testMoveDir     = "platform_test_tmp/subdir";

//Virtual section name registered by CMake.
//A section lives under the target that packaged it, and this suite is compiled into two of them:
// OxC3_plinttst on desktop, OxC3_atest in the android bundle (android has no exec, see src/test/android).
//CMake passes the name so the paths follow whichever one is building.

#ifndef _OXC3_TEST_VFS_TARGET
	#define _OXC3_TEST_VFS_TARGET "OxC3_plinttst"
#endif

static const char *vLibrary        = "//" _OXC3_TEST_VFS_TARGET;
static const char *vSection        = "//" _OXC3_TEST_VFS_TARGET "/testdata";
static const char *vFileHello      = "//" _OXC3_TEST_VFS_TARGET "/testdata/hello.txt";
static const char *vFileSub        = "//" _OXC3_TEST_VFS_TARGET "/testdata/sub/world.txt";
static const char *vLargeSection   = "//" _OXC3_TEST_VFS_TARGET "/largedata";
static const char *vFileLarge      = "//" _OXC3_TEST_VFS_TARGET "/largedata/large.txt";

// -- 1. WindowManager lifecycle ------------------------------------------------

static void Test_platformsWindowManager(Test *t) {

	Test_setModule(t, "WindowManager");

	WindowManager mgr = (WindowManager) { 0 };

	//Create with null callbacks is valid (no onCreate)
	WindowManagerCallbacks cbs = (WindowManagerCallbacks) { 0 };
	Test_assert(t, "create", WindowManager_create(cbs, 0, &mgr, &t->err));
	Test_assert(t, "isActive", mgr.isActive == WindowManager_magic);
	Test_assert(t, "isAccessible", WindowManager_isAccessible(&mgr));
	Test_assert(t, "owningThread set", mgr.owningThread == Thread_getId());

	//Double-free must not crash (implementation should guard)
	WindowManager_free(&mgr);
	Test_assert(t, "notAccessibleAfterFree", !WindowManager_isAccessible(&mgr));

	//Null guard
	Test_assert(t, "nullNotAccessible", !WindowManager_isAccessible(NULL));
}

// -- 2. Window create / destroy (virtual) -------------------------------------

static void Test_platformsWindowVirtual(Test *t) {

	Test_setModule(t, "Window/Virtual");

	WindowManager mgr = (WindowManager) { 0 };
	WindowRef *wRef = NULL;

	WindowManagerCallbacks cbs = (WindowManagerCallbacks) { 0 };

	if (!Test_assert(t, "WindowManager_create", WindowManager_create(cbs, 0, &mgr, &t->err)))
		goto clean;

	//Create a virtual window (headless, always supported)
	WindowCallbacks wcbs = (WindowCallbacks) { 0 };
	CharString title = CharString_createRefCStrConst("InterfaceTestWindow");
	I32x2 pos     = I32x2_create2(0, 0);
	I32x2 size    = EResolution_get(EResolution_SD);
	I32x2 minSize = EResolution_get(EResolution_SD);
	I32x2 maxSize = I32x2_create2(4096, 4096);

	Test_assert(t, "createVirtual", WindowManager_createWindow(
		&mgr, EWindowType_Virtual, pos, size, minSize, maxSize,
		EWindowHint_None, title, wcbs, EWindowFormat_AutoRGBA8, 0, &wRef, &t->err
	));

	Window *w = RefPtr_data(wRef, Window);
	Test_assert(t, "windowNotNull", w != NULL);
	Test_assert(t, "typeVirtual",   w && w->type == EWindowType_Virtual);
	Test_assert(t, "sizeW",  w && I32x2_x(w->size) == I32x2_x(EResolution_get(EResolution_SD)));
	Test_assert(t, "sizeH",  w && I32x2_y(w->size) == I32x2_y(EResolution_get(EResolution_SD)));
	Test_assert(t, "owner",  w && w->owner == &mgr);

	//Flags: not minimized, not fullscreen at creation
	Test_assert(t, "notMinimized",   !Window_isMinimized(w));
	Test_assert(t, "notFullscreen",  !Window_isFullScreen(w));

	//Terminate flag helper
	Test_assert(t, "terminate", Window_terminate(w));
	Test_assert(t, "shouldTerminate", w && (w->flags & EWindowFlags_ShouldTerminate));

	//Free window and manager
	RefPtr_dec(&wRef);
	Test_assert(t, "windowNullAfterFree", wRef == NULL);

clean:
	RefPtr_dec(&wRef);
	WindowManager_free(&mgr);
}

// -- 3a. InputDevice - Keyboard ------------------------------------------------

static void Test_platformsKeyboard(Test *t) {

	Test_setModule(t, "InputDevice/Keyboard");

	Keyboard kb = (Keyboard) { 0 };

	if (!Test_assert(t, "create", Keyboard_create(&kb, t->alloc, &t->err)))
		goto clean;

	Test_assert(t, "type", kb.type == EInputDeviceType_Keyboard);
	Test_assert(t, "buttonCount", kb.buttons == EKey_Count);
	Test_assert(t, "axisCount",   kb.axes == 0);

	//Build a handle for EKey_A
	InputHandle hA = InputDevice_createHandle(&kb, (U16) EKey_A, EInputType_Button);
	Test_assert(t, "validHandle",  InputDevice_isValidHandle(&kb, hA));
	Test_assert(t, "isButton",     InputDevice_isButton(&kb, hA));
	Test_assert(t, "notAxis",      !InputDevice_isAxis(&kb, hA));

	//Initial state must be Up
	Test_assert(t, "initialUp",    InputDevice_isUp(&kb, hA));
	Test_assert(t, "notDown",      !InputDevice_isDown(&kb, hA));

	//Simulate a press cycle: markUpdate -> setCurrentState(true) -> markUpdate -> setCurrentState(false)
	InputDevice_markUpdate(&kb);
	Test_assert(t, "setPress",     InputDevice_setCurrentState(&kb, hA, true));
	//After setting current but before next markUpdate the state should be Pressed
	//(prev=0/Up, curr=1) -> EInputState_Pressed
	Test_assert(t, "statePressed", InputDevice_isPressed(&kb, hA));

	InputDevice_markUpdate(&kb);
	//prev=1, curr=1 -> Down
	Test_assert(t, "stateDown",    InputDevice_isDown(&kb, hA));

	InputDevice_markUpdate(&kb);
	Test_assert(t, "setRelease",   InputDevice_setCurrentState(&kb, hA, false));
	//prev=1, curr=0 -> Released
	Test_assert(t, "stateReleased", InputDevice_isReleased(&kb, hA));

	InputDevice_markUpdate(&kb);
	//prev=0, curr=0 -> Up
	Test_assert(t, "stateUp",      InputDevice_isUp(&kb, hA));

	//Invalid handle guards
	InputHandle bad = InputDevice_invalidHandle();
	Test_assert(t, "invalidHandle", !InputDevice_isValidHandle(&kb, bad));
	Test_assert(t, "stateInvalid",  InputDevice_getState(&kb, bad) == EInputState_Up);

	//Flags
	Test_assert(t, "setFlag",   InputDevice_setFlag(&kb, EKeyboardFlags_Caps));
	Test_assert(t, "hasFlag",   InputDevice_hasFlag(&kb, EKeyboardFlags_Caps));
	Test_assert(t, "resetFlag", InputDevice_resetFlag(&kb, EKeyboardFlags_Caps));
	Test_assert(t, "notFlag",   !InputDevice_hasFlag(&kb, EKeyboardFlags_Caps));

clean:
	InputDevice_free(&kb, t->alloc);
}

// -- 3b. InputDevice - Mouse ---------------------------------------------------

static void Test_platformsMouse(Test *t) {

	Test_setModule(t, "InputDevice/Mouse");

	Mouse ms = (Mouse) { 0 };

	if (!Test_assert(t, "create", Mouse_create(&ms, t->alloc, &t->err)))
		goto clean;

	Test_assert(t, "type",        ms.type == EInputDeviceType_Mouse);
	Test_assert(t, "axisCount",   ms.axes  == EMouseAxis_Count);
	Test_assert(t, "buttonCount", ms.buttons == EMouseButton_Count);

	//Axis handle
	InputHandle hRX = InputDevice_createHandle(&ms, EMouseAxis_RX - EMouseAxis_Begin, EInputType_Axis);
	Test_assert(t, "validAxisHandle", InputDevice_isValidHandle(&ms, hRX));
	Test_assert(t, "isAxis",          InputDevice_isAxis(&ms, hRX));

	//Initial axis value is 0
	Test_assert(t, "initAxisZero", InputDevice_getCurrentAxis(&ms, hRX) == 0.f);

	//Set + read axis
	Test_assert(t, "setAxis", InputDevice_setCurrentAxis(&ms, hRX, 0.75f));
	Test_assert(t, "getAxis", InputDevice_getCurrentAxis(&ms, hRX) == 0.75f);

	InputDevice_markUpdate(&ms);
	//After markUpdate, previous = 0.75, current still 0.75 (not reset because resetOnInputLoss depends on axis)
	Test_assert(t, "prevAxis", InputDevice_getPreviousAxis(&ms, hRX) == 0.75f);

	//Delta should be 0 (curr == prev)
	Test_assert(t, "deltaZero", InputDevice_getDeltaAxis(&ms, hRX) == 0.f);

	//Button, left click
	InputHandle hLeft = InputDevice_createHandle(&ms, EMouseButton_Left - EMouseAxis_End, EInputType_Button);
	Test_assert(t, "leftIsButton", InputDevice_isButton(&ms, hLeft));

	InputDevice_markUpdate(&ms);
	InputDevice_setCurrentState(&ms, hLeft, true);
	Test_assert(t, "leftPressed", InputDevice_isPressed(&ms, hLeft));

clean:
	InputDevice_free(&ms, t->alloc);
}

// -- 3c. InputDevice - name/handle serialization round-trip -------------------

static void Test_keySerialization(Test *t) {

	Test_setModule(t, "InputDevice/Serialization");

	Keyboard kb = (Keyboard) { 0 };

	if (!Test_assert(t, "create", Keyboard_create(&kb, t->alloc, &t->err)))
		goto clean;

	//Build handles for a few well-known keys

	InputHandle hA     = InputDevice_createHandle(&kb, (U16) EKey_A,      EInputType_Button);
	InputHandle hSpace = InputDevice_createHandle(&kb, (U16) EKey_Space,  EInputType_Button);
	InputHandle hF1    = InputDevice_createHandle(&kb, (U16) EKey_F1,     EInputType_Button);

	CharString nameA     = InputDevice_getName(&kb, hA);
	CharString nameSpace = InputDevice_getName(&kb, hSpace);
	CharString nameF1    = InputDevice_getName(&kb, hF1);

	CharString expectA     = CharString_createRefCStrConst("EKey_A");
	CharString expectSpace = CharString_createRefCStrConst("EKey_Space");
	CharString expectF1    = CharString_createRefCStrConst("EKey_F1");

	Test_assert(t, "nameA",     CharString_equalsStringSensitive(&nameA, &expectA));
	Test_assert(t, "nameSpace", CharString_equalsStringSensitive(&nameSpace, &expectSpace));
	Test_assert(t, "nameF1",    CharString_equalsStringSensitive(&nameF1, &expectF1));

	//getHandle(getName(h)) must recover the original handle, the serialization contract
	InputHandle rA     = InputDevice_getHandle(&kb, nameA);
	InputHandle rSpace = InputDevice_getHandle(&kb, nameSpace);
	InputHandle rF1    = InputDevice_getHandle(&kb, nameF1);

	Test_assert(t, "roundtripA",     rA     == hA);
	Test_assert(t, "roundtripSpace", rSpace == hSpace);
	Test_assert(t, "roundtripF1",    rF1    == hF1);

	//Unknown name must return the invalid sentinel
	CharString unknown = CharString_createRefCStrConst("EKey_ThisDoesNotExist");
	Test_assert(t, "unknownInvalid", InputDevice_getHandle(&kb, unknown) == InputDevice_invalidHandle());

	//Invalid handle must return an empty name
	CharString badName = InputDevice_getName(&kb, InputDevice_invalidHandle());
	Test_assert(t, "invalidHandleName", !CharString_length(badName));

clean:
	InputDevice_free(&kb, t->alloc);
}

// -- 3d. InputDevice - dead zone + setFlagTo -----------------------------------

static void Test_mouseExtras(Test *t) {

	Test_setModule(t, "InputDevice/Extras");

	Mouse ms = (Mouse) { 0 };

	if (!Test_assert(t, "create", Mouse_create(&ms, t->alloc, &t->err)))
		goto clean;

	//Dead zone is stored per-axis and retrieved through the public helper
	InputHandle hRX = InputDevice_createHandle(&ms, (U16) (EMouseAxis_RX - EMouseAxis_Begin), EInputType_Axis);

	//The mouse axis was registered with some dead zone (may be 0.0); just
	//verify the call doesn't crash and returns a finite value.
	F32 dz = InputDevice_getDeadZone(&ms, hRX);
	Test_assert(t, "deadZoneFinite", dz >= 0.f && dz <= 1.f);

	//getDeadZone on a button handle must return 0
	InputHandle hLeft = InputDevice_createHandle(&ms, (U16) (EMouseButton_Left - EMouseAxis_End), EInputType_Button);
	Test_assert(t, "buttonDeadZeroFalse", InputDevice_getDeadZone(&ms, hLeft) == 0.f);

	//getDeadZone on invalid handle must return 0
	Test_assert(t, "invalidDeadZero", InputDevice_getDeadZone(&ms, InputDevice_invalidHandle()) == 0.f);

	// setFlagTo: set then clear via the combined helper
	Test_assert(t, "setFlagToTrue", InputDevice_setFlagTo(&ms, 0, true));
	Test_assert(t, "hasFlagAfterSetTrue", InputDevice_hasFlag(&ms, 0));

	Test_assert(t, "setFlagToFalse", InputDevice_setFlagTo(&ms, 0, false));
	Test_assert(t, "noFlagAfterSetFalse", !InputDevice_hasFlag(&ms, 0));

	//Out-of-range flag must fail gracefully (flag >= 32)
	Test_assert(t, "flagOOB_setFails",  !InputDevice_setFlag(&ms, 32));
	Test_assert(t, "flagOOB_hasFalse",  !InputDevice_hasFlag(&ms, 32));

clean:
	InputDevice_free(&ms, t->alloc);
}

// -- 4a. File (physical) --------------------------------------------------------

static void Test_platformsFilePhysical(Test *t) {

	Test_setModule(t, "File/Physical");

	CharString dir       = CharString_createRefCStrConst(testDir);
	CharString filePath  = CharString_createRefCStrConst(testFile);
	CharString file2Path = CharString_createRefCStrConst(testFile2);
	CharString moveDir   = CharString_createRefCStrConst(testMoveDir);
	CharString renamed   = CharString_createRefCStrConst(testFileRenamed);

	Buffer writeBuf = Buffer_createNull();
	Buffer readBuf  = Buffer_createNull();
	FileInfo info   = (FileInfo) { 0 };
	RefPtrType fhType = FileHandle_makeType(t->alloc);

	//Clean up from any previous failed run
	File_remove(&dir, 1 * SECOND, t->alloc, NULL);

	//Create directory
	Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err));
	Test_assert(t, "hasDir", File_hasFolder(&dir, t->alloc));

	//Create file
	Test_assert(t, "addFile", File_add(&filePath, EFileType_File, false, t->alloc, &t->err));
	Test_assert(t, "hasFile", File_hasFile(&filePath, t->alloc));

	//getInfo
	Test_assert(t, "getInfo",      File_getInfo(&filePath, &info, t->alloc, &t->err));
	Test_assert(t, "infoType",     info.type == EFileType_File);
	Test_assert(t, "infoSizeZero", info.fileSize == 0);
	FileInfo_free(&info, t->alloc);

	//Write
	const C8 *msg = "OxC3 platform test data";
	U64 msgLen = 23;
	writeBuf = Buffer_createRefConst((const U8*) msg, msgLen);
	Test_assert(t, "write",          File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, &fhType, &t->err));

	//Read back
	Test_assert(t, "read",        File_read(&filePath, 50 * MS, 0, 0, &fhType, &readBuf, &t->err));
	Test_assert(t, "readLength",  Buffer_length(readBuf) == msgLen);
	Test_assert(t, "readContent", Buffer_eq(writeBuf, Buffer_createRefConst((const U8*) msg, msgLen)));
	Buffer_free(&readBuf, t->alloc);

	//getInfo after write
	Test_assert(t, "getInfoAfterWrite", File_getInfo(&filePath, &info, t->alloc, &t->err));
	Test_assert(t, "infoSizeAfterWrite", info.fileSize == msgLen);
	FileInfo_free(&info, t->alloc);

	//rename
	Test_assert(t, "rename", File_rename(&filePath, &renamed, 50 * MS, t->alloc, &t->err));
	CharString renamedPath = CharString_createNull();
	Test_assert(t, "format",        CharString_format(t->alloc, &renamedPath, &t->err, "%s/%s", testDir, testFileRenamed));
	Test_assert(t, "hasRenamed",    File_hasFile(&renamedPath, t->alloc));
	Test_assert(t, "origGone",      !File_hasFile(&filePath, t->alloc));
	CharString_free(&renamedPath, t->alloc);

	//move (put file2 into subdir)
	Test_assert(t, "addMoveDir", File_add(&moveDir, EFileType_Folder, false, t->alloc, &t->err));
	Test_assert(t, "addFile2",   File_add(&file2Path, EFileType_File, false, t->alloc, &t->err));
	Test_assert(t, "move",       File_move(&file2Path, &moveDir, 50 * MS, t->alloc, &t->err));
	Test_assert(t, "file2Gone",  !File_hasFile(&file2Path, t->alloc));

	//queryFileObjectCount
	U64 count = 0;
	Test_assert(t, "queryCount", File_queryFileObjectCountAll(&dir, true, &count, t->alloc, &t->err));
	// After operations: dir contains subdir (folder), file2 inside subdir, and renamedFile -> at least 3
	Test_assert(t, "countAtLeast3", count >= 3);

	//remove directory recursively
	Test_assert(t, "removeDir",  File_remove(&dir, 50 * MS, t->alloc, &t->err));
	Test_assert(t, "dirGone",    !File_has(&dir, t->alloc));

	goto clean;

clean:
	Buffer_free(&readBuf, t->alloc);
	FileInfo_free(&info, t->alloc);
	File_remove(&dir, 1 * SECOND, t->alloc, NULL);   // best-effort cleanup
}

// -- 4b. File - FileHandle direct API + ref-count leak check ------------------

static void Test_fileHandle(Test* t) {

	Test_setModule(t, "File/HandleDirect");

	RefPtrType fhType = FileHandle_makeType(t->alloc);

	CharString dir = CharString_createRefCStrConst("platform_test_handle_tmp");
	CharString filePath = CharString_createRefCStrConst("platform_test_handle_tmp/direct.bin");

	FileHandleRef *handle = NULL;
	FileHandleRef* roHandle = NULL;
	Buffer writeBuf = Buffer_createNull();
	Buffer readBuf = Buffer_createNull();

	//Clean up from any previous run
	File_remove(&dir, 1 * SECOND, t->alloc, NULL);

	//Create directory + file

	if (!Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err)))
			goto clean;

	if (!Test_assert(t, "addFile", File_add(&filePath, EFileType_File, false, t->alloc, &t->err)))
		goto clean;

	//Write via handle
	U64 allocsBefore = Platform_getActiveAllocations(0);

	if (!Test_assert(t, "open_write", File_open(&filePath, 50 * MS, EFileOpenType_Write, false, &fhType, &handle, &t->err)))
		goto clean;

	//One allocation for the RefPtr should now be live
	Test_assert(t, "allocRises", Platform_getActiveAllocations(0) > allocsBefore);

	const C8 *payload = "DirectHandleTest";
	U64 payloadLen = 16;
	writeBuf = Buffer_createRefConst((const U8*) payload, payloadLen);

	Test_assert(t, "write", FileHandleRef_write(handle, 0, payloadLen, &writeBuf, &t->err));
	RefPtr_dec(&handle);

	//Write to read-only handle must fail

	Test_assert(t, "open_read", File_open(
		&filePath, 50 * MS, EFileOpenType_Read, false, &fhType, &roHandle, &t->err
	));

	Test_assert(t, "writeToROFails", !FileHandleRef_write(roHandle, 0, payloadLen, &writeBuf, NULL));
	RefPtr_dec(&roHandle);

	//Close the read handle
	RefPtr_dec(&handle);
	Test_assert(t, "handleNullAfterDec", handle == NULL);

	//After dec the allocation must have been released
	Test_assert(t, "allocRestored", Platform_getActiveAllocations(0) <= allocsBefore);

	//read via handle
	if (!Test_assert(t, "open_read2", File_open(&filePath, 5 * SECOND, EFileOpenType_Read, false, &fhType, &handle, &t->err)))
		goto clean;

	const FileHandle *fh = RefPtr_data(handle, FileHandle);
	U64 fileSize = FileHandle_fileSize(fh);
	Test_assert(t, "fileSizeMatch", fileSize == payloadLen);

	Test_assert(t, "createReadBuf", Buffer_createUninitializedBytes(fileSize, t->alloc, &readBuf, &t->err));

	Test_assert(t, "read", FileHandleRef_read(handle, 0, fileSize, &readBuf, &t->err));

	Test_assert(t, "contentMatch", Buffer_eq(readBuf, Buffer_createRefConst((const U8*) payload, payloadLen)));

	//Read past EOF must fail
	Buffer extra = Buffer_createNull();
	Buffer_createUninitializedBytes(1, t->alloc, &extra, &t->err);
	Test_assert(t, "readOOB", !FileHandleRef_read(handle, fileSize, 1, &extra, NULL));
	Buffer_free(&extra, t->alloc);

	RefPtr_dec(&handle);

	//ReadWrite handle
	FileHandleRef* rwHandle = NULL;

	if (!Test_assert(t, "open_rw", File_open(
		&filePath, 5 * SECOND, EFileOpenType_ReadWrite, false, &fhType, &rwHandle, &t->err
	)))
		goto clean;

	Test_assert(t, "rwIsRead", EFileHandle_isRead(RefPtr_data(rwHandle, FileHandle)));
	Test_assert(t, "rwIsWrite", EFileHandle_isWrite(RefPtr_data(rwHandle, FileHandle)));
	RefPtr_dec(&rwHandle);

	//Final leak check
	Test_assert(t, "noLeakAfterAll",
		Platform_getActiveAllocations(0) <= allocsBefore + 1
	);

clean:
	if (handle)   RefPtr_dec(&handle);
	if (roHandle) RefPtr_dec(&roHandle);
	Buffer_free(&writeBuf, t->alloc);
	Buffer_free(&readBuf, t->alloc);
	File_remove(&dir, 5 * SECOND, t->alloc, NULL);
}

// -- 4c. File - long path tests ------------------------------------------------
//Windows: verifies \\?\ long-path handling (paths > MAX_PATH = 260 chars).
//All platforms: verifies deeply nested paths and names near the 255-byte filename limit work correctly end-to-end
// through the platform abstraction.
 
//Build a CharString from a stack buffer without allocation.
//Only safe for string literals / compile-time-known content.
#define CS_REF(literal) CharString_createRefCStrConst(literal)
 
//Maximum single filename component we test (just under the 255-byte POSIX limit),
//platform_test_longpath/ + ^ > MAX_PATH (260)
#define LONG_NAME_LEN 240
 
void Test_fileHandleHpp(Test *t);          //Defined in the C++ TU test_platforms_file_hpp.cpp

static void Test_fileLongPath(Test *t) {
 
	Test_setModule(t, "File/LongPaths");
 
	Bool s_uccess = true;
	RefPtrType fhType = FileHandle_makeType(t->alloc);
 
	CharString root     = CharString_createNull();
	CharString deepDir  = CharString_createNull();
	CharString longFile = CharString_createNull();
	CharString deepFile = CharString_createNull();
	CharString longName = CharString_createNull();
	Buffer readBuf      = Buffer_createNull();
	FileInfo info       = (FileInfo){ 0 };
 
	//Root for all long-path tests
	gotoIfError3(clean, CharString_createCopy(CS_REF("platform_test_longpath"), t->alloc, &root, &t->err));
 
	File_remove(&root, 1 * SECOND, t->alloc, NULL);  //clean prior run
 
	// -- 1. Filename near the 255-byte limit -----------------------------------
	// Build:  platform_test_longpath/<240 'a' chars>.txt
 
	gotoIfError3(clean, CharString_create('a', LONG_NAME_LEN, t->alloc, &longName, NULL));
 
	gotoIfError3(clean, CharString_format(
		t->alloc, &longFile, NULL, "%.*s/%.*s.txt",
		(int) CharString_length(root),    root.ptr,
		(int) CharString_length(longName), longName.ptr
	));

	CharString_free(&longName, t->alloc);
 
	if (!Test_assert(t, "addRoot", File_add(&root, EFileType_Folder, false, t->alloc, &t->err)))
		goto clean;
 
	Test_assert(t, "addLongNameFile", File_add(&longFile, EFileType_File, false, t->alloc, &t->err));
	Test_assert(t, "hasLongNameFile", File_hasFile(&longFile, t->alloc));
 
	//getInfo on a long-named file

	Test_assert(t, "getInfoLong", File_getInfo(&longFile, &info, t->alloc, &t->err));
	Test_assert(t, "infoTypeLong", info.fileSize == 0);
	FileInfo_free(&info, t->alloc);
 
	//Write + read through the long-named file

	{
		const C8 *msg = "long-name payload";
		U64 msgLen    = 17;
		Buffer writeBuf = Buffer_createRefConst((const U8*) msg, msgLen);
		Test_assert(t, "writeLong", File_write(&writeBuf, &longFile, 0, 0, 50 * MS, false, &fhType, &t->err));
		Test_assert(t, "readLong", File_read(&longFile, 50 * MS, 0, 0, &fhType, &readBuf, &t->err));
		Test_assert(t, "longContentMatch", Buffer_eq(readBuf, writeBuf));
		Buffer_free(&readBuf, t->alloc);
	}
 
	//Rename the long-named file

	{
		CharString newName = CharString_createRefCStrConst("renamed_long.txt");
		Test_assert(t, "renameLong", File_rename(&longFile, &newName, 50 * MS, t->alloc, &t->err));
 
		CharString renamedPath = CharString_createNull();
		Test_assert(t, "format", CharString_format(t->alloc, &renamedPath, &t->err, "%.*s/renamed_long.txt",
			(int) CharString_length(root), root.ptr
		));

		Test_assert(t, "hasRenamed",  File_hasFile(&renamedPath, t->alloc));
		Test_assert(t, "longGone",    !File_hasFile(&longFile, t->alloc));
		CharString_free(&renamedPath, t->alloc);
	}

	CharString_free(&longFile, t->alloc);
 
	// -- 2. Deep directory tree (total path > 260 chars on Windows) ------------
	//Build a path that exceeds the legacy MAX_PATH of 260 characters
	// so that CharString_toLongPath's \\?\ prefix is exercised on Windows.
	//On POSIX systems this just tests a legitimately deep path.
	//
	//Structure:
	//   platform_test_longpath/
	//     level_01/level_02/.../level_32/   (each component 8 chars + '/')
	//
	//8 * 32 + 32 slashes = 288 chars just for levels, plus the 22-char root and a filename -> comfortably over 260.
 
	{
		//Build the deep dir path incrementally
		gotoIfError3(clean, CharString_createCopy(root, t->alloc, &deepDir, &t->err));
 
		for (U32 i = 1; i <= 32; ++i)
			gotoIfError3(clean, CharString_appendFormat(t->alloc, &deepDir, &t->err, "/level_%02u", i));
 
		//File_add with createParentOnly=false should create all missing ancestors
		Test_assert(t, "addDeepDir", File_add(&deepDir, EFileType_Folder, false, t->alloc, &t->err));
		Test_assert(t, "hasDeepDir", File_hasFolder(&deepDir, t->alloc));
 
		//Verify total path length is actually > 260 to confirm we're testing
		// the long-path code path on Windows
		#if _PLATFORM_TYPE == PLATFORM_WINDOWS
			Test_assert(t, "pathExceeds MAX_PATH", CharString_length(deepDir) > 260);
		#endif
 
		//Create, write, and read a file at the bottom of the deep tree
		gotoIfError3(clean, CharString_createCopy(deepDir, t->alloc, &deepFile, NULL));

		CharString deepPayloadBin = CS_REF("/deep_payload.bin");
		gotoIfError3(clean, CharString_appendString(&deepFile, &deepPayloadBin, t->alloc, NULL));
 
		Test_assert(t, "addDeepFile", File_add(&deepFile, EFileType_File, false, t->alloc, &t->err));
 
		const C8 *deepMsg = "deep path payload";
		U64 deepLen       = 17;
		Buffer deepWrite  = Buffer_createRefConst((const U8*) deepMsg, deepLen);
 
		Test_assert(t, "writeDeep", File_write(&deepWrite, &deepFile, 0, 0, 50 * MS, false, &fhType, &t->err));
 
		Test_assert(t, "readDeep", File_read(&deepFile, 50 * MS, 0, 0, &fhType, &readBuf, &t->err));
		Test_assert(t, "deepContentMatch", Buffer_length(readBuf) == deepLen && Buffer_eq(readBuf, deepWrite));
		Buffer_free(&readBuf, t->alloc);
 
		//getInfo at the deep file
		Test_assert(t, "getInfoDeep",  File_getInfo(&deepFile, &info, t->alloc, &t->err));
		Test_assert(t, "infoDeepFile", info.type == EFileType_File);
		Test_assert(t, "infoDeepSize", info.fileSize == deepLen);
		FileInfo_free(&info, t->alloc);
 
		//queryFileObjectCount from root, recursive, must find at least the
		//deep directory chain and the two files we created
		U64 count = 0;
		Test_assert(t, "queryDeepCount", File_queryFileObjectCountAll(&root, true, &count, t->alloc, &t->err));

		//32 level_XX dirs + renamed_long.txt + deep_payload.bin = 34
		Test_assert(t, "deepCountAtLeast22", count == 34);
	}
 
	// -- 3. Remove the whole tree recursively (long paths included) ------------

	Test_assert(t, "removeDeepTree", File_remove(&root, 50 * MS, t->alloc, &t->err));
	Test_assert(t, "rootGone", !File_has(&root, t->alloc));
 
clean:
	(void) s_uccess;

	FileInfo_free(&info,       t->alloc);
	Buffer_free(&readBuf,      t->alloc);
	CharString_free(&root,     t->alloc);
	CharString_free(&deepDir,  t->alloc);
	CharString_free(&longFile, t->alloc);
	CharString_free(&deepFile, t->alloc);
	CharString_free(&longName, t->alloc);

	CharString longPath = CharString_createRefCStrConst("platform_test_longpath");
	File_remove(&longPath, 1 * SECOND, t->alloc, NULL);
}

// -- 4d. File - Empty & Overlapping Ranges ------------------------------------

static void Test_fileEdgeCases(Test *t) {

	Test_setModule(t, "File/EdgeCases");

	RefPtrType fhType = FileHandle_makeType(t->alloc);
	CharString dir = CharString_createRefCStrConst("platform_test_edge");
	CharString filePath = CharString_createRefCStrConst("platform_test_edge/overlap.bin");
	Buffer readBuf = Buffer_createNull();

	File_remove(&dir, 50 * MS, t->alloc, NULL);
	Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err));
	Test_assert(t, "addFile", File_add(&filePath, EFileType_File, false, t->alloc, &t->err));

	//1. Empty file read/write
	Test_assert(t, "writeEmpty", File_write(&readBuf, &filePath, 0, 0, 50 * MS, false, &fhType, &t->err));
	Test_assert(t, "readEmpty", File_read(&filePath, 50 * MS, 0, 0, &fhType, &readBuf, &t->err));
	Test_assert(t, "emptyLenZero", Buffer_length(readBuf) == 0);
	Buffer_free(&readBuf, t->alloc);

	//2. Overlapping read/write
	const C8 *payload = "0123456789";
	Buffer writeBuf = Buffer_createRefConst(payload, 10);
	Test_assert(t, "write10", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, &fhType, &t->err));

	//Read 5 bytes starting at offset 3 ("34567")
	Test_assert(t, "readOverlap", File_read(&filePath, 50 * MS, 3, 5, &fhType, &readBuf, &t->err));
	Test_assert(t, "overlapLen", Buffer_length(readBuf) == 5);
	Test_assert(t, "overlapContent", Buffer_eq(readBuf, Buffer_createRefConst("34567", 5)));
	Buffer_free(&readBuf, t->alloc);

	//Cleanup
	File_remove(&dir, 50 * MS, t->alloc, NULL);
}

// -- 4e. File - Case Sensitivity & UTF-8 Paths --------------------------------

static void Test_fileCaseAndUtf8(Test *t) {

	Test_setModule(t, "File/CaseUtf8");

	CharString dir = CharString_createRefCStrConst("platform_test_caseutf8");
	File_remove(&dir, 50 * MS, t->alloc, NULL);
	Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err));

	//1. Case sensitivity
	CharString upperFile = CharString_createRefCStrConst("platform_test_caseutf8/FOO.TXT");
	CharString lowerFile = CharString_createRefCStrConst("platform_test_caseutf8/foo.txt");
	Test_assert(t, "addUpper", File_add(&upperFile, EFileType_File, false, t->alloc, &t->err));

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS || _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS || \
		_PLATFORM_TYPE == PLATFORM_ANDROID
		//Windows/macOS: case-insensitive by default.
		//Android belongs here too even though its kernel is Linux: the working directory is externalDataPath
		//(see aplatform.c), and external storage is FUSE emulated, which preserves case but matches without it.
		Test_assert(t, "hasLower", File_hasFile(&lowerFile, t->alloc));
	#else
		//Linux: case-sensitive
		Test_assert(t, "notHasLower", !File_hasFile(&lowerFile, t->alloc));
	#endif

	//2. UTF-8 path (rocket emoji = 0xF0 0x9F 0x9A 0x80)
	//Constructed programmatically to avoid source-encoding issues
	CharString utf8File = CharString_createRefCStrConst(u8"platform_test_caseutf8/test_\U0001F680.txt");
	Test_assert(t, "addUtf8", File_add(&utf8File, EFileType_File, false, t->alloc, &t->err));
	Test_assert(t, "hasUtf8", File_hasFile(&utf8File, t->alloc));

	File_remove(&dir, 50 * MS, t->alloc, NULL);
}

// -- 4f. File - Repeated Open/Close Cycle -------------------------------------

static void Test_fileRepeatedOpenClose(Test *t) {

	Test_setModule(t, "File/RepeatedOpenClose");

	RefPtrType fhType = FileHandle_makeType(t->alloc);
	CharString dir = CharString_createRefCStrConst("platform_test_cycle");
	CharString filePath = CharString_createRefCStrConst("platform_test_cycle/cycle.bin");

	File_remove(&dir, 50 * MS, t->alloc, NULL);
	Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err));

	//Helper to track active allocations across cycles
	U64 allocsBase = Platform_getActiveAllocations(0);

	for (U32 cycle = 0; cycle < 4; ++cycle) {

		U32 isWrite = (cycle % 2) == 0; // W, R, W, R

		const C8 *payload = isWrite ? "WRITE_CYCLE_42" : "READ_VERIFY";
		U64 payloadLen = isWrite ? 14 : 13;

		FileHandleRef *handle = NULL;
		Buffer buf = Buffer_createNull();

		//Open
		EFileOpenType openType = isWrite ? EFileOpenType_Write : EFileOpenType_Read;
		Test_assert(t, "open", File_open(&filePath, 50 * MS, openType, false, &fhType, &handle, &t->err));
		Test_assert(t, "handleValid", handle != NULL);

		if (isWrite) {
			buf = Buffer_createRefConst(payload, payloadLen);
			Test_assert(t, "write", FileHandleRef_write(handle, 0, payloadLen, &buf, &t->err));
		} else {
			const FileHandle *fh = RefPtr_data(handle, FileHandle);
			U64 fileSize = FileHandle_fileSize(fh);
			Test_assert(t, "createReadBuf", Buffer_createUninitializedBytes(fileSize, t->alloc, &buf, &t->err));
			Test_assert(t, "read", FileHandleRef_read(handle, 0, fileSize, &buf, &t->err));
			Test_assert(t, "readLen", Buffer_length(buf) == fileSize);

			//Verify content matches last write

			Test_assert(t, "contentMatch",
				fileSize == 14 && Buffer_eq(buf, Buffer_createRefConst("WRITE_CYCLE_42", 14))
			);
		}

		//Close & cleanup
		RefPtr_dec(&handle);
		Test_assert(t, "handleNulled", handle == NULL);
		Buffer_free(&buf, t->alloc);

		//Leak check mid-cycle
		Test_assert(t, "noLeakCycle", Platform_getActiveAllocations(0) <= allocsBase + 2);
	}

	//Final cleanup
	File_remove(&dir, 50 * MS, t->alloc, NULL);
}

// -- 4f. File - Retry pause ----------------------------------------------------

//The pause between two tries of a file call that retries: a quarter of the timeout the call was given plus a nanosecond,
// at most a second, the same between every pair of tries.
//U64_MAX (wait as long as it takes) and every timeout near it pause the full second. A pause that wrapped to a
// nanosecond would keep a core spinning for as long as the file stays busy.
//The calls themselves take their pause from File_retryPause: with U64_MAX as the timeout, a file that turns up (or is
// let go) a moment after the first try is found by the try that follows the full second, where a pause that wrapped
// finds it at once.

//What a helper thread does a short while after it started: it releases a handle, or creates a file

typedef struct FileRetryHelper {
	const Allocator *alloc;
	CharString path;
	FileHandleRef *held;
	Ns delay;
} FileRetryHelper;

static void Test_fileRetryHelper(void *ptr) {

	FileRetryHelper *helper = (FileRetryHelper*) ptr;
	Thread_sleep(helper->delay);

	if(helper->held)
		RefPtr_dec(&helper->held);

	else (void) File_add(&helper->path, EFileType_File, false, helper->alloc, NULL);
}

//Starts a helper, runs the call that retries and returns how long it took

static Ns Test_fileRetryRun(Test *t, FileRetryHelper *helper, Bool remove, const RefPtrType *type, Bool *succeeded) {

	Thread *thread = NULL;
	Bool started = Test_assert(t, "retryThread", Thread_create(t->alloc, Test_fileRetryHelper, helper, &thread, &t->err));

	const Ns start = Time_now();
	FileHandleRef *opened = NULL;

	*succeeded = started && (
		remove ? File_remove(&helper->path, U64_MAX, t->alloc, &t->err) :
		File_open(&helper->path, U64_MAX, EFileOpenType_Read, false, type, &opened, &t->err)
	);

	const Ns elapsed = Time_now() - start;

	if(opened)
		RefPtr_dec(&opened);

	if(thread)
		Test_assert(t, "retryJoin", Thread_waitAndCleanup(t->alloc, &thread, &t->err));

	return elapsed;
}

static void Test_fileRetryPause(Test *t) {

	Test_setModule(t, "File/RetryPause");

	Test_assert(t, "pauseZero", File_retryPause(0) == 1);
	Test_assert(t, "pauseSmall", File_retryPause(3) == 1 && File_retryPause(4) == 2 && File_retryPause(100) == 26);
	Test_assert(t, "pauseMs", File_retryPause(50 * MS) == 12500001);
	Test_assert(t, "pauseBelowCap", File_retryPause(3 * SECOND) == 750000001);
	Test_assert(t, "pauseAtCap", File_retryPause(4 * SECOND) == SECOND && File_retryPause(1 * HOUR) == SECOND);

	Test_assert(t, "pauseMax", File_retryPause(U64_MAX) == SECOND);

	//The timeouts closest to U64_MAX, where rounding the quarter up by adding to the timeout would wrap

	Bool nearMax = true;

	for(U64 i = 0; i < 16; ++i)
		nearMax &= File_retryPause(U64_MAX - i) == SECOND;

	Test_assert(t, "pauseNearMax", nearMax);

	//Never zero (a zero pause is a spin), never above a second, never above a quarter of the time left plus one

	Bool bounded = true;

	for(U64 i = 0; i < 4096; ++i) {

		const Ns timeout = i < 2048 ? i : i * 0x9E3779B97F4A7C15ULL;
		const Ns pause = File_retryPause(timeout);
		bounded &= pause >= 1 && pause <= SECOND && pause <= (timeout >> 2) + 1;
	}

	Test_assert(t, "pauseBounded", bounded);

	//The calls: with the whole second as pause, one that has to wait for a file takes a second to find it
	//Each waits on a helper thread, and web without pthreads can't spawn one.

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
		Test_print(t, "Web without pthreads can't spawn threads, skipping the calls that wait for a helper thread");
		return;
	#endif

	RefPtrType fhType = FileHandle_makeType(t->alloc);
	CharString dir = CharString_createRefCStrConst("platform_test_retry");
	CharString file = CharString_createRefCStrConst("platform_test_retry/data.bin");

	File_remove(&dir, 50 * MS, t->alloc, NULL);

	if(!Test_assert(t, "retryDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err)))
		return;

	//Opening a missing file, which a helper creates after 100 ms

	{
		FileRetryHelper helper = { .alloc = t->alloc, .path = file, .delay = 100 * MS };
		Bool opened = false;
		const Ns elapsed = Test_fileRetryRun(t, &helper, false, &fhType, &opened);

		Test_assert(t, "retryOpenFound", opened);
		Test_assert(t, "retryOpenPauses", elapsed >= 500 * MS && elapsed < 30 * SECOND);
	}

	//Removing a file that is held open (Windows refuses to delete it), which a helper releases after 100 ms; elsewhere the
	// file goes at once, so that leg has nothing to retry

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
	{
		FileHandleRef *held = NULL;

		if(Test_assert(t, "retryHold", File_open(&file, 50 * MS, EFileOpenType_Read, false, &fhType, &held, &t->err))) {

			FileRetryHelper helper = { .alloc = t->alloc, .path = file, .held = held, .delay = 100 * MS };
			Bool removed = false;
			const Ns elapsed = Test_fileRetryRun(t, &helper, true, &fhType, &removed);

			Test_assert(t, "retryRemoveDone", removed);
			Test_assert(t, "retryRemovePauses", elapsed >= 500 * MS && elapsed < 30 * SECOND);
		}
	}
	#endif

	File_remove(&dir, 50 * MS, t->alloc, NULL);
}

// -- 4g. File - the platform's types --------------------------------------------------------------

//Whether a type is the one its maker gives for the platform's allocator.

static Bool Test_isPlatformType(const RefPtrType *type, RefPtrType made) {
	return type->typeId == made.typeId && type->lengthAndAlignment == made.lengthAndAlignment && type->alloc == made.alloc;
}

//Platform_create makes a type per object the file calls create, from the platform's allocator.
//A file call given NULL for a type uses the platform's, so what it creates refers to that one.

static void Test_filePlatformTypes(Test *t) {

	Test_setModule(t, "File/PlatformTypes");

	const PlatformTypes *types = &Platform_instance->types;
	const Allocator *alloc = Platform_instance->alloc;

	Test_assert(t, "memoryStreamType", Test_isPlatformType(&types->memoryStream, MemoryStream_makeType(alloc)));
	Test_assert(t, "encryptionType", Test_isPlatformType(&types->encryptionStream, EncryptionStream_makeType(alloc)));
	Test_assert(t, "fileHandleType", Test_isPlatformType(&types->fileHandle, FileHandle_makeType(alloc)));
	Test_assert(t, "fileStreamType", Test_isPlatformType(&types->fileStream, FileStream_makeType(alloc)));

	CharString dir  = CharString_createRefCStrConst("platform_test_types");
	CharString file = CharString_createRefCStrConst("platform_test_types/data.bin");

	const Buffer payload = Buffer_createRefConst("platform types", 14);
	Buffer readBuf = Buffer_createNull();
	FileHandleRef *handle = NULL;
	StreamRef *stream = NULL;

	File_remove(&dir, 50 * MS, alloc, NULL);

	if(!Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, alloc, &t->err)))
		return;

	//File_write and File_read, whose output then comes from the platform's allocator

	Test_assert(t, "writeNullType", File_write(&payload, &file, 0, 0, 50 * MS, false, NULL, &t->err));

	if(Test_assert(t, "readNullType", File_read(&file, 50 * MS, 0, 0, NULL, &readBuf, &t->err)))
		Test_assert(t, "readNullTypeContent", Buffer_eq(readBuf, payload));

	Buffer_free(&readBuf, alloc);

	//File_open, then FileHandle_openStream taking that handle over

	if(Test_assert(t, "openNullType", File_open(&file, 50 * MS, EFileOpenType_Read, false, NULL, &handle, &t->err))) {

		Test_assert(t, "openPlatformType", handle->refPtrType == &types->fileHandle);

		if(Test_assert(t, "adoptNullType", FileHandle_openStream(&handle, NULL, &stream, &t->err)))
			Test_assert(t, "adoptPlatformType", stream->refPtrType == &types->fileStream);
	}

	RefPtr_dec(&stream);
	RefPtr_dec(&handle);

	//File_openStream with both types NULL

	const Bool opened = File_openStream(&file, 50 * MS, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err);

	if(Test_assert(t, "openStreamNullTypes", opened)) {
		const FileStream *fileStream = RefPtr_data(stream, FileStream);
		Test_assert(t, "openStreamPlatformType", stream->refPtrType == &types->fileStream);
		Test_assert(t, "openStreamHandlePlatformType", fileStream->handle->refPtrType == &types->fileHandle);
	}

	RefPtr_dec(&stream);
	File_remove(&dir, 50 * MS, alloc, NULL);
}

static void Test_fileIdentity(Test *t) {

	Test_setModule(t, "File/Identity");

	const Allocator *alloc = Platform_instance->alloc;

	CharString dir        = CharString_createRefCStrConst("platform_test_identity_tmp");
	CharString filePath   = CharString_createRefCStrConst("platform_test_identity_tmp/identity.bin");
	CharString otherPath  = CharString_createRefCStrConst("platform_test_identity_tmp/other.bin");
	CharString targetName = CharString_createRefCStrConst("identity.bin");        //File_rename takes a base name

	StreamRef *stream  = NULL;
	StreamRef *stream2 = NULL;
	StreamRef *streamNoHandle = NULL;
	StreamRef *streamNullExt = NULL;
	FileHandleRef *handleNoHandle = NULL;
	FileHandleRef *handleNullExt = NULL;
	MemoryStreamRef *memStream = NULL;

	Buffer writeBuf = Buffer_createNull();

	FileIdentity id  = (FileIdentity) { 0 };
	FileIdentity id2 = (FileIdentity) { 0 };
	FileIdentity id3 = (FileIdentity) { 0 };
	FileIdentity id4 = (FileIdentity) { 0 };
	FileIdentity id5 = (FileIdentity) { 0 };

	//Clean up from any previous failed run
	File_remove(&dir, 50 * MS, alloc, NULL);

	if(!Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, alloc, &t->err)))
		return;

	if(!Test_assert(t, "addFile", File_add(&filePath, EFileType_File, false, alloc, &t->err)))
		goto clean;

	//16 bytes
	writeBuf = Buffer_createRefConst((const U8*) "identity A!01234", 16);
	if(!Test_assert(t, "write", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, NULL, &t->err)))
		goto clean;
	Buffer_free(&writeBuf, alloc);

	const Bool opened = File_openStream(&filePath, 50 * MS, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err);

	if(!Test_assert(t, "openStream", opened))
		goto clean;

	//Two calls without a change in between return the same identity
	if(!Test_assert(t, "identity", FileStream_identity(stream, &id)))
		goto clean;

	Test_assert(t, "bytes16", id.bytes == 16);
	Test_assert(t, "deviceAndFileSet", id.device != 0 && id.file != 0);        //Real volume and file numbers are never 0
	Test_assert(t, "equalWithoutChange",
		FileStream_identity(stream, &id2) &&
		id.bytes == id2.bytes && id.device == id2.device && id.file == id2.file &&
		id.modified == id2.modified && id.changed == id2.changed && id.strongChange == id2.strongChange
	);

	//Same-size rewrite in place: bytes and file stay, times move
	Thread_sleep(20 * MS);
	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		//The read handle shares read only, so Windows refuses a write while the stream is open: reopen around it
		RefPtr_dec(&stream);
	#endif

	writeBuf = Buffer_createRefConst((const U8*) "identity B!54321", 16);
	if(!Test_assert(t, "rewriteSameSize", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, NULL, &t->err)))
		goto clean;
	Buffer_free(&writeBuf, alloc);

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		if(!Test_assert(t, "reopenSameSize", File_openStream(
			&filePath, 50 * MS, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err
		)))
			goto clean;
	#endif

	Test_assert(t, "identitySameSize", FileStream_identity(stream, &id3));
	Test_assert(t, "sameSizeBytes", id3.bytes == 16);
	Test_assert(t, "sameSizeFile", id3.file == id.file && id3.device == id.device);
	Test_assert(t, "sameSizeTimesMoved",
		id3.modified > id.modified && id3.changed > id.changed &&
		id3.changed >= id3.modified - (1 * MS)
	);

	//Different-size rewrite in place (File_write truncates): bytes move, file stays
	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		//The read handle shares read only, so Windows refuses a write while the stream is open: reopen around it
		RefPtr_dec(&stream);
	#endif

	writeBuf = Buffer_createRefConst((const U8*) "ident C", 7);
	if(!Test_assert(t, "rewriteDiffSize", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, NULL, &t->err)))
		goto clean;
	Buffer_free(&writeBuf, alloc);

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		if(!Test_assert(t, "reopenDiffSize", File_openStream(
			&filePath, 50 * MS, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err
		)))
			goto clean;
	#endif

	Test_assert(t, "identityDiffSize", FileStream_identity(stream, &id4));
	Test_assert(t, "diffSizeBytes", id4.bytes == 7 && id4.bytes != id3.bytes);
	Test_assert(t, "diffSizeFile", id4.file == id.file);

	//Rename the open file's own path: the directory entry moves, the file's mtime stays, its
	//ctime moves. The still-open stream must report the same file with changed moved on
	//(an identity that computed changed as modified would fail the last row)

	#if _PLATFORM_TYPE != PLATFORM_WINDOWS
		//Windows refuses to rename a file that is open (share mode); the rows above cover it there

		FileIdentity idMoved = (FileIdentity) { 0 };
		CharString movedName = CharString_createRefCStrConst("identity_moved.bin");    //File_rename takes a base name

		Thread_sleep(20 * MS);

		if(!Test_assert(t, "renameOwnPath", File_rename(&filePath, &movedName, 50 * MS, alloc, &t->err)))
			goto clean;

		Test_assert(t, "identityAfterOwnRename", FileStream_identity(stream, &idMoved));
		Test_assert(t, "ownRenameSameFile", idMoved.file == id4.file && idMoved.device == id4.device && idMoved.bytes == 7);
		Test_assert(t, "ownRenameModifiedKept", idMoved.modified == id4.modified);
		Test_assert(t, "ownRenameChangedMoved", idMoved.changed > id4.changed);
	#endif

	//Replacement by rename: the path now points at another file
	if(!Test_assert(t, "addOther", File_add(&otherPath, EFileType_File, false, alloc, &t->err)))
		goto clean;

	writeBuf = Buffer_createRefConst((const U8*) "other D!0123456789abcdef", 24);
	if(!Test_assert(t, "writeOther", File_write(&writeBuf, &otherPath, 0, 0, 50 * MS, false, NULL, &t->err)))
		goto clean;
	Buffer_free(&writeBuf, alloc);

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		//A read handle shares read only: Windows refuses to replace a file that is open.
		//Release the old stream; "the open stream keeps its file" is covered on Unix below.
		RefPtr_dec(&stream);
	#endif

	if(!Test_assert(t, "renameOver", File_rename(&otherPath, &targetName, 50 * MS, alloc, &t->err)))
		goto clean;

	#if _PLATFORM_TYPE != PLATFORM_WINDOWS
		//The open stream keeps reporting the file it opened, not whatever took its path
		FileIdentity after = (FileIdentity) { 0 };
		Test_assert(t, "openStreamUnaffected",
			FileStream_identity(stream, &after) && after.file == id4.file && after.bytes == 7
		);
	#endif

	const Bool opened2 = File_openStream(&filePath, 50 * MS, EFileOpenType_Read, false, NULL, NULL, &stream2, &t->err);

	if(!Test_assert(t, "openStream2", opened2))
		goto clean;

	Test_assert(t, "identityAfterReplace", FileStream_identity(stream2, &id5));
	Test_assert(t, "replaceNewFileIndex", id5.file != id4.file);
	Test_assert(t, "replaceBytes", id5.bytes == 24);
	Test_assert(t, "replaceDevice", id5.device == id.device);

	//Refusals: a NULL stream, a NULL identity, and a stream that is not a file stream
	//leave the identity untouched

	FileIdentity probe = (FileIdentity) { .bytes = 1, .device = 2, .file = 3, .modified = 4, .changed = 5, .strongChange = 6 };

	Test_assert(t, "refuseNullStream", !FileStream_identity(NULL, &probe));
	Test_assert(t, "probeUntouchedNullStream",
		probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
		probe.modified == 4 && probe.changed == 5 && probe.strongChange == 6
	);

	Test_assert(t, "refuseNullIdentity", !FileStream_identity(stream2, NULL));

	Test_assert(t, "createMemStream", MemoryStream_create(
		0, EMemoryStreamFlags_None, &Platform_instance->types.memoryStream, &memStream, &t->err
	));

	Test_assert(t, "refuseMemoryStream", !FileStream_identity(memStream, &probe));
	Test_assert(t, "probeUntouchedMemoryStream",
		probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
		probe.modified == 4 && probe.changed == 5 && probe.strongChange == 6
	);

	//A file stream whose handle was never assigned refuses: releasing the stream's only handle ref
	//takes it to zero, which closes the fd and clears the pointer (no leak)

	const Bool openedNoHandle = File_open(&filePath, 50 * MS, EFileOpenType_Read, false, NULL, &handleNoHandle, &t->err);

	if(!Test_assert(t, "openForNoHandle", openedNoHandle))
		goto clean;

	const Bool streamNoHandleOk = FileHandle_openStream(&handleNoHandle, NULL, &streamNoHandle, &t->err);

	if(!Test_assert(t, "streamForNoHandle", streamNoHandleOk))
		goto clean;

	FileStream *fsNoHandle = RefPtr_data(streamNoHandle, FileStream);

	RefPtr_dec(&fsNoHandle->handle);    //The only ref: the fd closes and the pointer clears

	Test_assert(t, "refuseNullHandle", !FileStream_identity(streamNoHandle, &probe));
	Test_assert(t, "probeUntouchedNullHandle",
		probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
		probe.modified == 4 && probe.changed == 5 && probe.strongChange == 6
	);

	RefPtr_dec(&streamNoHandle);

	//A handle that is not open (ext NULL) refuses too: File_open, then ext cleared before the
	//stream takes the handle over. The generic layer reads ext NULL as "not open". The real ext goes
	//back before the stream is released, so the close still closes the file

	const Bool openedNullExt = File_open(&filePath, 50 * MS, EFileOpenType_Read, false, NULL, &handleNullExt, &t->err);

	if(!Test_assert(t, "openForNullExt", openedNullExt))
		goto clean;

	FileHandle *nullExtHandle = RefPtr_data(handleNullExt, FileHandle);
	void *nullExtSaved = nullExtHandle->ext;

	nullExtHandle->ext = NULL;

	const Bool streamNullExtOk = FileHandle_openStream(&handleNullExt, NULL, &streamNullExt, &t->err);

	if(!Test_assert(t, "streamForNullExt", streamNullExtOk)) {
		nullExtHandle->ext = nullExtSaved;
		goto clean;
	}

	Test_assert(t, "refuseNullExt", !FileStream_identity(streamNullExt, &probe));
	Test_assert(t, "probeUntouchedNullExt",
		probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
		probe.modified == 4 && probe.changed == 5 && probe.strongChange == 6
	);

	nullExtHandle->ext = nullExtSaved;
	RefPtr_dec(&streamNullExt);

clean:
	RefPtr_dec(&memStream);
	RefPtr_dec(&streamNullExt);
	RefPtr_dec(&streamNoHandle);
	RefPtr_dec(&handleNullExt);
	RefPtr_dec(&handleNoHandle);
	RefPtr_dec(&stream2);
	RefPtr_dec(&stream);
	Buffer_free(&writeBuf, alloc);
	File_remove(&dir, 50 * MS, alloc, NULL);
}

// -- 5. File (virtual) ---------------------------------------------------------

static void Test_platformsFileVirtual(Test *t) {

	Test_setModule(t, "File/Virtual");

	Error err = Error_none();
	const Allocator *alloc = Platform_instance->alloc;

	CharString secPath   = CharString_createRefCStrConst(vSection);
	CharString helloPath = CharString_createRefCStrConst(vFileHello);
	CharString subPath   = CharString_createRefCStrConst(vFileSub);

	Buffer readBuf = Buffer_createNull();
	FileInfo info  = (FileInfo) { 0 };

	const RefPtrType memStreamType = MemoryStream_makeType(alloc);
	RefPtrType fhType = FileHandle_makeType(alloc);

	//The section is embedded into the binary by CMake; load it.
	//(MemoryStream and EncStream RefPtrTypes are needed; obtain from platform)
	//For the test we pass NULL encryption key (test data is unencrypted).
	Test_assert(t, "loadVirtual", File_loadVirtual(&secPath, &memStreamType, NULL, NULL, alloc, &err));

	Test_assert(t, "isLoaded", File_isVirtualLoaded(&secPath, alloc, &err));

	//has
	Test_assert(t, "hasHello", File_has(&helloPath, alloc));
	Test_assert(t, "hasSub",   File_has(&subPath,   alloc));

	//getInfo on a virtual file
	Test_assert(t, "getInfoHello", File_getInfo(&helloPath, &info, alloc, &err));
	Test_assert(t, "infoIsFile",   info.type == EFileType_File);
	Test_assert(t, "infoSizePos",  info.fileSize > 0);
	FileInfo_free(&info, alloc);

	//getInfo on virtual folder
	Test_assert(t, "getInfoSection", File_getInfo(&secPath, &info, alloc, &err));
	Test_assert(t, "infoIsFolder",   info.type == EFileType_Folder);
	FileInfo_free(&info, alloc);

	//read hello.txt
	
	//Virtual reads use File_read which dispatches to File_readVirtual internally
	Test_assert(t, "readHello", File_read(&helloPath, 50 * MS, 0, 0, &fhType, &readBuf, &err));
	Test_assert(t, "readNonEmpty", Buffer_length(readBuf) > 0);
	//Content must contain "Hello"
	CharString content = CharString_createRefSizedConst((const C8*) readBuf.ptr, Buffer_length(readBuf), false);

	const CharString hello = CharString_createRefCStrConst("Hello");
	Test_assert(t, "helloContent", CharString_containsStringSensitive(&content, &hello, 0, 0));
	Buffer_free(&readBuf, alloc);

	//foreach
	U64 count = 0;
	Test_assert(t, "queryVirtualCount", File_queryFileObjectCountAll(&secPath, true, &count, alloc, &err));
	Test_assert(t, "atLeast2", count >= 2);   // hello.txt + sub/world.txt

	//unload
	Test_assert(t, "unload", File_unloadVirtual(&secPath, alloc, &err));
	Test_assert(t, "notLoaded", !File_isVirtualLoaded(&secPath, alloc, NULL));

	goto clean;

clean:
	Buffer_free(&readBuf, alloc);
	FileInfo_free(&info, alloc);
	File_unloadVirtual(&secPath, alloc, NULL);
}

// -- 5b. Virtual - foreach hands back paths that are valid inputs ----------------------------------

//The contract documented above File_foreach: every path a callback receives is fully qualified and can be
// fed straight back into another File_* call.
//It is worth its own test because it broke once already, and it breaks silently: every in-tree consumer cuts
// a known prefix off the reported path, so a regression corrupts packaged archive names instead of erroring.

typedef struct ForeachRoundTrip {
	Test *t;
	U64 files, folders, badPrefix, unreadable, wrongSize;
} ForeachRoundTrip;

static Bool Test_foreachRoundTripCallback(const FileInfo *info, void *userData, const Allocator *alloc, Error *e_rr) {

	(void) e_rr;

	ForeachRoundTrip *ctx = (ForeachRoundTrip*) userData;

	if(info->type == EFileType_Folder)
		++ctx->folders;

	else ++ctx->files;

	//Fully qualified means // followed by the section for a virtual entry, and an absolute path otherwise.
	//A third slash would mean the section got joined onto an already prefixed path.
	//Either way the check has to keep going afterwards, since the read back below is the actual point.

	if(File_isVirtual(info->path)) {

		if(CharString_getAt(info->path, 2) == '/')
			++ctx->badPrefix;
	}

	else if(!CharString_length(info->path) || CharString_getAt(info->path, 0) == '.')
		++ctx->badPrefix;

	//The load bearing half: hand the reported path straight back to the file api.
	//getInfo has to agree it exists, and for a file the read has to produce exactly the size foreach reported.

	FileInfo again = (FileInfo) { 0 };

	if(!File_getInfo(&info->path, &again, alloc, NULL)) {
		++ctx->unreadable;
		return true;
	}

	if(again.type != info->type || again.fileSize != info->fileSize)
		++ctx->wrongSize;

	FileInfo_free(&again, alloc);

	if(info->type == EFileType_Folder)
		return true;

	Buffer buf = Buffer_createNull();
	RefPtrType fhType = FileHandle_makeType(alloc);

	if(!File_read(&info->path, 50 * MS, 0, 0, &fhType, &buf, NULL))
		++ctx->unreadable;

	else if(Buffer_length(buf) != info->fileSize)
		++ctx->wrongSize;

	Buffer_free(&buf, alloc);
	return true;
}

static void Test_virtualForeachRoundTrip(Test *t) {

	Test_setModule(t, "File/ForeachRoundTrip");

	const Allocator *alloc = Platform_instance->alloc;
	const RefPtrType memStreamType = MemoryStream_makeType(alloc);

	CharString secPath = CharString_createRefCStrConst(vSection);

	if(!Test_assert(t, "loadVirtual", File_loadVirtual(&secPath, &memStreamType, NULL, NULL, alloc, &t->err)))
		return;

	ForeachRoundTrip ctx = (ForeachRoundTrip) { .t = t };

	Test_assert(t, "foreachOk", File_foreach(
		&secPath, !Platform_instance->useWorkingDir, Test_foreachRoundTripCallback, &ctx, true, alloc, &t->err
	));

	Test_assert(t, "sawFiles",       ctx.files >= 2);            //hello.txt and sub/world.txt
	Test_assert(t, "allPrefixed",    !ctx.badPrefix);
	Test_assert(t, "allReadBack",    !ctx.unreadable);
	Test_assert(t, "sizesAgree",     !ctx.wrongSize);

	File_unloadVirtual(&secPath, alloc, NULL);

	//The same guarantee for physical paths, which report absolute rather than //-prefixed.
	//This builds its own two entry directory rather than walking the working directory,
	// since whatever happens to be lying there on a runner would make the read back assertions flaky.

	ForeachRoundTrip phys = (ForeachRoundTrip) { .t = t };

	CharString physDir  = CharString_createRefCStrConst("platform_foreach_tmp");
	CharString physFile = CharString_createRefCStrConst("platform_foreach_tmp/entry.bin");
	CharString physSub  = CharString_createRefCStrConst("platform_foreach_tmp/sub");

	RefPtrType fhType = FileHandle_makeType(alloc);
	Buffer payload = Buffer_createRefConst("foreach", 7);

	File_remove(&physDir, 50 * MS, alloc, NULL);

	if (
		Test_assert(t, "physAddDir",  File_add(&physDir,  EFileType_Folder, false, alloc, &t->err)) &&
		Test_assert(t, "physAddSub",  File_add(&physSub,  EFileType_Folder, false, alloc, &t->err)) &&
		Test_assert(t, "physAddFile", File_add(&physFile, EFileType_File,   false, alloc, &t->err)) &&
		Test_assert(t, "physWrite",   File_write(&payload, &physFile, 0, 0, 50 * MS, false, &fhType, &t->err))
	) {
		Test_assert(t, "physForeach", File_foreach(
			&physDir, !Platform_instance->useWorkingDir, Test_foreachRoundTripCallback, &phys, true, alloc, &t->err
		));

		Test_assert(t, "physSawBoth",       phys.files >= 1 && phys.folders >= 1);
		Test_assert(t, "physicalAbsolute",  !phys.badPrefix);
		Test_assert(t, "physicalReadBack",  !phys.unreadable);
		Test_assert(t, "physicalSizes",     !phys.wrongSize);
	}

	File_remove(&physDir, 50 * MS, alloc, NULL);
}

// -- 5a. Virtual - Double load, operations on root, library or section  ----------------------------

static void Test_virtualEdgeCases(Test *t) {

	Test_setModule(t, "Virtual/EdgeCases");

	const RefPtrType memStreamType = MemoryStream_makeType(t->alloc);
	CharString vRoot   = CharString_createRefCStrConst("//.");
	CharString libRoot = CharString_createRefCStrConst(vLibrary);
	CharString sec     = CharString_createRefCStrConst(vSection);
	CharString child   = CharString_createRefCStrConst(vFileHello);

	//1. Load at section level (baseline)
	Test_assert(t, "loadSec", File_loadVirtual(&sec, &memStreamType, NULL, NULL, t->alloc, &t->err));
	Test_assert(t, "secLoaded", File_isVirtualLoaded(&sec, t->alloc, NULL));
	Test_assert(t, "childExists", File_hasFile(&child, t->alloc));

	//2. Unload section, then load at library level
	Test_assert(t, "unloadSec", File_unloadVirtual(&sec, t->alloc, NULL));
	Test_assert(t, "secGone", !File_isVirtualLoaded(&sec, t->alloc, NULL));

	Test_assert(t, "loadLib", File_loadVirtual(&libRoot, &memStreamType, NULL, NULL, t->alloc, &t->err));
	Test_assert(t, "libLoaded", File_isVirtualLoaded(&libRoot, t->alloc, NULL));

	//Library load should expose all children
	Test_assert(t, "childViaLib", File_hasFile(&child, t->alloc));

	//3. Unload library level -> should cascade to children
	Test_assert(t, "unloadLib", File_unloadVirtual(&libRoot, t->alloc, NULL));
	Test_assert(t, "libGone", !File_isVirtualLoaded(&libRoot, t->alloc, NULL));
	Test_assert(t, "childGoneAfterLibUnload", !File_has(&child, t->alloc));
	Test_assert(t, "secGoneAfterLibUnload", !File_has(&sec, t->alloc));

	//4. Load at virtual root level (if supported)
	Test_assert(t, "loadRoot", File_loadVirtual(&vRoot, &memStreamType, NULL, NULL, t->alloc, &t->err));
	Test_assert(t, "rootLoaded", File_isVirtualLoaded(&vRoot, t->alloc, NULL));

	//Root load should expose all library namespaces
	Test_assert(t, "libVisibleFromRoot", File_hasFolder(&libRoot, t->alloc));
	Test_assert(t, "childFromRoot", File_hasFile(&child, t->alloc));

	//Unload root -> should clear everything

	Test_assert(t, "unloadRoot", File_unloadVirtual(&vRoot, t->alloc, NULL));
	Test_assert(t, "rootGone", !File_isVirtualLoaded(&vRoot, t->alloc, NULL));
	Test_assert(t, "libGoneAfterRootUnload", !File_has(&libRoot, t->alloc));
	Test_assert(t, "childGoneAfterRootUnload", !File_has(&child, t->alloc));

	//5. Final state: root always exists, nothing leaked
	Test_assert(t, "rootAlwaysExists", File_hasFolder(&vRoot, t->alloc));
	U64 count = 0;
	Test_assert(t, "rootEmpty", File_queryFileObjectCountAll(&vRoot, true, &count, t->alloc, &t->err) && count == 0);
}

// -- 5d. Virtual - section names compare case folded, whatever their byte length -------------------

//U+017F (long s, 2 bytes) folds onto s, so "te<U+017F>tdata" names the testdata section with a different byte count.
//The sub path has to be cut where the match ends rather than where the section name ends.

static const char *vFoldedFileHello = "//" _OXC3_TEST_VFS_TARGET "/te\xC5\xBF" "tdata/hello.txt";
static const char *vFoldedFolderSub = "//" _OXC3_TEST_VFS_TARGET "/te\xC5\xBF" "tdata/sub";
static const char *vFoldedAccess    = "//acce\xC5\xBF\xC5\xBF" "/x";
static const char *vPlainAccess     = "//access/x";

static Bool Test_foldedCountCallback(const FileInfo *info, void *userData, const Allocator *alloc, Error *e_rr) {
	(void) info; (void) alloc; (void) e_rr;
	++*(U64*) userData;
	return true;
}

//Not in a public header: the leftover of the cut is the only place the sub path's exact bytes show, since the archive lookup
// tolerates a leading slash.

Bool File_resolveVirtual(
	const CharString *loc, CharString *subPath, const VirtualSection **section, const Allocator *alloc, Error *e_rr
);

static void Test_virtualFoldedSection(Test *t) {

	Test_setModule(t, "Virtual/FoldedSection");

	const Allocator *alloc = Platform_instance->alloc;
	const RefPtrType memStreamType = MemoryStream_makeType(alloc);
	RefPtrType fhType = FileHandle_makeType(alloc);

	CharString secPath    = CharString_createRefCStrConst(vSection);
	CharString helloPlain = CharString_createRefCStrConst(vFileHello);
	CharString helloFold  = CharString_createRefCStrConst(vFoldedFileHello);
	CharString subPlain   = CharString_createRefCStrConst("//" _OXC3_TEST_VFS_TARGET "/testdata/sub");
	CharString subFold    = CharString_createRefCStrConst(vFoldedFolderSub);
	Buffer plain = Buffer_createNull(), folded = Buffer_createNull();

	if(!Test_assert(t, "loadVirtual", File_loadVirtual(&secPath, &memStreamType, NULL, NULL, alloc, &t->err)))
		return;

	Test_assert(t, "hasFolded", File_has(&helloFold, alloc));

	//The sub path is exactly what follows the section, in the caller's bytes

	{
		const CharString locFold = CharString_createRefCStrConst(vFoldedFileHello + 2);
		const CharString expected = CharString_createRefCStrConst("hello.txt");

		CharString subOut = CharString_createNull();
		const VirtualSection *sectionOut = NULL;

		const ELockAcquire acq = SpinLock_lock(&Platform_instance->virtualSectionsLock, U64_MAX);

		const Bool resolved = acq >= ELockAcquire_Success &&
			File_resolveVirtual(&locFold, &subOut, &sectionOut, alloc, &t->err);

		if(acq >= ELockAcquire_Success)
			SpinLock_unlock(&Platform_instance->virtualSectionsLock);

		Test_assert(t, "resolveFolded", resolved && sectionOut);
		Test_assert(t, "subPathExact", CharString_equalsStringSensitive(&subOut, &expected));
		CharString_free(&subOut, alloc);
	}

	if (
		Test_assert(t, "readPlain",  File_read(&helloPlain, 50 * MS, 0, 0, &fhType, &plain,  &t->err)) &&
		Test_assert(t, "readFolded", File_read(&helloFold,  50 * MS, 0, 0, &fhType, &folded, &t->err))
	)
		Test_assert(t, "sameBytes", Buffer_length(plain) && Buffer_eq(plain, folded));

	Buffer_free(&plain, alloc);
	Buffer_free(&folded, alloc);

	U64 plainCount = 0, foldedCount = 0;

	Test_assert(t, "foreachPlain", File_foreach(
		&subPlain, !Platform_instance->useWorkingDir, Test_foldedCountCallback, &plainCount, true, alloc, &t->err
	));

	Test_assert(t, "foreachFolded", File_foreach(
		&subFold, !Platform_instance->useWorkingDir, Test_foldedCountCallback, &foldedCount, true, alloc, &t->err
	));

	Test_assert(t, "sameEntries", plainCount && plainCount == foldedCount);

	File_unloadVirtual(&secPath, alloc, NULL);

	//The //access/ prefix is a protocol token: it only matches byte for byte (ASCII case aside).
	//The folded spelling is an ordinary virtual path that doesn't exist.

	CharString plainAccess  = CharString_createRefCStrConst(vPlainAccess);
	CharString foldedAccess = CharString_createRefCStrConst(vFoldedAccess);

	Error err = Error_none();
	Test_assert(t, "accessRefused", !File_read(&plainAccess, 50 * MS, 0, 0, &fhType, &plain, &err));
	Test_assert(t, "accessUnimplemented", err.genericError == EGenericError_Unimplemented);

	err = Error_none();
	Test_assert(t, "foldedAccessRefused", !File_read(&foldedAccess, 50 * MS, 0, 0, &fhType, &plain, &err));
	Test_assert(t, "foldedAccessNotFound", err.genericError == EGenericError_NotFound);
}

// -- 5c. Virtual - the platform's stream type and allocator ----------------------------------------

//Counts the allocations a caller's allocator still holds, to show that a mount keeps none of them.

typedef struct VirtualCountingAllocator {
	const Allocator *inner;
	I64 live;
} VirtualCountingAllocator;

static Bool VirtualCountingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	VirtualCountingAllocator *counting = (VirtualCountingAllocator*) allocator;

	if(!counting->inner->alloc(counting->inner->ptr, length, output, e_rr))
		return false;

	++counting->live;
	return true;
}

static void VirtualCountingAllocator_free(void *allocator, Buffer buf) {
	VirtualCountingAllocator *counting = (VirtualCountingAllocator*) allocator;
	--counting->live;
	counting->inner->free(counting->inner->ptr, buf);
}

//Whether the loaded section keeps the entry in a stream of the platform's type rather than in a copy.

static Bool Test_virtualKeepsPlatformStream(const C8 *sectionPath, const C8 *entry) {

	const CharString path = CharString_createRefCStrConst(sectionPath + 2);        //Sections are stored without the //
	const CharString name = CharString_createRefCStrConst(entry);
	Bool keeps = false;

	const ELockAcquire acq = SpinLock_lock(&Platform_instance->virtualSectionsLock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return false;

	for(U64 i = 0; i < Platform_instance->virtualSections.length; ++i) {

		const VirtualSection *section = Platform_instance->virtualSections.ptr + i;

		if(!section->loadedAndId || !CharString_equalsStringInsensitive(&section->path, &path))
			continue;

		const CAFile *caFile = &Platform_instance->archives.ptr[section->loadedAndId << 1 >> 1];

		U64 streamOff = U64_MAX;
		StreamRef *stream = CAFile_getDataStream(caFile, CAFile_resolve(caFile, name), &streamOff);

		keeps = stream && stream->refPtrType == &Platform_instance->types.memoryStream;
		RefPtr_dec(&stream);
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Platform_instance->virtualSectionsLock);

	return keeps;
}

//NULL stream types mount with the platform's, which outlive the stream an entry above the medium size stays in.
//Only the memory stream's can be seen: the build packages every section without a key, so none is encrypted.
//The mount is the platform's, so the caller's allocator gives it nothing and frees nothing of it.
//large.txt is "0123456789abcdef" 10240 times (oxc3_add_large_test_data in src/platforms/test/large_test_data.cmake).

static void Test_virtualPlatformOwned(Test *t) {

	Test_setModule(t, "Virtual/PlatformOwned");

	VirtualCountingAllocator counting = (VirtualCountingAllocator) { .inner = t->alloc };

	const Allocator countingAlloc = (Allocator) {
		.ptr = &counting, .alloc = VirtualCountingAllocator_alloc, .free = VirtualCountingAllocator_free
	};

	CharString secPath   = CharString_createRefCStrConst(vLargeSection);
	CharString largePath = CharString_createRefCStrConst(vFileLarge);

	const C8 *digits = "0123456789abcdef";
	const U64 largeSize = 10240 * 16;

	RefPtrType fhType = FileHandle_makeType(t->alloc);
	Buffer readBuf = Buffer_createNull();

	if(!Test_assert(t, "loadNullType", File_loadVirtual(&secPath, NULL, NULL, NULL, &countingAlloc, &t->err)))
		return;

	Test_assert(t, "loadKeepsNoCallerMemory", counting.live == 0);
	Test_assert(t, "keepsPlatformStream", Test_virtualKeepsPlatformStream(vLargeSection, "large.txt"));

	//Read back through that stream, after the call that made it returned

	if(Test_assert(t, "readLarge", File_read(&largePath, 50 * MS, 0, 0, &fhType, &readBuf, &t->err))) {

		Bool matches = Buffer_length(readBuf) == largeSize;

		for(U64 i = 0; matches && i < largeSize; ++i)
			matches = readBuf.ptr[i] == (U8) digits[i & 15];

		Test_assert(t, "largeContent", matches);
	}

	Buffer_free(&readBuf, t->alloc);

	Test_assert(t, "unload", File_unloadVirtual(&secPath, &countingAlloc, &t->err));
	Test_assert(t, "unloadFreesNoCallerMemory", counting.live == 0);
	Test_assert(t, "unloaded", !File_isVirtualLoaded(&secPath, t->alloc, NULL));
}

// -- 6. DynamicLibrary ---------------------------------------------------------

static void Test_dynamicLibrary(Test *t) {

	(void) t;

#ifdef SUPPORTS_DYNAMIC_LINKING

	Test_setModule(t, "DynamicLibrary");

	Error err = Error_none();

	//isValidPath: empty string should be invalid
	CharString empty = CharString_createRefCStrConst("");
	Test_assert(t, "emptyInvalid", !DynamicLibrary_isValidPath(empty));

	//A totally bogus path
	CharString bogus = CharString_createRefCStrConst("not_a_real_library_xyz");
	Test_assert(t, "bogusInvalid", !DynamicLibrary_isValidPath(bogus));

	//Load the dummy library we've generated

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		CharString rtLib = CharString_createRefCStrConst("OxC3_platforms_interface_dylib_test.dll");
	#elif _PLATFORM_TYPE == PLATFORM_OSX
		CharString rtLib = CharString_createRefCStrConst("libOxC3_platforms_interface_dylib_test.dylib");
	#else
		CharString rtLib = CharString_createRefCStrConst("libOxC3_platforms_interface_dylib_test.so");
	#endif

	DynamicLibrary dl = NULL;

	//Android puts an apk's native libraries in a loader-managed directory, not the app data dir that
	//isAppDir resolves against, so a bare name (which the linker resolves against it) is the way in.

	#if _PLATFORM_TYPE == PLATFORM_ANDROID
		Test_assert(t, "load", DynamicLibrary_loadSystem(rtLib, &dl, &err));
	#else
		Test_assert(t, "load", DynamicLibrary_load(rtLib, true, &dl, &err));
	#endif

	Test_assert(t, "nonNull", dl != NULL);

	//Load a known symbol that exists in all C runtimes
	void *sym0 = NULL, *sym1 = NULL, *symFail = NULL;
	CharString symName0 = CharString_createRefCStrConst("Test_foo");
	CharString symName1 = CharString_createRefCStrConst("Test_bar");
	CharString symNameFail = CharString_createRefCStrConst("Test_foobar");

	Test_assert(t, "loadSymbol0", DynamicLibrary_loadSymbol(dl, symName0, &sym0, &err));
	Test_assert(t, "loadSymbol1", DynamicLibrary_loadSymbol(dl, symName1, &sym1, &err));
	Test_assert(t, "loadSymbolFail", !DynamicLibrary_loadSymbol(dl, symNameFail, &symFail, NULL));
	Test_assert(t, "symNonNull0", sym0 != NULL);
	Test_assert(t, "symNonNull1", sym1 != NULL);
	Test_assert(t, "symNullFail", symFail == NULL);

	DynamicLibrary_free(dl);

	//Loading a non-existent library should fail gracefully
	DynamicLibrary dl2 = NULL;
	CharString noLib = CharString_createRefCStrConst("does_not_exist_oxc3_test.dll");
	Test_assert(t, "loadFails", !DynamicLibrary_load(noLib, false, &dl2, NULL));
	Test_assert(t, "dl2Null", dl2 == NULL);

#endif
}

// -- 7. EResolution helpers ---------------------------------------------------

static void Test_resolution(Test *t) {

	Test_setModule(t, "EResolution");

	//get -> create round-trip for common named resolutions
	typedef struct { EResolution r; I32 w; I32 h; } Case;
	static const Case cases[] = {
		{ EResolution_HD,  1280, 720  },
		{ EResolution_FHD, 1920, 1080 },
		{ EResolution_QHD, 2560, 1440 },
		{ EResolution_UHD, 3840, 2160 },
	};

	for (U32 i = 0; i < 4; ++i) {
		I32x2 v = EResolution_get(cases[i].r);
		Test_assert(t, "getW", I32x2_x(v) == cases[i].w);
		Test_assert(t, "getH", I32x2_y(v) == cases[i].h);

		EResolution back = EResolution_create(v);
		Test_assert(t, "roundtrip", back == cases[i].r);
	}

	//Undefined round-trips to Undefined
	I32x2 zero = I32x2_zero;

	//0x0 is not a named resolution but create should not crash
	//(it may return Undefined or EResolution_create(0,0), just must not crash)
	(void) EResolution_create(zero);

	//Out-of-range (> U16_MAX) must return Undefined
	I32x2 huge = I32x2_create2(70000, 70000);
	Test_assert(t, "oobUndefined", EResolution_create(huge) == EResolution_Undefined);
}

// -- 8. Window null-guard + terminate edge cases ------------------------------

static void Test_windowNullguards(Test *t) {

	Test_setModule(t, "Window/NullGuards");

	//All helpers must return false/0 on NULL without crashing
	Test_assert(t, "isMinNull",         !Window_isMinimized(NULL));
	Test_assert(t, "isFocNull",         !Window_isFocussed(NULL));
	Test_assert(t, "isFSNull",          !Window_isFullScreen(NULL));
	Test_assert(t, "allowFSNull",       !Window_doesAllowFullScreen(NULL));
	Test_assert(t, "terminateNull",     !Window_terminate(NULL));

	//WindowManager_isAccessible on NULL
	Test_assert(t, "mgrNullFalse",      !WindowManager_isAccessible(NULL));

	//InputDevice helpers on NULL
	Test_assert(t, "idHandlesNull",     InputDevice_getHandles(NULL) == 0);
	Test_assert(t, "idIsAxisNull",      !InputDevice_isAxis(NULL, 0));
	Test_assert(t, "idIsButtonNull",    !InputDevice_isButton(NULL, 0));
	Test_assert(t, "idGetStateNull",    InputDevice_getState(NULL, 0) == EInputState_Up);
	Test_assert(t, "idGetAxisNull",     InputDevice_getCurrentAxis(NULL, 0) == 0.f);
	Test_assert(t, "idGetPrevAxisNull", InputDevice_getPreviousAxis(NULL, 0) == 0.f);
	Test_assert(t, "idDeadZoneNull",    InputDevice_getDeadZone(NULL, 0) == 0.f);
	Test_assert(t, "idHasFlagNull",     !InputDevice_hasFlag(NULL, 0));
	Test_assert(t, "idSetFlagNull",     !InputDevice_setFlag(NULL, 0));
	Test_assert(t, "idResetFlagNull",   !InputDevice_resetFlag(NULL, 0));
}

// -- 8. Platform allocator alignment ------------------------------------------

//OxC3's widest type, I32x4, is alignas(16) on every SIMD backend,
// so anything the platform allocator returns has to be able to hold one.
//malloc only promises alignof(max_align_t), which is 16 on the x64/arm64 ABIs but 8 on wasm:
// web therefore has to align explicitly (see platforms/unix/uplatform.c).
//Without this, every heap I32x4 is under-aligned and AES-GCM rejects its own target/AAD buffers.

//Web keeps stack trace text in a small recycled ring and marks each capture with the generation that
//owned its slot, so a trace read after the ring has moved on reports itself as gone instead of printing
//an unrelated stack (see types/base/platforms/unix/uerror.c).
//The tracked allocator captures one per allocation and prints them at shutdown, which is exactly the
//case that outlives the ring, so the detection is what keeps that report honest rather than confident
//and wrong.

#if _PLATFORM_TYPE == PLATFORM_WEB

	static void Test_webStackTraceGeneration(Test *t) {

		Test_setModule(t, "Platform/StackTrace");

		StackTrace first = { 0 };
		Error_captureStackTrace(first, STACKTRACE_SIZE, 0);

		Test_assert(t, "captured a frame", first[0] && first[1]);
		Test_assert(t, "fresh trace is live", Error_webStackTraceIsLive((const void *const *) first));

		//Comfortably more than the ring holds, so this keeps testing recycling if the ring is resized.

		for(U64 i = 0; i < 256; ++i) {
			StackTrace churn = { 0 };
			Error_captureStackTrace(churn, STACKTRACE_SIZE, 0);
		}

		Test_assert(t, "recycled trace reports expired", !Error_webStackTraceIsLive((const void *const *) first));

		//A zeroed array is "no trace", not slot 0.

		StackTrace empty = { 0 };
		Test_assert(t, "empty trace is not live", !Error_webStackTraceIsLive((const void *const *) empty));
	}

#endif

//OxC3 only reads the environment, so the test writes it through the OS: SetEnvironmentVariableW is the block
// Platform_getEnv reads on Windows, and a NULL value removes the variable.
//Not static: the C++ wrapper's test in test_platforms_hpp.cpp sets its variables through it too.

Bool Test_setEnv(const Test *t, const C8 *name, const C8 *value) {

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		ListU16 nameW = (ListU16) { 0 }, valueW = (ListU16) { 0 };
		Bool ok = CharString_toUTF16(CharString_createRefCStrConst(name), t->alloc, &nameW, NULL);

		if(ok && value)
			ok = CharString_toUTF16(CharString_createRefCStrConst(value), t->alloc, &valueW, NULL);

		ok = ok && SetEnvironmentVariableW((const wchar_t*) nameW.ptr, value ? (const wchar_t*) valueW.ptr : NULL);

		ListU16_free(&nameW, t->alloc);
		ListU16_free(&valueW, t->alloc);
		return ok;

	#else
		(void) t;
		return value ? !setenv(name, value, 1) : !unsetenv(name);
	#endif
}

static Bool Test_envEquals(Test *t, const C8 *name, const C8 *expected) {

	CharString value = CharString_createNull();
	Bool ok = Platform_getEnv(CharString_createRefCStrConst(name), t->alloc, &value, NULL);

	if(ok)
		ok = expected ? value.ptr && CharString_equalsCStringSensitive(&value, expected) : !value.ptr;

	CharString_free(&value, t->alloc);
	return ok;
}

static void Test_platformEnv(Test *t) {

	Test_setModule(t, "Environment");

	const C8 *name = "OXC3_TEST_ENV";
	const CharString nameStr = CharString_createRefCStrConst(name);

	Test_assert(t, "unset reads null", Test_setEnv(t, name, NULL) && Test_envEquals(t, name, NULL));
	Test_assert(t, "ascii", Test_setEnv(t, name, "hello") && Test_envEquals(t, name, "hello"));

	//Two byte, three byte and four byte UTF-8, the last one a surrogate pair on the Windows side.

	const C8 *utf8 = "h\xC3\xA9llo \xE2\x9C\x93 \xF0\x9F\x8C\x8D";
	Test_assert(t, "utf8 round trip", Test_setEnv(t, name, utf8) && Test_envEquals(t, name, utf8));

	//Longer than any first guess a backend could size for.

	C8 longValue[4097];

	for(U64 i = 0; i < sizeof(longValue) - 1; ++i)
		longValue[i] = (C8) ('a' + i % 26);

	longValue[sizeof(longValue) - 1] = '\0';
	Test_assert(t, "long value", Test_setEnv(t, name, longValue) && Test_envEquals(t, name, longValue));

	//Windows cannot hold an empty variable, so the rule is tested where one can exist.

	#if _PLATFORM_TYPE != PLATFORM_WINDOWS
		Test_assert(t, "empty reads null", Test_setEnv(t, name, "") && Test_envEquals(t, name, NULL));
	#endif

	//A name that is a sized ref into a longer string must be looked up by its own length.

	Test_setEnv(t, name, "sized");
	const C8 *padded = "OXC3_TEST_ENVIRONMENT";
	const CharString sizedName = CharString_createRefSizedConst(padded, 13, false);

	CharString value = CharString_createNull();
	Test_assert(
		t, "sized name",
		Platform_getEnv(sizedName, t->alloc, &value, NULL) && value.ptr &&
		CharString_equalsCStringSensitive(&value, "sized")
	);

	CharString_free(&value, t->alloc);

	Test_assert(t, "empty name refused", !Platform_getEnv(CharString_createNull(), t->alloc, &value, NULL));
	Test_assert(
		t, "name with = refused", !Platform_getEnv(CharString_createRefCStrConst("A=B"), t->alloc, &value, NULL)
	);

	Test_assert(
		t, "name with NUL refused",
		!Platform_getEnv(CharString_createRefSizedConst("A\0B", 3, false), t->alloc, &value, NULL)
	);

	Bool has = false;
	Test_assert(t, "has set", Platform_hasEnv(nameStr, t->alloc, &has, NULL) && has);
	Test_assert(t, "has unset", Test_setEnv(t, name, NULL) && Platform_hasEnv(nameStr, t->alloc, &has, NULL) && !has);

	//Unset leaves the caller's default in place.

	Bool b = true;
	U64 u = 7;
	I64 i = -7;
	F64 f = 0.25;

	Test_assert(
		t, "unset keeps defaults",
		Platform_getEnvBool(nameStr, t->alloc, &b, NULL) && b &&
		Platform_getEnvU64(nameStr, t->alloc, &u, NULL) && u == 7 &&
		Platform_getEnvI64(nameStr, t->alloc, &i, NULL) && i == -7 &&
		Platform_getEnvF64(nameStr, t->alloc, &f, NULL) && f == 0.25
	);

	typedef struct EnvCase { const C8 *value; Bool ok; F64 expected; } EnvCase;

	const EnvCase bools[] = {
		{ "1", true, 1 }, { "0", true, 0 }, { "true", true, 1 }, { "FALSE", true, 0 },
		{ "yes", false, 0 }, { "2", false, 0 }, { " 1", false, 0 }
	};

	const EnvCase u64s[] = {
		{ "42", true, 42 }, { "0x2A", true, 42 }, { "010", true, 10 }, { "0", true, 0 },
		{ "0x", false, 0 }, { "-1", false, 0 }, { "12a", false, 0 }, { "1.5", false, 0 }
	};

	const EnvCase i64s[] = {
		{ "-42", true, -42 }, { "42", true, 42 }, { "-", false, 0 }, { "4-2", false, 0 }, { "0x10", false, 0 }
	};

	const EnvCase f64s[] = {
		{ "1.5", true, 1.5 }, { "-2.5", true, -2.5 }, { "3", true, 3 }, { "2.5e3", true, 2500 },
		{ "abc", false, 0 }, { "1.5x", false, 0 }
	};

	Bool allOk = true;

	for(U64 j = 0; j < sizeof(bools) / sizeof(bools[0]); ++j) {
		const Bool expected = bools[j].expected != 0;
		b = !expected;
		const Bool ok = Test_setEnv(t, name, bools[j].value) && Platform_getEnvBool(nameStr, t->alloc, &b, NULL);
		allOk &= ok == bools[j].ok && b == (ok ? expected : !expected);
	}

	Test_assert(t, "bool", allOk);
	allOk = true;

	for(U64 j = 0; j < sizeof(u64s) / sizeof(u64s[0]); ++j) {
		u = 7;
		const Bool ok = Test_setEnv(t, name, u64s[j].value) && Platform_getEnvU64(nameStr, t->alloc, &u, NULL);
		allOk &= ok == u64s[j].ok && (!ok ? u == 7 : u == (U64) u64s[j].expected);
	}

	Test_assert(t, "u64", allOk);
	allOk = true;

	for(U64 j = 0; j < sizeof(i64s) / sizeof(i64s[0]); ++j) {
		i = 7;
		const Bool ok = Test_setEnv(t, name, i64s[j].value) && Platform_getEnvI64(nameStr, t->alloc, &i, NULL);
		allOk &= ok == i64s[j].ok && (!ok ? i == 7 : i == (I64) i64s[j].expected);
	}

	Test_assert(t, "i64", allOk);
	allOk = true;

	for(U64 j = 0; j < sizeof(f64s) / sizeof(f64s[0]); ++j) {
		f = 7;
		const Bool ok = Test_setEnv(t, name, f64s[j].value) && Platform_getEnvF64(nameStr, t->alloc, &f, NULL);
		allOk &= ok == f64s[j].ok && (!ok ? f == 7 : f == f64s[j].expected);
	}

	Test_assert(t, "f64", allOk);

	Test_setEnv(t, name, NULL);
}

//The memory the machine reports.
//Available memory is a part of the installed memory where that is known, and what can still be committed is only a
// number where the system enforces a commit limit.

static void Test_platformMemory(Test *t) {

	Test_setModule(t, "Platform/memory");

	const U64 physical = Platform_getPhysicalRAM();
	const U64 available = Platform_getAvailableRAM();
	const U64 commit = Platform_getAvailableCommit();

	Test_assert(t, "availableWithinPhysical", !physical || available <= physical);

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		Test_assert(t, "commitKnown", commit != 0);
	#else
		Test_assert(t, "commitUnlimited", commit == 0);
	#endif
}

static void Test_allocatorAlignment(Test *t) {

	Test_setModule(t, "Platform/Allocator");

	//Sizes that aren't multiples of 16 are the ones that expose a passthrough malloc

	static const U64 sizes[] = { 1, 3, 8, 13, 17, 24, 31, 33, 64, 100, 129, 1000 };

	Bool allAligned = true;
	Bool allAllocated = true;

	for(U64 i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {

		Buffer buf = Buffer_createNull();

		if(!Buffer_createUninitializedBytes(sizes[i], t->alloc, &buf, NULL)) {
			allAllocated = false;
			continue;
		}

		if((U64) (void*) buf.ptr & 15)
			allAligned = false;

		Buffer_free(&buf, t->alloc);
	}

	Test_assert(t, "allocSucceeds", allAllocated);
	Test_assert(t, "alignedTo16", allAligned);
}

//The tracker logs an error for both cases on purpose.
//The addresses are inside a static array, which no real allocation can collide with, and the records and counters
// end as they started, so the leak report at shutdown stays clean.

static void Test_allocatorTracking(Test *t) {

	Test_setModule(t, "Platform/Allocator");

	#ifdef NDEBUG

		Test_print(t, "Release builds keep no allocation records, skipping the tracker checks");

	#else

		static U8 block[64];

		Test_print(t, "The allocation errors logged next are expected");

		//A free inside a live allocation is refused, which leaves it tracked and freed by its own address

		const U64 tracked = Platform_getActiveAllocations(0);

		Test_assert(t, "trackBlock", Platform_onAllocate(block, sizeof(block), &t->err));
		Test_assert(t, "interiorRefused", !Platform_onFree(block + 8, 8));
		Test_assert(t, "interiorStillTracked", Platform_getActiveAllocations(0) == tracked + 1);
		Test_assert(t, "freeByAddress", Platform_onFree(block, sizeof(block)));
		Test_assert(t, "freeUntracked", Platform_getActiveAllocations(0) == tracked);

		//An address allocated again while tracked (a free of it went unseen) keeps one record, the newer one's

		const U64 large = Platform_getActiveAllocations(32);

		Test_assert(t, "allocateSmall", Platform_onAllocate(block, 16, &t->err));
		Test_assert(t, "allocateAgain", Platform_onAllocate(block, 48, &t->err));
		Test_assert(t, "oneRecord", Platform_getActiveAllocations(0) == tracked + 1);
		Test_assert(t, "newerRecord", Platform_getActiveAllocations(32) == large + 1);
		Test_assert(t, "freeOnce", Platform_onFree(block, 48));
		Test_assert(t, "freeTwiceRefused", !Platform_onFree(block, 48));
		Test_assert(t, "noRecordLeft", Platform_getActiveAllocations(0) == tracked);

	#endif
}

//Deferrals nest: an unmatched undefer leaves none rather than fewer than none, and an inner pair leaves the outer one.
//The count is only observable through the handler, so a real SIGINT checks it: deferred, the handler only raises the
// flag; not deferred, it ends the process, which fails the run.
//Nothing lowers the flag again, so this runs last, and not where later suites share the process (a bundled run).

static void Test_deferInterrupts(Test *t) {

	Test_setModule(t, "Platform/DeferInterrupts");

	#if defined(_NO_SIGNAL_HANDLING) || defined(_OXC3_TEST_BUNDLED) || _PLATFORM_TYPE == PLATFORM_WEB

		Test_print(t, "Interrupts aren't handled by this process alone here, skipping the deferral check");

	#else

		Test_assert(t, "notYetRequested", !Platform_interruptRequested());

		Platform_deferInterrupts(false);
		Platform_deferInterrupts(true);
		Platform_deferInterrupts(true);
		Platform_deferInterrupts(false);

		Test_assert(t, "raised", !raise(SIGINT));
		Test_assert(t, "deferredToFlag", Platform_interruptRequested());

		Platform_deferInterrupts(false);

	#endif
}

//Defined in the C++ TU test_platforms_hpp.cpp.

void Test_platformsEnvHpp(Test *t);

// -- entry point ---------------------------------------------------------------

OXC3_TEST_ENTRY(platforms_interface) {

	Error err = Error_none();

	if (!Platform_create(Platform_argc, Platform_argv, Platform_getData(), NULL, true, &err)) {
		Test_printPlatformCreateFail(&err);        //Can't even set up the platform, hard fail (but say why first)
		Platform_return(1);
	}

	Test t = (Test) { .alloc = Platform_instance->alloc };

	U64 allocsBefore = Platform_getActiveAllocations(0);

	Test_platformsWindowManager(&t);
	Test_platformsWindowVirtual(&t);

	Test_platformsKeyboard(&t);
	Test_platformsMouse(&t);
	Test_keySerialization(&t);
	Test_mouseExtras(&t);

	Test_platformsFilePhysical(&t);
	Test_fileHandle(&t);
	Test_fileHandleHpp(&t);
	Test_fileLongPath(&t);
	Test_fileEdgeCases(&t);
	Test_fileCaseAndUtf8(&t);
	Test_fileRepeatedOpenClose(&t);
	Test_fileRetryPause(&t);
	Test_filePlatformTypes(&t);
	Test_fileIdentity(&t);

	Test_platformsFileVirtual(&t);
	Test_virtualForeachRoundTrip(&t);
	Test_virtualEdgeCases(&t);
	Test_virtualFoldedSection(&t);
	Test_virtualPlatformOwned(&t);

	Test_dynamicLibrary(&t);

	Test_resolution(&t);
	Test_windowNullguards(&t);
	Test_platformMemory(&t);
	Test_allocatorAlignment(&t);
	Test_allocatorTracking(&t);
	Test_platformEnv(&t);
	Test_platformsEnvHpp(&t);

	#if _PLATFORM_TYPE == PLATFORM_WEB
		Test_webStackTraceGeneration(&t);
	#endif

	//Last, since the interrupt it raises can't be lowered again

	Test_deferInterrupts(&t);

	//We might have instantiated a list with some capacity, make sure we get rid of it so the counter doesn't false positive.

	for(U64 i = 0; i < Platform_instance->archives.length; ++i)
		CAFile_free(&Platform_instance->archives.ptrNonConst[i], Platform_instance->alloc);

	ListCAFile_free(&Platform_instance->archives, Platform_instance->alloc);

	U64 allocsAfter = Platform_getActiveAllocations(0);

	Test_setModule(&t, NULL);
	Test_assert(&t, "NoLeaks", allocsAfter <= allocsBefore);

	int result = Test_end(&t);
	Platform_cleanup();
	Platform_return(result);
}
