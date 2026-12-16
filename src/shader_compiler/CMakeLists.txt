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
# along with this program. If not, see https://github.com/Oxsomi/rt_core/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

find_package(dxc REQUIRED)
find_package(spirv_reflect REQUIRED)

# Our parser & calling DXC and spirv-opt, spirv-reflect, DXIL reflect, etc.

file(GLOB_RECURSE compilerHeaders CONFIGURE_DEPENDS "../../include/shader_compiler/*.h")
file(GLOB_RECURSE compilerSources CONFIGURE_DEPENDS "*.c" "*.cpp")	# Some CPP to interface with DXC
list(FILTER compilerSources EXCLUDE REGEX "/test(|_isa)/")	# Test TUs build into their own target, not the lib

# SHARED folds DXC and SPIRV-Tools into one module instead of into every executable that links this.
# There's no runtime selection here (unlike graphics, which loads a backend and asks it for a table), so consumers link it the
# same way either way and nothing above this line changes.

if(DynamicLinkingShaderCompiler)
	set(shaderCompilerLinkage SHARED)
else()
	set(shaderCompilerLinkage STATIC)
endif()

# The built-in HLSL headers are ordinary HLSL, so an editor treats them as shaders rather than as the string
# literals they used to be, and the compiler still resolves #include "@types.hlsli" out of its own binary.
# Generating them into a translation unit of their own is what keeps editing one header from recompiling
# compiler.cpp and relinking the whole module.

file(GLOB builtInHlsli CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../include/shader_compiler/shaders/*.hlsli")

if(NOT Python3_EXECUTABLE)
	find_package(Python3 COMPONENTS Interpreter REQUIRED)
endif()

set(builtInHlsliC "${CMAKE_CURRENT_BINARY_DIR}/oxc3_builtin_includes.c")
set(embedScript "${CMAKE_CURRENT_SOURCE_DIR}/../tools/embed_hlsli.py")

add_custom_command(
	OUTPUT "${builtInHlsliC}"
	COMMAND ${Python3_EXECUTABLE} "${embedScript}" -output "${builtInHlsliC}" ${builtInHlsli}
	DEPENDS ${builtInHlsli} "${embedScript}"
	COMMENT "Embedding the built-in HLSL headers"
	VERBATIM
)

# HEADER_FILE_ONLY so they show up to edit without the build trying to compile HLSL as C.

set_source_files_properties(${builtInHlsli} PROPERTIES HEADER_FILE_ONLY ON)
source_group("shaders" FILES ${builtInHlsli})

add_library(
	OxC3_shader_compiler
	${shaderCompilerLinkage}
	${compilerHeaders}
	${compilerSources}
	${builtInHlsli}
	"${builtInHlsliC}"
	CMakeLists.txt
)

set_target_properties(OxC3_shader_compiler PROPERTIES FOLDER Oxsomi/graphics)

if(DynamicLinkingShaderCompiler)

	# The public API is ~40 free functions and no exported data, so letting CMake write the .def is enough
	# and keeps __declspec out of the headers.

	set_target_properties(OxC3_shader_compiler PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

	# ELF exports everything by default, including whatever the static libraries below bring with them, so the
	# same global ends up defined in this library AND in an executable that links those archives directly.
	# Identical constants make that harmless in practice, but it is a genuine ODR violation and a sanitized
	# build aborts on it as soon as one runtime can see both modules. --exclude-libs hides what came out of the
	# archives and leaves this library's own API exported, which is what the comment above always claimed.
	#
	# The option is GNU ld and lld only: MSVC (clang-cl included, which CMake reports as MSVC) has no such
	# flag, Apple's ld64 has none either, and wasm-ld does not take it. Android's lld does, and ELF is what
	# needs it, so android stays in even though the shared build is coerced off there.

	if(NOT MSVC AND NOT APPLE AND NOT EMSCRIPTEN)
		target_link_options(OxC3_shader_compiler PRIVATE "-Wl,--exclude-libs,ALL")
	endif()
	target_compile_definitions(OxC3_shader_compiler PUBLIC -DSHADER_COMPILER_DYNAMIC)

	if(MSVC)

		# WINDOWS_EXPORT_ALL_SYMBOLS reads the .obj files to write the .def,
		# and neither MSVC's /GL nor clang-cl's -flto leaves COFF there ("unrecognized file format"),
		# so whole program optimisation has to go for this one target.
		# The root CMakeLists reads this property and simply doesn't add the flag,
		# rather than us overriding it afterwards with /GL-, which earns a D9025 per TU.
		# The cost is small: it only ever applied to our ~16 wrapper TUs, never to prebuilt DXC.

		set_target_properties(OxC3_shader_compiler PROPERTIES OXC3_NO_WHOLE_PROGRAM ON)
	endif()

endif()
# Where there is no amdllpc to spawn, anything pinning its output has to compile out rather than discover that at
# runtime: an x64 binary that can't exec returns empty output, which reads as a disassembly failure.

if(OfflineIsaSupported)
	target_compile_definitions(OxC3_shader_compiler PUBLIC -DSHADER_COMPILER_OFFLINE_ISA)
endif()

# amdllpc is spawned from rga/ next to the running binary, so it resolves from any working directory.
# OxC3_rga places it there, and every binary that spawns it depends on that target.
# The package has os and arch settings only, so every config copies the same folder.

if(OfflineIsaSupported)

	find_package(radeon_gpu_analyzer REQUIRED)

	set(rgaBin
		"$<$<CONFIG:Debug>:${radeon_gpu_analyzer_BIN_DIRS_DEBUG}>$<$<CONFIG:Release>:${radeon_gpu_analyzer_BIN_DIRS_RELEASE}>$<$<CONFIG:MinSizeRel>:${radeon_gpu_analyzer_BIN_DIRS_MINSIZEREL}>$<$<CONFIG:RelWithDebInfo>:${radeon_gpu_analyzer_BIN_DIRS_RELWITHDEBINFO}>"
	)

	set(rgaCompiler "${rgaBin}/utils/amdllpc${CMAKE_EXECUTABLE_SUFFIX}")
	set(rgaBundled "${oxc3BinDir}/rga/utils/amdllpc${CMAKE_EXECUTABLE_SUFFIX}")

	# Touched so an identical copy also counts as done, rather than comparing the folder again on every build.

	add_custom_command(
		OUTPUT "${rgaBundled}"
		COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${rgaBin}" "${oxc3BinDir}/rga"
		COMMAND ${CMAKE_COMMAND} -E touch "${rgaBundled}"
		DEPENDS "${rgaCompiler}"
		VERBATIM
	)

	add_custom_target(OxC3_rga ALL DEPENDS "${rgaBundled}")
	set_target_properties(OxC3_rga PROPERTIES FOLDER Oxsomi/graphics)

endif()

target_link_libraries(OxC3_shader_compiler PUBLIC OxC3_types_base OxC3_types_math OxC3_types_container OxC3_platforms OxC3_formats_oiSH OxC3_formats_oiSR)
target_link_libraries(OxC3_shader_compiler PUBLIC dxc::dxc spirv_reflect::spirv_reflect)

# On Windows d3d12shader.h (included by DXC's dxcreflect.h) comes from the Windows SDK.
# Off Windows there is no such SDK, so pull it in headers-only from agility_sdk
# (an include-only package there), matching conanfile.py.
if(NOT WIN32)
	find_package(agility_sdk REQUIRED)
	target_link_libraries(OxC3_shader_compiler PUBLIC agility_sdk::agility_sdk)
endif()

if(EnableTests AND OxC3TestExecutables)

	# Compiles HLSL through the real DXC/SPIRV pipeline and validates parsing, reflection,
	# oxc:: annotations, extensions and disassembly.
	# The test/hlsl corpus is exposed to the test at build time via OXC3_SHADER_COMPILER_TEST_HLSL_DIR.

	# The HLSL corpus is test data, not compiled by the build; mark it header-only so it shows up
	# in the IDE (under an "hlsl" group) without CMake trying to invoke a shader compiler on it.
	file(GLOB_RECURSE shaderCompilerTestHlsl CONFIGURE_DEPENDS "test/hlsl/*.hlsl" "test/hlsl/*.hlsli")
	set_source_files_properties(${shaderCompilerTestHlsl} PROPERTIES HEADER_FILE_ONLY ON)
	source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/test/hlsl" PREFIX "hlsl" FILES ${shaderCompilerTestHlsl})

	# Everything the corpus test is built FROM, none of which is a source it links against: the HLSL corpus, the references
	# it compares against, the includes embedded into the compiler itself (types.hlsli and friends) and amdllpc.
	# Editing any of them has to re-run the test, and none of them relinks the executable.

	file(GLOB_RECURSE shaderCompilerGoldens CONFIGURE_DEPENDS "test/*.oiSH" "test/*.oiSR" "test/*.isa")
	file(GLOB_RECURSE shaderCompilerEmbedded CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../include/shader_compiler/shaders/*.hlsli")

	# The corpus test reads/writes shaders + their reference oiSH relative to the working directory, so
	# run it from the corpus folder (OxC3 restricts file access to the working dir).

	include(../../cmake/oxc3.cmake)

	oxc3_add_test(
		NAME        OxC3_shader_compiler_test
		FOLDER      Oxsomi/test/graphics
		LIBS        OxC3_shader_compiler OxC3_platforms OxC3_types_test
		SOURCES     ${shaderCompilerTestHlsl}
		WORKING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/test"
		DATA        ${shaderCompilerTestHlsl} ${shaderCompilerGoldens} ${shaderCompilerEmbedded} ${rgaCompiler}
	)

	if(TARGET OxC3_rga)
		add_dependencies(OxC3_shader_compiler_test OxC3_rga)
	endif()

	# The isolated SPIR-V ISA process-output allocator rows. They need their own executable folder: the rows
	# place a deterministic amdllpc stand-in at rga/utils/ next to that exe, so the app-dir relative lookup finds
	# the stand-in and the installed tool is never touched. The stand-in is a POSIX shell script, so the suite
	# builds only where that exists; no coverage on Windows.

	if(UNIX AND NOT ANDROID AND NOT EMSCRIPTEN)

		# The marker file the stand-in appends to lives in the working directory (the File API only serves paths
		# inside it), so give the suite a folder of its own in the build tree.
		file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/isa_work")

		oxc3_add_test(
			NAME        OxC3_shader_compiler_isa_test
			FOLDER      Oxsomi/test/graphics
			DIR         test_isa
			LIBS        OxC3_shader_compiler OxC3_platforms OxC3_types_test
			WORKING_DIR "${CMAKE_CURRENT_BINARY_DIR}/isa_work"
		)

		# A separate output folder keeps the suite's exe away from the rga/ bundle that lands next to the other
		# test executables, so the app-dir lookup can only ever find the stand-in copied in below. The folder has
		# to be set per config as well as plain: this tree also builds under conan, which sets
		# CMAKE_CONFIGURATION_TYPES, and a per-config output directory property wins over the plain one.
		set(_isaConfigs ${CMAKE_CONFIGURATION_TYPES} ${CMAKE_BUILD_TYPE})
		list(REMOVE_DUPLICATES _isaConfigs)

		foreach(_isaConfig ${_isaConfigs})
			string(TOUPPER ${_isaConfig} _isaConfigUpper)
			if(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_isaConfigUpper})
				set_target_properties(OxC3_shader_compiler_isa_test PROPERTIES
					RUNTIME_OUTPUT_DIRECTORY_${_isaConfigUpper} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_isaConfigUpper}}/isa_test"
				)
			endif()
		endforeach()

		if(CMAKE_RUNTIME_OUTPUT_DIRECTORY AND NOT CMAKE_CONFIGURATION_TYPES)
			set_target_properties(OxC3_shader_compiler_isa_test PROPERTIES
				RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/isa_test"
			)
		endif()

		# The stand-in rides along after every link, wherever the exe ended up. cmake -E copies keep the
		# executable bit the source file carries.
		add_custom_command(TARGET OxC3_shader_compiler_isa_test POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OxC3_shader_compiler_isa_test>/rga/utils"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				"${CMAKE_CURRENT_SOURCE_DIR}/test_isa/amdllpc_fixture.sh"
				"$<TARGET_FILE_DIR:OxC3_shader_compiler_isa_test>/rga/utils/amdllpc"
		)

		if(EnableASAN)
			oxc3_test_env(OxC3_shader_compiler_isa_test
				"LSAN_OPTIONS=string_append:,suppressions=${CMAKE_SOURCE_DIR}/cmake/lsan_suppressions.txt"
			)
		endif()

	endif()

	# The leak suppressions are the same ones the build uses, DXC and SPIRV-Reflect leaving allocations
	# to process exit, suppressed by library entry point so a leak in OxC3's own code still reports.

	# Appended rather than assigned: the caller sets options of its own that the whole suite depends on,
	# and a plain ENVIRONMENT would replace them instead of adding to them.

	# Through oxc3_test_env rather than set_tests_properties: a test property reaches ctest only, and this
	# suite also runs at build time behind its stamp, where it would fail on the very leaks these
	# options suppress.

	if(EnableASAN)
		oxc3_test_env(OxC3_shader_compiler_test
			"LSAN_OPTIONS=string_append:,suppressions=${CMAKE_SOURCE_DIR}/cmake/lsan_suppressions.txt"
		)
	endif()

endif()
