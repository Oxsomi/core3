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

file(GLOB_RECURSE typesBaseHeaders CONFIGURE_DEPENDS "../../../include/types/base/*.h")
file(GLOB typesBaseSources CONFIGURE_DEPENDS "*.c")

# The math source is an object of its own that stays optimized in Debug, for the reason OxC3_types_container_optimized gives.

set(typesBaseOptimizedSources math.c)
list(TRANSFORM typesBaseOptimizedSources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
list(REMOVE_ITEM typesBaseSources ${typesBaseOptimizedSources})

if(WIN32)
	file(GLOB_RECURSE typesBasePlatformSources CONFIGURE_DEPENDS "platforms/windows/*.c")
elseif(UNIX)
	file(GLOB_RECURSE typesBasePlatformSources CONFIGURE_DEPENDS "platforms/unix/*.c")
endif()

add_library(
	OxC3_types_base
	STATIC
	${typesBaseHeaders}
	${typesBaseSources}
	${typesBasePlatformSources}
	CMakeLists.txt
)

add_library(
	OxC3_types_base_optimized
	OBJECT
	${typesBaseOptimizedSources}
)

oxc3_optimize_debug_target(OxC3_types_base_optimized)
target_sources(OxC3_types_base PRIVATE $<TARGET_OBJECTS:OxC3_types_base_optimized>)
set_target_properties(OxC3_types_base_optimized PROPERTIES FOLDER Oxsomi/types)

# OxC3_types_base takes these objects in, so it can't be linked to. Its public settings are read from the target instead.

target_compile_definitions(OxC3_types_base_optimized PRIVATE "$<TARGET_PROPERTY:OxC3_types_base,INTERFACE_COMPILE_DEFINITIONS>")
target_compile_options(OxC3_types_base_optimized PRIVATE "$<TARGET_PROPERTY:OxC3_types_base,INTERFACE_COMPILE_OPTIONS>")
target_compile_features(OxC3_types_base_optimized PRIVATE "$<TARGET_PROPERTY:OxC3_types_base,INTERFACE_COMPILE_FEATURES>")
target_include_directories(OxC3_types_base_optimized PRIVATE "$<TARGET_PROPERTY:OxC3_types_base,INTERFACE_INCLUDE_DIRECTORIES>")

target_compile_definitions(OxC3_types_base PUBLIC
	_ENABLE_SIMD=${SIMD}
	"_OXC3_ERROR_STACKTRACE=$<IF:$<CONFIG:Release,RelWithDebInfo,MinSizeRel>,1,32>"
)

# C headers use C11; C++ wrappers use C++20 library facilities and conforming macro expansion.

target_compile_features(OxC3_types_base PUBLIC c_std_11 cxx_std_20)
target_compile_options(OxC3_types_base PUBLIC
	"$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:preprocessor>"
	"$<$<COMPILE_LANG_AND_ID:C,Clang,AppleClang,GNU>:-fms-extensions>"
	"$<$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang,GNU>:-fms-extensions>"
)

if(isClangCl)
	target_compile_options(OxC3_types_base PUBLIC "$<$<COMPILE_LANGUAGE:C,CXX>:-fno-ms-compatibility>")
endif()

if(ANDROID)
	file(GLOB_RECURSE typesBaseAndroidSources CONFIGURE_DEPENDS "platforms/android/*.c")
	target_sources(OxC3_types_base PRIVATE ${typesBaseAndroidSources})
	target_link_libraries(OxC3_types_base PUBLIC log)
endif()

if(UNIX AND NOT APPLE)
	target_link_libraries(OxC3_types_base PUBLIC m)
endif()

# Not for clang-cl: it reads cntvct_el0 inline (see time.c), and the ClangCL toolset preprocesses .asm
# before armasm64 sees it, which armasm64 rejects since it only accepts #line.

if(MSVC AND ARM AND NOT isClangCl)
	enable_language(ASM_MARMASM)
	file(GLOB_RECURSE armAsmWin CONFIGURE_DEPENDS "platforms/windows/arm/*.asm")
	target_sources(OxC3_types_base PRIVATE ${armAsmWin})
	set_source_files_properties(
		${armAsmWin}
		PROPERTY LANGUAGE ASM_MARMASM
	)
endif()

source_group("Source Files (${platform})" FILES ${typesBasePlatformSources})

set_target_properties(OxC3_types_base PROPERTIES FOLDER Oxsomi/types)
target_include_directories(OxC3_types_base PUBLIC "../../../include")

if(EnableTests)

	file(GLOB typesTestHeaders CONFIGURE_DEPENDS "../../../include/types/test/*.h")
	file(GLOB testsSharedC CONFIGURE_DEPENDS "test/shared/*.c")

	if(WIN32)
		file(GLOB testsSharedPlatformC CONFIGURE_DEPENDS "test/shared/windows/*.c")
	elseif(UNIX)
		file(GLOB testsSharedPlatformC CONFIGURE_DEPENDS "test/shared/unix/*.c")
	endif()

	add_library(
		OxC3_types_test
		STATIC
		${typesTestHeaders}
		${testsSharedC}
		${testsSharedPlatformC}
		CMakeLists.txt
	)

	set_target_properties(OxC3_types_test PROPERTIES FOLDER Oxsomi/test/types)
	target_include_directories(OxC3_types_test PUBLIC "../../../include")
	target_link_libraries(OxC3_types_test PUBLIC OxC3_types_base)

	# The per-suite executables can't link on android: Platform_defineEntrypoint gives android_main
	# rather than main, and an APK can't run an exec anyway. src/CMakeLists.txt builds the suites into
	# OxC3_atest instead, which still links the test library above.

	if(OxC3TestExecutables)

		include(../../../cmake/oxc3.cmake)

		oxc3_add_test(
			NAME     OxC3_types_base_test
			FOLDER   Oxsomi/test/types
			LIBS     OxC3_types_base OxC3_types_test
		)

		# The guard allocator ends the process when a free finds a damaged block, so that is a run of its own: the suite in
		# OXC3_TEST_GUARD_FATAL mode frees a block it wrote past, and passes on the report the allocator leaves before abort.
		# Debug only, since release builds don't carry the allocator.

		add_test(NAME OxC3_types_base_guard_fatal_test COMMAND OxC3_types_base_test CONFIGURATIONS Debug)

		set_tests_properties(OxC3_types_base_guard_fatal_test PROPERTIES
			ENVIRONMENT "OXC3_TEST_GUARD_FATAL=1"
			PASS_REGULAR_EXPRESSION "a write outside the block was found at free"
		)

	endif()

endif()
