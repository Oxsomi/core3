# OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
# Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

message("-- Targeting platform: ${platform}")

file(GLOB platformsHeaders CONFIGURE_DEPENDS "../../include/platforms/*.h")

file(GLOB_RECURSE platformsPlatformSources CONFIGURE_DEPENDS "${platform}/*.c")
file(GLOB_RECURSE platformsPlatformIncludes CONFIGURE_DEPENDS "../../include/platforms/${platform}/*.h")
file(GLOB_RECURSE platformsSources CONFIGURE_DEPENDS "generic/*.c")
file(GLOB_RECURSE platformsSIMDSources CONFIGURE_DEPENDS "simd/${simd}/*.c")

if(UNIX)
	file(GLOB_RECURSE platformsUnixSources CONFIGURE_DEPENDS "unix/*.c")
	list(APPEND platformsSources ${platformsUnixSources})
endif()

add_library(
	OxC3_platforms
	STATIC
	${platformsHeaders}
	${platformsPlatformSources}
	${platformsPlatformIncludes}
	${platformsSources}
	${platformsSIMDSources}
	CMakeLists.txt
)

source_group("Source Files (${platform})" FILES ${platformsPlatformSources})
source_group("Header Files (${platform})" FILES ${platformsPlatformIncludes})
source_group("Source Files (simd: ${simd})" FILES ${platformsSIMDSources})

set_target_properties(OxC3_platforms PROPERTIES FOLDER Oxsomi)

target_link_libraries(
	OxC3_platforms PUBLIC
	OxC3_types_base OxC3_types_math OxC3_types_container
	OxC3_formats_oiXX OxC3_formats_oiCA OxC3_formats_oiDL OxC3_formats_dds
)

if(WIN32)
	target_link_libraries(OxC3_platforms PUBLIC dwmapi dwrite Msimg32)
elseif(APPLE)
	target_link_libraries(OxC3_platforms PUBLIC "-framework CoreFoundation" "-framework ApplicationServices" "-framework AppKit")
elseif(ANDROID)
	target_include_directories(OxC3_platforms PUBLIC "${ANDROID_NDK}/sources/android/native_app_glue")
elseif(EMSCRIPTEN)
	# No system deps to find: emscripten provides the libc, and the canvas windowing in web/webwindow.c
	# needs only html5.h from the sysroot.
	# Files come from whatever filesystem is mounted, which is NODERAWFS under node.
	# A browser build would have an empty MEMFS until something populates it, and nothing does yet
	# (see the packaging note in cmake/oxc3.cmake).
	# The loop is owned by node or by the browser either way, so there is no platform loop to link against.
elseif(UNIX AND NOT APPLE)
	find_package(xdg_shell REQUIRED)
	find_package(xdg_decoration REQUIRED)
	target_link_libraries(OxC3_platforms PUBLIC xdg_shell::xdg_shell xdg_decoration::xdg_decoration xkbcommon wayland-cursor)
endif()

if(EnableTests)

	# The dummy library Test_dynamicLibrary loads.
	# Built on every platform, including the ones that bundle their suites instead of building executables:
	# the bundle needs it too, and on android it just rides along in the apk's lib/<abi>/
	# where the loader can find it by bare name.

	file(GLOB testsDylibC CONFIGURE_DEPENDS "test/dylib/*.c")
	add_library(OxC3_platforms_interface_dylib_test SHARED
		${testsDylibC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_platforms_interface_dylib_test PUBLIC OxC3_platforms)
	set_target_properties(OxC3_platforms_interface_dylib_test PROPERTIES FOLDER Oxsomi/test/platforms)

	# The extension modules Test_extension loads: one at the interface version the test accepts,
	#  one at a version no loader accepts. They describe themselves with data only and link
	#  nothing, so they build on every platform that builds the dummy library above.

	add_library(OxC3_platforms_ext_good SHARED "test/extmod/ext_good.c" CMakeLists.txt)
	target_include_directories(OxC3_platforms_ext_good PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
	set_target_properties(OxC3_platforms_ext_good PROPERTIES FOLDER Oxsomi/test/platforms)

	add_library(OxC3_platforms_ext_bad SHARED "test/extmod/ext_bad.c" CMakeLists.txt)
	target_include_directories(OxC3_platforms_ext_bad PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
	set_target_properties(OxC3_platforms_ext_bad PROPERTIES FOLDER Oxsomi/test/platforms)

	# The extension test's load rows: the module file names and the load-vs-loadSystem choice live
	#  in a per-platform header under test/interface/<platform>/, named after the platform (the style
	#  checker bans duplicate filenames in the tree). CMake copies the current platform's header into
	#  the build directory under the one name the test includes, "extmod_platform.h", so the test
	#  itself holds no #if _PLATFORM_TYPE; CMAKE_CONFIGURE_DEPENDS reruns the configure when the
	#  platform header is edited, so the copy is never stale.
	# The check is on the header FILE, not on the folder: a platform folder can hold other test
	#  data without this header, and configure_file would fail on a missing source. The generated
	#  folder is a test-only include path: it goes on the test targets (OxC3_plinttst below, the
	#  bundles through OXC3_extmodGenDir), never PUBLIC on OxC3_platforms, where it would leak into
	#  every consumer of the library.

	set(_extmod_platform_header "${CMAKE_CURRENT_SOURCE_DIR}/test/interface/${platform}/extmod_platform_${platform}.h")
	set(_extmod_gen_dir "")

	if(EXISTS "${_extmod_platform_header}")
		set(_extmod_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/extmod_platform")
		file(MAKE_DIRECTORY "${_extmod_gen_dir}")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_extmod_platform_header}")
		configure_file("${_extmod_platform_header}" "${_extmod_gen_dir}/extmod_platform.h" COPYONLY)
	endif()

	# The bundles live in other directories and see no local variable, so the folder crosses
	#  through the cache; empty where the platform has no header, and the bundles then add no
	#  include folder.

	set(OXC3_extmodGenDir "${_extmod_gen_dir}" CACHE INTERNAL "Extension test's generated platform header folder, for the test targets only" FORCE)

endif()

if(EnableTests AND OxC3TestExecutables)

	# Functional test is standalone, but can't be run by CI, needs someone to manually re-run and approve.

	file(GLOB testsFunctionalH CONFIGURE_DEPENDS "test/functional/*.h")
	file(GLOB testsFunctionalC CONFIGURE_DEPENDS "test/functional/*.c")

	add_executable(
		OxC3_platforms_functional_test
		${testsFunctionalH}
		${testsFunctionalC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_platforms_functional_test PUBLIC OxC3_platforms OxC3_types_test)
	set_target_properties(OxC3_platforms_functional_test PROPERTIES FOLDER Oxsomi/test/platforms)

	include(../../cmake/oxc3.cmake)
	file(GLOB testsInterfaceC CONFIGURE_DEPENDS "test/interface/*.c")
	file(GLOB testsInterfaceCpp CONFIGURE_DEPENDS "test/interface/*.cpp")    # C++ TUs (e.g. hpp wrapper tests)

	# Platform-dependent test rows: CMake picks the folder the way the library sources above do.
	# The bundles glob test/interface recursively and never compile a Windows TU there (cmake/oxc3.cmake filters it).
	# The unix folder compiles on every UNIX platform.
	if(WIN32)
		file(GLOB testsInterfacePlatformCpp CONFIGURE_DEPENDS "test/interface/windows/*.cpp")
	elseif(UNIX)
		file(GLOB testsInterfacePlatformCpp CONFIGURE_DEPENDS "test/interface/unix/*.cpp")
	endif()

	add_executable(
		OxC3_plinttst
		${testsInterfaceC}
		${testsInterfaceCpp}
		${testsInterfacePlatformCpp}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_plinttst PUBLIC OxC3_platforms OxC3_types_test OxC3_platforms_interface_dylib_test)

	# The extension test includes the generated extmod_platform.h by bare name; the folder is
	#  test-only, so it goes on this target and not on OxC3_platforms. Empty where the platform has
	#  no extension test header.

	if(_extmod_gen_dir)
		target_include_directories(OxC3_plinttst PRIVATE "${_extmod_gen_dir}")
	endif()

	# The extension modules are dlopened only, never linked: linking would put their
	#  OxcExtension_entry into plinttst's symbol table and dlsym would find it for any
	#  handle. A dependency edge is enough to build them before the run.

	add_dependencies(OxC3_plinttst OxC3_platforms_ext_good OxC3_platforms_ext_bad)
	set_target_properties(OxC3_plinttst PROPERTIES FOLDER Oxsomi/test/platforms)

	add_virtual_files(
		TARGET  OxC3_plinttst
		NAME    testdata
		ROOT    ${CMAKE_CURRENT_SOURCE_DIR}/test/interface/res       # contains hello.txt + sub/world.txt
		SELF    ${CMAKE_CURRENT_SOURCE_DIR}/../..
		FORCE_PACKAGER
	)

	include(test/large_test_data.cmake)
	oxc3_add_large_test_data(OxC3_plinttst ${CMAKE_CURRENT_SOURCE_DIR}/../..)
	
	apply_dependencies(OxC3_plinttst)

	# Built by hand above rather than through oxc3_add_test, because the package and the dylib it dlopens have to be
	# attached to the target before it is usable.
	# The run half is the shared one.

	include(../../cmake/oxc3.cmake)

	file(GLOB_RECURSE plinttstData CONFIGURE_DEPENDS "test/interface/res/*")

	oxc3_add_test_run(
		NAME   OxC3_plinttst
		FOLDER Oxsomi/test/platforms
		DATA   ${plinttstData}
	)

endif()
