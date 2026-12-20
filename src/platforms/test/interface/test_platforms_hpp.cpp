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

//platforms/test/interface/test_platforms_hpp.cpp
//
//Type check for the C++ platforms layer.
//platforms/file.hpp and platforms/window.hpp are hand written and,
// until this file existed, no translation unit included either of them, so nothing had ever compiled them.
//This TU exists so both headers are built by every configuration the tests are,
// which is what stops them drifting from the C API they wrap.
//
//The type check below is deliberately never CALLED.
//It names each wrapper so the compiler has to instantiate and typecheck it against the current C headers;
// running it would touch the filesystem and open a real window, which the modules that do run already cover.
//A link time reference is enough to keep it honest.
//
//file.hpp is included first on purpose:
// window.hpp pulls it in itself, so listing it second would never prove file.hpp closes over its own dependencies.

#include "platforms/file.hpp"
#include "platforms/window.hpp"
#include "platforms/platform.hpp"

#include <inttypes.h>

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrappers, as
// test_types_container_hpp.cpp does.

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/dds/dds_file.h"
	#include "types/base/time.h"
	#include "platforms/generic/window_manager_internal.h"
}}

//File_foreach's callback type is declared inside extern "C",
// so the callback handed to it is defined with C linkage rather than written as a captureless lambda.
//A lambda would convert in practice, but its function type carries C++ language linkage,
// which -fsanitize=function reads as a call through an incorrect function type,
// the same reason test_types_container_hpp.cpp keeps its comparator in C.

extern "C" {

	static oxc::c::Bool Test_platformsHppOnFile(
		const oxc::c::FileInfo*, void*, const oxc::c::Allocator*, oxc::c::Error*
	) {
		return true;
	}
}

//Member function form of the window callbacks, handling every callback the wrapper knows.

struct TypeCheckApp {

	oxc::c::U64 frames;

	oxc::c::Bool onCreate(oxc::win::Window, oxc::c::Error*) { return true; }
	oxc::c::Bool onResize(oxc::win::Window, oxc::c::Error*) { return true; }

	void onDestroy(oxc::win::Window) {}
	void onDraw(oxc::win::Window) { ++frames; }
	void onUpdate(oxc::win::Window, oxc::c::F64) {}
	void onCursorMove(oxc::win::Window) {}

	void onDeviceAdd(oxc::win::Window, oxc::c::InputDevice*) {}
	void onDeviceRemove(oxc::win::Window, oxc::c::InputDevice*) {}

	void onButton(oxc::win::Window, oxc::c::InputDevice*, oxc::c::InputHandle, oxc::c::Bool) {}
	void onAxis(oxc::win::Window, oxc::c::InputDevice*, oxc::c::InputHandle, oxc::c::F32) {}
	void onTypeChar(oxc::win::Window, oxc::c::CharString) {}
	void onDropFiles(oxc::win::Window, oxc::c::ListCharString) {}
};

//An app that handles a single callback.
//The other detections have to compile to false rather than to an error,
// which is the half of the `if constexpr(requires ...)` chain the app above cannot reach.

struct TypeCheckMinimalApp {
	void onDraw(oxc::win::Window) {}
};

//Never invoked.
//See the file comment: this is a compile time check, not a test module.

extern "C" void Test_platformsHppTypeCheck(const oxc::c::Allocator *alloc, const oxc::c::C8 *path) {

	using namespace oxc;

	c::Error *e_rr = nullptr;

	//---------------------------------------------------------------- platforms/file.hpp

	//One Types owns the RefPtrTypes that every read, handle and stream below is made through,
	// and the Buffer receiving a read has to be built on the same allocator.

	const file::Types types(alloc);
	const StringView loc(path);

	Buffer data(*alloc);

	//Virtual sections, existence and metadata.

	(void) file::loadVirtual(loc, types, alloc, e_rr);
	(void) file::isVirtualLoaded(loc, alloc, e_rr);
	(void) file::has(loc, alloc);

	c::FileInfo info{};
	(void) file::getInfo(loc, info, alloc, e_rr);

	//Whole file IO, including both write overloads (owning Buffer and borrowed c::Buffer).

	(void) file::read(loc, types, data, 0, 0, c::U64_MAX, e_rr);
	(void) file::write(data, loc, types, 0, 0, c::U64_MAX, true, e_rr);
	(void) file::write(data.handle(), loc, types, 0, 0, c::U64_MAX, true, e_rr);

	//Directory queries.
	//The callback is the C typed one defined above.

	c::U64 fileCount = 0;
	(void) file::count(loc, c::EFileType_File, true, fileCount, alloc, e_rr);
	(void) file::countAll(loc, true, fileCount, alloc, e_rr);
	(void) file::foreach(loc, Test_platformsHppOnFile, nullptr, true, alloc, e_rr, false);

	//Mutating the filesystem.
	//rename takes a NAME, move takes the destination directory.

	(void) file::add(loc, c::EFileType_Folder, alloc, e_rr, false);
	(void) file::rename(loc, "renamed.txt", alloc, e_rr, c::U64_MAX);
	(void) file::move(loc, "destination", alloc, e_rr, c::U64_MAX);
	(void) file::remove(loc, alloc, e_rr, c::U64_MAX);
	(void) file::unloadVirtual(loc, alloc, e_rr);

	//Handles: the factory, both IO directions and every accessor.

	FileHandle handle;
	(void) FileHandle::open(loc, types, handle, c::EFileOpenType_ReadWrite, true, e_rr, c::U64_MAX);
	(void) handle.read(data, 0, 0, e_rr);
	(void) handle.write(data.handle(), 0, 0, e_rr);
	(void) handle.valid();
	(void) (bool) handle;
	(void) handle.handle();
	(void) handle.data();

	//Streams: the two factories, the second of which takes the handle over, and every accessor.

	FileStream stream;
	(void) FileStream::open(loc, types, stream, c::EFileOpenType_Read, false, e_rr, c::U64_MAX);
	(void) FileStream::adopt(handle, types, stream, e_rr);
	(void) stream.valid();
	(void) (bool) stream;
	(void) stream.handle();
	(void) stream.data();

	stream.release();
	handle.release();

	//---------------------------------------------------------------- platforms/window.hpp

	//Manager: both create forms, the userData slot behind the Registry, and the raw handle.

	win::Manager manager;
	(void) manager.create(e_rr);

	c::WindowManagerCallbacks managerCallbacks{};
	(void) manager.create(managerCallbacks, sizeof(c::U64), e_rr);
	(void) manager.data<c::U64>();
	(void) manager.handle();

	//Plain function form.
	//Captureless lambdas convert to the table's function pointers.

	win::Callbacks callbacks{};
	callbacks.onCreate = [](win::Window, c::Error*) -> c::Bool { return true; };
	callbacks.onResize = [](win::Window, c::Error*) -> c::Bool { return true; };
	callbacks.onDestroy = [](win::Window) {};
	callbacks.onDraw = [](win::Window) {};
	callbacks.onUpdate = [](win::Window, c::F64) {};
	callbacks.onCursorMove = [](win::Window) {};
	callbacks.onButton = [](win::Window, c::InputDevice*, c::InputHandle, c::Bool) {};
	callbacks.onAxis = [](win::Window, c::InputDevice*, c::InputHandle, c::F32) {};
	callbacks.onTypeChar = [](win::Window, c::CharString) {};
	callbacks.onDropFiles = [](win::Window, c::ListCharString) {};

	const c::I32x2 size = c::I32x2_create2(1280, 720);

	(void) manager.createWindow(callbacks, size, "type check", sizeof(c::U32), e_rr);

	//Member function form, once with every callback and once with a single one.
	//The second one also names every remaining default argument.

	TypeCheckApp app{};
	TypeCheckMinimalApp minimal{};

	(void) manager.createWindow(app, size, "type check members", sizeof(c::U32), e_rr);

	(void) manager.createWindow(
		minimal, size, "type check minimal", 0, e_rr,
		c::EWindowType_Virtual, c::EWindowFormat_RGBA8, c::EWindowHint_None,
		c::I32x2_zero, c::I32x2_zero, c::I32x2_zero
	);

	//The dispatch state the manager keeps in its extendedData.
	//The wrapper fills this itself, but the types are public, so they get named here too.

	win::Registry registry{};
	registry.pending = win::Registry::maxWindows;

	win::Registry::Slot &slot = registry.slots[0];
	slot.plain = callbacks;

	const win::Table table = win::detail::tableFor(&slot.plain);
	slot.table = table;

	//Window view: every accessor, plus the per window state slot sized by createWindow's userData.

	win::Window window = manager.window(0);
	(void) (bool) window;
	(void) window.handle();
	(void) window.size();
	(void) window.width();
	(void) window.height();
	(void) window.cursor();
	(void) window.flags();
	(void) window.isFullScreen();
	(void) window.isMinimized();
	(void) window.isFocussed();
	(void) window.isDrawable();
	(void) window.toggleFullScreen(e_rr);
	(void) window.setTitle("type check", e_rr);
	(void) window.terminate();
	(void) window.data<c::U32>();

	//Input decodes.

	const c::InputDevice *device = nullptr;
	(void) win::isKeyboard(device);
	(void) win::isMouse(device);
	(void) win::key(c::EKey_W);
	(void) win::mouse(c::EMouseButton_Left);

	//Pumping events and teardown.

	(void) manager.wait(e_rr);
	manager.release();
}

extern "C" void Test_platformsWindowSaveHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "Window (C++)/SaveLogicalSize");

	const Allocator &alloc = *t->alloc;
	Error *e_rr = &t->err;
	win::Manager manager;

	if(!Test_assert(t, "managerCreate", manager.create(e_rr)))
		return;

	if(!Test_assert(t, "windowCreate", manager.createWindow(
		win::Callbacks{}, I32x2_create2(640, 360), "saveLogicalSize", 0, e_rr,
		EWindowType_Virtual, EWindowFormat_RGBA8, EWindowHint_None, I32x2_zero,
		EResolution_get(EResolution_SD), I32x2_create2(1024, 576)
	)))
		return;

	Window *w = manager.window(0).handle();
	constexpr U64 logicalBytes = 672 * 384 * 4;

	if (
		!Test_assert(t, "windowHandle", w) ||
		!Test_assert(t, "resize", Window_resizeCPUBuffer(w, false, I32x2_create2(672, 384), e_rr)) ||
		!Test_assert(t, "resizedSize", I32x2_x(w->size) == 672 && I32x2_y(w->size) == 384) ||
		!Test_assert(t, "storageOverLogical", w->cpuVisibleBuffer.ptrNonConst &&
			Buffer_length(w->cpuVisibleBuffer) > logicalBytes
		)
	)
		return;

	//Equal red and blue keep this check independent of the channel order in the header.

	const U8 pixel[] = { 42, 127, 42, 255 };
	const U64 last = logicalBytes - sizeof(pixel);

	for(U64 i = 0; i < sizeof(pixel); ++i)
		w->cpuVisibleBuffer.ptrNonConst[last + i] = pixel[i];

	oxc::String path(alloc);

	if(!Test_assert(t, "freshPath", path.format(e_rr, "platform_test_size_%" PRIu64 ".dds", Time_now()) &&
		!file::has(path, &alloc)
	))
		return;

	if(!Test_assert(t, "storeToDisk", Window_storeCPUBufferToDisk(w, path.handle(), SECOND, &alloc, e_rr))) {
		if(file::has(path, &alloc))
			Test_assert(t, "removePartial", file::remove(path, &alloc, nullptr, SECOND));
		return;
	}

	file::Types types(&alloc);
	oxc::FileStream stream;

	if(Test_assert(t, "openStream", oxc::FileStream::open(path, types, stream, EFileOpenType_Read, false, e_rr, SECOND))) {

		DDSInfo info{};
		U64 end = 0;
		ListSubResourceData resources{};

		if(Test_assert(t, "ddsRead", DDS_read(stream.handle(), &end, &info, &alloc, &resources, e_rr))) {

			Test_assert(t, "ddsSize", info.w == 672 && info.h == 384);
			Test_assert(t, "noTrailingBytes", end == stream.data()->parent.size);

			if(Test_assert(t, "onePayload", resources.length == 1)) {

				const SubResourceData &image = resources.ptr[0];
				Test_assert(t, "payloadLen", image.streamLen == logicalBytes);

				U8 bytes[sizeof(pixel)]{};
				const auto dst = Buffer_createRef(bytes, sizeof(bytes));

				if(Test_assert(t, "readLastPx", Stream_read(
					&stream.data()->parent, image.streamOff + last, sizeof(bytes), dst, &alloc, e_rr
				)))
					Test_assert(t, "lastPx", Buffer_eq(dst, Buffer_createRefConst(pixel, sizeof(pixel))));
			}
		}

		ListSubResourceData_freeUnderlying(&resources, &alloc);
		stream.release();
	}

	Test_assert(t, "removeDDS", file::remove(path, &alloc, e_rr, SECOND));
}

//The environment layer is the exception: reading variables touches nothing, so it is run, not just compiled.
//Variables are set through the C suite's Test_setEnv, which writes them the way each OS stores them.

extern "C" oxc::c::Bool Test_setEnv(const oxc::c::Test *t, const oxc::c::C8 *name, const oxc::c::C8 *value);

extern "C" void Test_platformsEnvHpp(oxc::c::Test *t) {

	using namespace oxc;

	const c::Allocator &alloc = *t->alloc;
	const c::C8 *name = "OXC3_TEST_ENV_HPP";

	Test_setModule(t, "Environment (C++)");

	//get and has.

	String str(alloc);
	Test_setEnv(t, name, NULL);
	Test_assert(t, "unset gets nothing", env::get(name, str, alloc) && !str.handle().ptr && !env::has(name, alloc));

	Test_setEnv(t, name, "hello");
	Test_assert(
		t, "get",
		env::get(name, str, alloc) && str.handle().ptr && c::CharString_equalsCStringSensitive(&str.handle(), "hello")
	);

	Test_assert(t, "has", env::has(name, alloc));

	//readOr: the value, the default when unset, the default when it doesn't fit the type.

	struct Case { const c::C8 *value; c::Bool ok; };

	Test_setEnv(t, name, NULL);
	Test_assert(t, "unset reads the default", env::readOr<c::U32>(name, 7, alloc) == 7);

	Test_setEnv(t, name, "42");
	Test_assert(t, "u32", env::readOr<c::U32>(name, 7, alloc) == 42);

	Test_setEnv(t, name, "0x10");
	Test_assert(t, "u32 hex", env::readOr<c::U32>(name, 7, alloc) == 16);

	Test_setEnv(t, name, "4294967296");
	Test_assert(t, "u32 out of range", env::readOr<c::U32>(name, 7, alloc) == 7);

	Test_setEnv(t, name, "256");
	Test_assert(t, "u8 out of range", env::readOr<c::U8>(name, 7, alloc) == 7);

	Test_setEnv(t, name, "-1");
	Test_assert(t, "unsigned refuses a sign", env::readOr<c::U32>(name, 7, alloc) == 7);
	Test_assert(t, "i32", env::readOr<c::I32>(name, 7, alloc) == -1);

	Test_setEnv(t, name, "-3000000000");
	Test_assert(t, "i32 out of range", env::readOr<c::I32>(name, 7, alloc) == 7);
	Test_assert(t, "i64", env::readOr<c::I64>(name, 7, alloc) == -3000000000ll);

	Test_setEnv(t, name, "1.5");
	Test_assert(t, "f32", env::readOr<c::F32>(name, 7, alloc) == 1.5f);

	Test_setEnv(t, name, "1e39");
	Test_assert(t, "f32 out of range", env::readOr<c::F32>(name, 7, alloc) == 7);
	Test_assert(t, "f64", env::readOr<c::F64>(name, 7, alloc) == 1e39);

	Test_setEnv(t, name, "true");
	Test_assert(t, "bool", env::readOr<bool>(name, false, alloc));

	//read: a malformed value fails through e_rr and leaves the value alone.

	Test_setEnv(t, name, "12a");
	c::U32 u = 7;
	c::Error err = c::Error_none();
	Test_assert(t, "read refuses", !env::read(name, u, alloc, &err) && u == 7 && err.genericError);

	//Lists: exactly count values, or nothing written.

	c::F32 v[3] = { 9, 9, 9 };

	Test_setEnv(t, name, NULL);
	Test_assert(t, "unset list", env::readList(name, v, 3, alloc) && v[0] == 9 && !env::readListOr(name, v, 3, alloc));

	Test_setEnv(t, name, "1,-2.5,3e2");
	Test_assert(
		t, "list", env::readListOr(name, v, 3, alloc) && v[0] == 1 && v[1] == -2.5f && v[2] == 300
	);

	static const Case lists[] = { { "1,2", false }, { "1,2,3,4", false }, { "1,,3", false }, { "1,2,x", false } };
	c::Bool allRefused = true;

	for(const Case &l : lists) {
		c::F32 w[3] = { 9, 9, 9 };
		Test_setEnv(t, name, l.value);
		allRefused &= !env::readList(name, w, 3, alloc) && w[0] == 9 && w[1] == 9 && w[2] == 9;
	}

	Test_assert(t, "malformed lists refused whole", allRefused);

	Test_setEnv(t, name, NULL);
}

//A virtual window saves its CPU buffer to disk as DDS. The header must name the window's RGBA8 order
// (AutoRGBA8 resolves to RGBA8 for a virtual window) and the pixel bytes must read back in R, G, B, A order.

extern "C" void Test_platformsWindowStoreHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "Window/Virtual/StoreCPUBufferToDisk");

	const Allocator &alloc = *t->alloc;
	Error *e_rr = &t->err;

	win::Manager manager;

	if(!Test_assert(t, "manager", manager.create(e_rr)))
		return;

	win::Callbacks callbacks{};

	if(!Test_assert(t, "createVirtual", manager.createWindow(
		callbacks, I32x2_create2(640, 360), "StoreHpp", 0, e_rr,
		EWindowType_Virtual, EWindowFormat_AutoRGBA8, EWindowHint_None
	)))
		return;

	Window *w = manager.window(0).handle();

	//Pixel 0 keeps R and B apart, so a swapped channel order shows up in the read back.

	U8 *px = w->cpuVisibleBuffer.ptrNonConst;

	px[0] = 42;
	px[1] = 7;
	px[2] = 200;
	px[3] = 255;

	oxc::String loc(alloc);

	if(!Test_assert(t, "freshPath", loc.format(e_rr, "platform_test_window_%" PRIu64 ".dds", Time_now()) &&
		!file::has(loc, &alloc)
	))
		return;

	if(!Test_assert(t, "storeToDisk", Window_storeCPUBufferToDisk(w, loc.handle(), 50 * MS, &alloc, e_rr))) {
		if(file::has(loc, &alloc))
			Test_assert(t, "removePartial", file::remove(loc, &alloc, nullptr, SECOND));
		return;
	}

	file::Types types(&alloc);
	oxc::FileStream stream;

	if(Test_assert(t, "openStream", oxc::FileStream::open(
		loc, types, stream, EFileOpenType_Read, false, e_rr, 50 * MS
	))) {

		DDSInfo info{};
		U64 streamOff = 0;
		ListSubResourceData subResources{};

		if(Test_assert(t, "ddsRead", DDS_read(stream.handle(), &streamOff, &info, &alloc, &subResources, e_rr))) {

			Test_assert(t, "ddsFormat", info.textureFormatId == ETextureFormatId_RGBA8);
			Test_assert(t, "oneSubResource", subResources.length == 1);

			if(subResources.length == 1) {

				const SubResourceData *sr = subResources.ptr;
				OxStream *s = RefPtr_data(sr->stream, OxStream);

				oxc::Buffer pxBack(alloc);

				Bool readOk = pxBack.createEmptyBytes(4, e_rr) && Stream_read(
					s, sr->streamOff, 4, pxBack.handle(), &alloc, e_rr
				);

				if(Test_assert(t, "readPixel", readOk)) {
					const U8 *out = pxBack.handle().ptr;
					Test_assert(t, "pixelRGBA", out[0] == 42 && out[1] == 7 && out[2] == 200 && out[3] == 255);
				}
			}
		}

		//The sub-resource entries own one reference each and the stream the last one; both go before the file.

		ListSubResourceData_freeUnderlying(&subResources, &alloc);
		stream.release();
	}

	Test_assert(t, "removeDDS", file::remove(loc, &alloc, e_rr, SECOND));
}

//Manager::create stores the Registry and the user payload in one block; the test checks a sum that would wrap.
//The window it opens is virtual, so the test stays headless.

extern "C" void Test_platformsManagerHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "Window/Manager (C++)");

	const U64 overflow = U64_MAX - sizeof(win::Registry) + 1;

	win::Manager manager;
	WindowManagerCallbacks managerCallbacks{};
	win::Callbacks callbacks{};
	Error err = Error_none();

	if(!Test_assert(t, "create with payload", manager.create(managerCallbacks, sizeof(U64), &err)))
		goto clean;

	Test_assert(t, "payload reachable", manager.data<U64>() != nullptr);

	err = Error_none();
	Test_assert(
		t, "sum overflow refused",
		!manager.create(managerCallbacks, overflow, &err) && err.genericError == EGenericError_Overflow &&
		err.paramId == 1 && err.paramValue0 == overflow && err.paramValue1 == sizeof(win::Registry)
	);

	Test_assert(t, "null error sink refused", !manager.create(managerCallbacks, overflow, nullptr));

	//The refusal left the existing manager alone: it still opens a virtual window and keeps its payload.

	Test_assert(
		t, "virtual window after refusal",
		manager.createWindow(callbacks, I32x2_create2(64, 64), "manager hpp", 0, &err, EWindowType_Virtual)
	);

	Test_assert(t, "window visible", (bool) manager.window(0));
	Test_assert(t, "payload after refusal", manager.data<U64>() != nullptr);

clean:
	manager.release();
}

extern "C" void Test_platformsWindowCopyResize(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "Window/CopyResize");

	oxc::win::Manager manager;
	oxc::win::Callbacks callbacks = {};
	const I32x2 minimum = I32x2_create2(640, 360);

	if(!Test_assert(t, "createVirtual", manager.create(&t->err) && manager.createWindow(
		callbacks, minimum, "Copy resize", 0, &t->err, EWindowType_Virtual, EWindowFormat_RGBA8, EWindowHint_None,
		I32x2_zero, minimum, I32x2_create2(1024, 768)
	)))
		return;

	Window *w = manager.window(0).handle();

	//The channels store both bytes of each coordinate so no two pixels share a pattern.

	auto channel = [](I32 x, I32 y, I32 i) -> U8 {
		return (U8) (((i < 2 ? x : y) + 1) >> ((i & 1) * 8));
	};

	auto resize = [&](const C8 *row, I32 width, I32 height, Bool reuse) {

		const I32 oldWidth = I32x2_x(w->size);
		const I32 oldHeight = I32x2_y(w->size);
		U8 *pixels = w->cpuVisibleBuffer.ptrNonConst;

		for(I32 y = 0; y < oldHeight; ++y)
			for(I32 x = 0; x < oldWidth; ++x)
				for(I32 i = 0; i < 4; ++i)
					pixels[(y * oldWidth + x) * 4 + i] = channel(x, y, i);

		if(!Test_assert(t, row, Window_resizeCPUBuffer(w, true, I32x2_create2(width, height), &t->err) &&
			I32x2_x(w->size) == width && I32x2_y(w->size) == height
		))
			return false;

		if(reuse)
			Test_assert(t, "reuse allocation", w->cpuVisibleBuffer.ptr == pixels);

		Bool overlap = true, right = true, bottom = true;

		for(I32 y = 0; y < height; ++y)
			for(I32 x = 0; x < width; ++x)
				for(I32 i = 0; i < 4; ++i) {

					const U8 value = w->cpuVisibleBuffer.ptr[(y * width + x) * 4 + i];

					if(y >= oldHeight)
						bottom &= !value;
					else if(x >= oldWidth)
						right &= !value;
					else overlap &= value == channel(x, y, i);
				}

		Test_assert(t, "overlap", overlap);

		if(width > oldWidth)
			Test_assert(t, "clear right edge", right);

		if(height > oldHeight)
			Test_assert(t, "clear new rows", bottom);

		return true;
	};

	if(resize("grow", 672, 384, false) && resize("narrow", 656, 392, true))
		resize("widen", 680, 360, false);
}

namespace {

	struct DeviceApp {
		oxc::c::InputDevice *added, *removed;

		void onDeviceAdd(oxc::win::Window, oxc::c::InputDevice *d) { added = d; }
		void onDeviceRemove(oxc::win::Window, oxc::c::InputDevice *d) { removed = d; }
	};
}

extern "C" void Test_platformsWindowDeviceHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "Window/DeviceCallbacks (C++)");

	InputDevice device{};
	DeviceApp app{};
	win::Callbacks plain{};
	plain.onDeviceAdd = [](win::Window w, InputDevice *d) { w.data<DeviceApp>()->added = d; };
	plain.onDeviceRemove = [](win::Window w, InputDevice *d) { w.data<DeviceApp>()->removed = d; };

	win::Manager manager;
	const c::I32x2 size = I32x2_create2(64, 64);

	const Bool created =
		manager.create(&t->err) &&
		manager.createWindow(app, size, "device app", 0, &t->err, EWindowType_Virtual) &&
		manager.createWindow(plain, size, "device plain", sizeof(DeviceApp), &t->err, EWindowType_Virtual);

	if(!Test_assert(t, "create windows", created))
		return;

	const DeviceApp *received[] = { &app, manager.window(1).data<DeviceApp>() };

	for(U32 i = 0; i < 2; ++i) {
		c::Window *w = manager.window(i).handle();
		w->callbacks.onDeviceAdd(w, &device);
		Test_assert(t, "device added", received[i]->added == &device && !received[i]->removed);
		w->callbacks.onDeviceRemove(w, &device);
		Test_assert(t, "device removed", received[i]->removed == &device);
	}
}

namespace {
	oxc::c::U64 plainDrops = 0;
}

struct Test_platformsDropApp {

	oxc::c::U64 calls;
	oxc::c::U64 count;
	oxc::c::Bool matches;

	void onDropFiles(oxc::win::Window, oxc::c::ListCharString paths) {

		++calls;
		count = paths.length;
		if(count == 1) {
			const oxc::c::CharString path = paths.ptr[0];
			matches = oxc::c::CharString_equalsCStringSensitive(&path, "/dropped/one.txt") &&
				path.ptr[oxc::c::CharString_length(path)] == 0;
		}
	}
};

extern "C" void Test_platformsDropHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;
	Test_setModule(t, "Window/dropFiles");

	win::Manager manager;
	Test_platformsDropApp app{};
	win::Callbacks cb{};
	cb.onDropFiles = [](win::Window, ListCharString) { ++plainDrops; };

	const I32x2 size = EResolution_get(EResolution_SD);
	Error err = Error_none();
	Test_assert(t, "Manager::create", manager.create(&err));

	Test_assert(t, "createWindow member", manager.createWindow(app, size, "DropMember", 0, &err, EWindowType_Virtual));
	Test_assert(t, "createWindow plain", manager.createWindow(cb, size, "DropPlain", 0, &err, EWindowType_Virtual));
	Test_assert(t, "empty window", manager.createWindow(win::Callbacks{}, size, "DropEmpty", 0, &err, EWindowType_Virtual));

	const CharString one = CharString_createRefCStrConst("/dropped/one.txt");
	ListCharString paths{};
	Test_assert(t, "pushBack", ListCharString_pushBack(&paths, one, t->alloc, &t->err));

	Window_dispatchDropFiles(manager.window(0).handle(), paths);
	const Bool oneCall = app.calls == 1;
	const Bool oneFile = app.count == 1;
	const Bool pathMatches = app.matches;
	Test_assert(t, "the member callback fires once", oneCall);
	Test_assert(t, "the member callback gets one path", oneFile);
	Test_assert(t, "the member callback gets the dropped path", pathMatches);

	Window_dispatchDropFiles(manager.window(1).handle(), paths);
	Test_assert(t, "the plain callback fires", plainDrops == 1);

	const win::Window empty = manager.window(2);
	Window_dispatchDropFiles(empty.handle(), paths);
	const Bool emptyValid = (Bool) empty;
	Test_assert(t, "a window without a drop callback exists", emptyValid);

	if(emptyValid) {
		const Bool noCallback = !empty.handle()->callbacks.onDropFiles;
		Test_assert(t, "a window without a drop callback takes no drops", noCallback);
	}

	win::Window member = manager.window(0);
	member.handle()->flags = (EWindowFlags) (member.handle()->flags & ~EWindowFlags_IsFinalized);
	Window_dispatchDropFiles(member.handle(), paths);
	Test_assert(t, "an unfinalized window does not fire the callback", app.calls == 1);
	member.handle()->flags = (EWindowFlags) (member.handle()->flags | EWindowFlags_IsFinalized);

	ListCharString_freeUnderlying(&paths, t->alloc);
	manager.release();
	Test_setModule(t, NULL);
}

struct Test_platformsDropOpenApp {

	oxc::c::Test *t;
	oxc::FileHandle file;

	void onDropFiles(oxc::win::Window w, oxc::c::ListCharString paths) {

		using namespace oxc;
		using namespace oxc::c;

		if(paths.length == 1)
			return;

		//A drop that arrives during the callback may not replace the one it is handling

		ListCharString first{};
		Test_assert(t, "firstFile", ListCharString_createRefConst(paths.ptr, 1, &first, &t->err));
		Window_dispatchDropFiles(w.handle(), first);

		Test_assert(t, "openDropped", w.openDroppedFile(0, file, &t->err));

		Error err = Error_none();
		oxc::FileHandle other;

		const Bool outside = w.openDroppedFile(1, other, &err);
		Test_assert(t, "outsideReachesDisk", !outside);

		const Bool outsideReachesDiskError =
			err.genericError == EGenericError_Stderr && err.paramId == 0 && err.errorSubId == 0;
		Test_assert(t, "outsideReachesDiskError", outsideReachesDiskError);

		const file::Types types(t->alloc);
		const Bool viaPath = oxc::FileHandle::open(StringView(paths.ptr[1]), types, other, EFileOpenType_Read, false, &err);
		Test_assert(t, "outsideRefusedByPath", !viaPath);

		const Bool viaPathError = err.genericError == EGenericError_Unauthorized && err.paramId == 0 && err.errorSubId == 0;
		Test_assert(t, "outsideRefusedByPathError", viaPathError);

		const Bool pastEnd = w.openDroppedFile(2, other, &err);
		Test_assert(t, "pastEndRefused", !pastEnd);

		const Bool pastEndError = err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && err.errorSubId == 0;
		Test_assert(t, "pastEndError", pastEndError);

		const Bool noHandle = Window_openDroppedFile(w.handle(), 0, 1 * SECOND, nullptr, &err);
		Test_assert(t, "noHandleRefused", !noHandle);

		const Bool noHandleError = err.genericError == EGenericError_NullPointer && err.paramId == 3 && err.errorSubId == 0;
		Test_assert(t, "noHandleError", noHandleError);
	}
};

extern "C" void Test_platformsDropOpenHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;
	Test_setModule(t, "Window/openDroppedFile");

	const c::Buffer payload = Buffer_createRefConst("dropped", 7);
	const StringView loc("platform_test_dropped.bin");
	const file::Types types(t->alloc);

	const StringView outside(
		_PLATFORM_TYPE == PLATFORM_WINDOWS ? "C:/oxc3_no_such_folder/a.bin" : "/oxc3_no_such_folder/a.bin"
	);

	String inside(*t->alloc);
	win::Manager manager;
	Test_platformsDropOpenApp app{ t, {} };

	const Bool ready =
		Test_assert(t, "write", file::write(payload, loc, types, 0, 0, 0, true, &t->err)) &&
		Test_assert(t, "copyFolder", inside.createCopy(StringView(Platform_instance->defaultDir), &t->err)) &&
		Test_assert(t, "appendName", inside.append(loc, &t->err)) &&
		Test_assert(t, "Manager::create", manager.create(&t->err)) &&
		Test_assert(t, "createWindow", manager.createWindow(
			app, EResolution_get(EResolution_SD), "DropOpen", 0, &t->err, EWindowType_Virtual
		));

	const CharString files[] = { inside.handle(), outside.handle() };
	ListCharString paths{};

	if(ready && Test_assert(t, "paths", ListCharString_createRefConst(files, 2, &paths, &t->err))) {

		const win::Window w = manager.window(0);
		Window_dispatchDropFiles(w.handle(), paths);

		Error err = Error_none();
		oxc::FileHandle after;

		const Bool late = w.openDroppedFile(0, after, &err);
		Test_assert(t, "refusedAfterCallback", !late);

		const Bool refusedAfterCallbackError =
			err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && err.errorSubId == 0;
		Test_assert(t, "refusedAfterCallbackError", refusedAfterCallbackError);

		oxc::Buffer read(*t->alloc);
		const Bool readOk = app.file.read(read, 0, 0, &t->err);
		Test_assert(t, "handleOutlivesCallback", readOk);
		Test_assert(t, "handleOutlivesCallbackData", Buffer_eq(read.handle(), payload));
	}

	app.file.release();
	manager.release();

	Test_assert(t, "remove", file::remove(loc, t->alloc, &t->err));
	Test_setModule(t, NULL);
}
