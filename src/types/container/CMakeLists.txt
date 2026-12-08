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

file(GLOB typesContainerHeaders CONFIGURE_DEPENDS "../../../include/types/container/*.h")
file(GLOB typesContainerHeadersSimd CONFIGURE_DEPENDS "../../../include/types/container/simd/*.h")
file(GLOB typesContainerHeadersSimdTarg CONFIGURE_DEPENDS "../../../include/types/container/simd/${SIMD}/*.h")
file(GLOB typesContainerSources CONFIGURE_DEPENDS "*.c")
file(GLOB_RECURSE typesContainerPlatformSources CONFIGURE_DEPENDS "platforms/${platform}/*.c")
file(GLOB_RECURSE typesContainerSIMDSources CONFIGURE_DEPENDS "simd/${simd}/*.c")

# The 8 block AES-GCM kernel is written in I32x8, which x64 runs on AVX2 registers and ARM on pairs of NEON registers.

if("${simd}" STREQUAL "sse" OR "${simd}" STREQUAL "neon")
	list(APPEND typesContainerSIMDSources "${CMAKE_CURRENT_SOURCE_DIR}/simd/buffer_encrypt_x8.c")
endif()

# The hash and crypto sources, the texture codec and the SIMD backend are objects of their own that stay optimized in Debug.
# Their vector wrappers are static inline and only collapse once inlined, which /Od never does, so they run orders of magnitude
# slower there. The rest of the library keeps /Od and its runtime checks.

set(typesContainerOptimizedSources buffer_encrypt.c buffer_hash.c buffer_kdf.c encryption_stream.c texture_format.c)
list(TRANSFORM typesContainerOptimizedSources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
list(REMOVE_ITEM typesContainerSources ${typesContainerOptimizedSources})
list(APPEND typesContainerOptimizedSources ${typesContainerSIMDSources})

if(UNIX)
	file(GLOB_RECURSE typesContainerUnixSources CONFIGURE_DEPENDS "platforms/unix/*.c")
endif()

add_library(
	OxC3_types_container
	STATIC
	${typesContainerHeaders}
	${typesContainerHeadersSimd}
	${typesContainerHeadersSimdTarg}
	${typesContainerSources}
	${typesContainerPlatformSources}
	${typesContainerUnixSources}
	CMakeLists.txt
)

add_library(
	OxC3_types_container_optimized
	OBJECT
	${typesContainerOptimizedSources}
)

oxc3_optimize_debug_target(OxC3_types_container_optimized)
target_sources(OxC3_types_container PRIVATE $<TARGET_OBJECTS:OxC3_types_container_optimized>)
target_link_libraries(OxC3_types_container_optimized PRIVATE OxC3_types_base OxC3_types_math)
set_target_properties(OxC3_types_container_optimized PROPERTIES FOLDER Oxsomi/types)

if("${simd}" STREQUAL "sse")
	if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
		set_source_files_properties(
			simd/buffer_encrypt_x8.c
			PROPERTIES
				COMPILE_OPTIONS "-maes;-mpclmul;-mavx2;-mvaes;-mvpclmulqdq;-mavx512vl"
		)
		set_source_files_properties(
			simd/sse/buffer_encrypt_avx512.c
			PROPERTIES
				COMPILE_OPTIONS "-mavx512f;-mavx512dq;-mavx512bw;-mvaes;-mvpclmulqdq;-mavx512vl"
		)
	endif()
endif()

source_group("Source Files (${platform})" FILES ${typesContainerPlatformSources})
source_group("Source Files (unix)" FILES ${typesContainerUnixSources})
source_group("Source Files (simd: ${simd})" FILES ${typesContainerSIMDSources})
source_group("Header Files (simd: ${simd})" FILES ${typesContainerHeadersSimdTarg})

if(EnableHostCrypto)
	message("-- Routing SHA-256/AES-GCM to the host crypto on web (-DEnableHostCrypto=ON)")
	target_compile_definitions(OxC3_types_container PUBLIC -D_OXC3_HOST_CRYPTO)
	target_compile_definitions(OxC3_types_container_optimized PRIVATE -D_OXC3_HOST_CRYPTO)
endif()

set_target_properties(OxC3_types_container PROPERTIES FOLDER Oxsomi/types)
target_link_libraries(OxC3_types_container PUBLIC OxC3_types_base OxC3_types_math)

if(WIN32)
	target_link_libraries(OxC3_types_container PUBLIC Bcrypt.lib)
elseif(APPLE)
	target_link_libraries(OxC3_types_container PUBLIC "-framework Security")
elseif(ANDROID)
	target_link_libraries(OxC3_types_container PUBLIC android log)
endif()

if(EnableTests)

	file(GLOB typesContainerTestfH CONFIGURE_DEPENDS "../../../include/types/container/test/*.h")
	file(GLOB typesContainerTestfC CONFIGURE_DEPENDS "test/shared/*.c")

	add_library(
		OxC3_types_container_test_util STATIC
		${typesContainerTestfH}
		${typesContainerTestfC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_types_container_test_util PUBLIC OxC3_types_container OxC3_types_test)
	set_target_properties(OxC3_types_container_test_util PROPERTIES FOLDER Oxsomi/test/types)

	# Executables can't link on android (Platform_defineEntrypoint gives android_main, not main), and an
	# APK can't run one regardless; src/CMakeLists.txt bundles the suites into OxC3_atest instead, which
	# still links the util library above.

	if(OxC3TestExecutables)

		include(../../../cmake/oxc3.cmake)

		oxc3_add_test(
			NAME     OxC3_types_container_test
			FOLDER   Oxsomi/test/types
			LIBS     OxC3_types_container_test_util
		)

	endif()

endif()

if(EnableOxC3CLI)

	file(GLOB typesContainerPerfH CONFIGURE_DEPENDS "../../../include/types/container/perf/*.h")
	file(GLOB typesContainerPerfC CONFIGURE_DEPENDS "perf/*.c")

	add_library(
		OxC3_types_container_perf_lib STATIC
		${typesContainerPerfH}
		${typesContainerPerfC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_types_container_perf_lib PUBLIC OxC3_types_container)
	set_target_properties(OxC3_types_container_perf_lib PROPERTIES FOLDER Oxsomi/perf)

	file(GLOB testsExecC CONFIGURE_DEPENDS "perf/exec/*.c")

	add_executable(
		OxC3_types_container_perf
		${testsExecC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_types_container_perf PUBLIC OxC3_types_container_perf_lib)
	set_target_properties(OxC3_types_container_perf PROPERTIES FOLDER Oxsomi/perf)

endif()
