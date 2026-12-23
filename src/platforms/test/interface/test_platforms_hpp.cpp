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
//Type checks for the C++ platform wrappers and runtime checks for environment parsing and event waits.

#include "platforms/file.hpp"
#include "platforms/window.hpp"
#include "platforms/platform.hpp"

#include <inttypes.h>

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrappers, as
// test_types_container_hpp.cpp does.

namespace oxc { namespace c {
	#include "types/base/error.h"
	#include "types/base/atomic.h"
	#include "types/base/thread.h"
	#include "types/base/time.h"
	#include "types/test/test.h"
	#include "formats/dds/dds_file.h"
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

typedef struct WaitThreadContext {
	oxc::c::WindowManager *manager;
	oxc::c::Bool succeeded;
	oxc::c::Error error;
} WaitThreadContext;

typedef struct WakeThreadContext {
	oxc::c::WindowManager *manager;
	oxc::c::Bool succeeded;
	oxc::c::AtomicI64 wakeStart;
} WakeThreadContext;

extern "C" {

	static void Test_waitWrongThread(void *ptr) {

		using namespace oxc::c;

		WaitThreadContext *ctx = (WaitThreadContext*) ptr;
		ctx->succeeded = WindowManager_waitEvents(ctx->manager, 0, &ctx->error);
	}

	static void Test_waitWakeupThread(void *ptr) {

		using namespace oxc::c;

		WakeThreadContext *ctx = (WakeThreadContext*) ptr;

		if(!Thread_sleep(10 * MS))
			return;

		AtomicI64_store(&ctx->wakeStart, (I64) Time_now());
		ctx->succeeded = WindowManager_wakeup(ctx->manager);
	}
}

extern "C" void Test_platformsWaitPlatform(oxc::c::Test *t, oxc::c::WindowManager *manager);

extern "C" void Test_platformsWaitEvents(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;
	Test_setModule(t, "Window/WaitEvents");

	Error err = Error_none();
	const Bool nullRefused = !WindowManager_waitEvents(NULL, SECOND, &err);
	Test_assert(
		t, "waitEventsNull",
		nullRefused && err.genericError == EGenericError_InvalidOperation && err.paramId == 0 && err.errorSubId == 0
	);

	Test_assert(t, "wakeupNull", !WindowManager_wakeup(NULL));

	win::Callbacks callbacks{};
	win::Manager manager;
	const I32x2 size = EResolution_get(EResolution_SD);

	if(!Test_assert(t, "waitManager", manager.create(&t->err)))
		return;

	if(!Test_assert(t, "waitWindow", manager.createWindow(
		callbacks, size, "WaitEvents", 0, &t->err, EWindowType_Virtual, EWindowFormat_AutoRGBA8, EWindowHint_None
	)))
		return;

	Test_platformsWaitPlatform(t, manager.handle());

	Test_assert(t, "requestRedraw", manager.window(0).requestRedraw());
	Test_assert(t, "requestRedrawNull", !Window_requestRedraw(nullptr));
}

//The native rows that need no wake source: a zero timeout, a timed wait and a wait from the wrong thread.
//The platform units call this, then the wake rows through Test_platformsWaitWakeNative or their own skip.

extern "C" void Test_platformsWaitNativeCommon(oxc::c::Test *t, oxc::c::WindowManager *manager) {

	using namespace oxc;
	using namespace oxc::c;

	Ns start = Time_now();
	Test_assert(t, "waitEventsZero", WindowManager_waitEvents(manager, 0, &t->err) && Time_now() - start < 100 * MS);

	//A wait ends early on an event, and a starting app still gets some (Android), so one of ten has to last

	Bool slept = false;

	for(U32 i = 0; i < 10 && !slept; ++i) {
		start = Time_now();
		slept = WindowManager_waitEvents(manager, 20 * MS, &t->err) && Time_now() - start >= 10 * MS;
	}

	Test_assert(t, "waitEventsTimeout", slept);

	//Checking the manager thread requires a second caller.

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
		Test_print(t, "Web without pthreads, skipping waitEventsWrongThread");
		return;
	#endif

	WaitThreadContext wrongThread;
	wrongThread.manager = manager;
	wrongThread.succeeded = true;
	wrongThread.error = Error_none();

	Thread *thread = NULL;
	const Bool wrongCreated = Thread_create(t->alloc, Test_waitWrongThread, &wrongThread, &thread, &t->err);
	const Bool wrongJoined = wrongCreated && Thread_waitAndCleanup(t->alloc, &thread, &t->err);
	Test_assert(
		t, "waitEventsWrongThread", wrongJoined && !wrongThread.succeeded &&
		wrongThread.error.genericError == EGenericError_InvalidOperation &&
		wrongThread.error.paramId == 0 && wrongThread.error.errorSubId == 0
	);
}

//The wake rows, for a manager with a registered wake source.

extern "C" void Test_platformsWaitWakeNative(oxc::c::Test *t, oxc::c::WindowManager *manager) {

	using namespace oxc;
	using namespace oxc::c;

	if(!Test_assert(t, "waitEventsDrainPending", WindowManager_waitEvents(manager, 0, &t->err)))
		return;

	const Ns queuedStart = Time_now();

	Test_assert(
		t, "wakeupPending", WindowManager_wakeup(manager) &&
		WindowManager_waitEvents(manager, 3 * SECOND, &t->err) && Time_now() - queuedStart < SECOND
	);

	if(!Test_assert(t, "waitEventsDrainStep", WindowManager_waitEvents(manager, 0, &t->err)))
		return;

	const Bool stepped = WindowManager_wakeup(manager) && WindowManager_step(manager, NULL, &t->err);
	const Ns steppedStart = Time_now();

	Test_assert(
		t, "wakeupKeptOverStep", stepped &&
		WindowManager_waitEvents(manager, 3 * SECOND, &t->err) && Time_now() - steppedStart < SECOND
	);

	if(!Test_assert(t, "waitEventsDrainWorker", WindowManager_waitEvents(manager, 0, &t->err)))
		return;

	//A worker must wake the waiting manager.

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
		Test_print(t, "Web without pthreads, skipping wakeupOtherThread");
		return;
	#endif

	WakeThreadContext wake = { manager, false, { 0 } };
	Thread *thread = nullptr;
	const Ns start = Time_now();
	const Bool created = Thread_create(t->alloc, Test_waitWakeupThread, &wake, &thread, &t->err);
	Bool woke = false;

	//Other events can end a wait before the worker calls wakeup. Keep the original deadline.

	Ns elapsed = 0;

	while(created && elapsed < 2 * SECOND) {

		if(!WindowManager_waitEvents(manager, 3 * SECOND - elapsed, &t->err))
			break;

		const Ns end = Time_now();
		elapsed = end - start;
		const Ns wakeStart = (Ns) AtomicI64_load(&wake.wakeStart);

		if(wakeStart && wakeStart <= end) {
			woke = elapsed < 2 * SECOND;
			break;
		}
	}

	const Bool joined = created && Thread_waitAndCleanup(t->alloc, &thread, &t->err);
	Test_assert(t, "wakeupOtherThread", joined && wake.succeeded && woke);
}
