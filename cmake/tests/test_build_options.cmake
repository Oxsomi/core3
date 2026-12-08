cmake_minimum_required(VERSION 4.0)

# Configure-only checks: the fixture uses a declared compiler identity and stub rules.
# No compiler, linker, or shared project build is run.
# Run with cmake -DTEST_BINARY_DIR=<temporary-directory> -P cmake/tests/test_build_options.cmake.

get_filename_component(oxc3Source "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

if(NOT TEST_BINARY_DIR)
	set(TEST_BINARY_DIR "${oxc3Source}/build/cmake-build-options-test")
endif()

find_program(testNinja NAMES ninja ninja-build REQUIRED)
file(MAKE_DIRECTORY "${TEST_BINARY_DIR}/source")

file(WRITE "${TEST_BINARY_DIR}/source/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 4.0)

foreach(language C CXX)

	set(CMAKE_${language}_COMPILER "${CMAKE_COMMAND}")
	set(CMAKE_${language}_COMPILER_ID_RUN TRUE)
	set(CMAKE_${language}_COMPILER_ID GNU)
	set(CMAKE_${language}_COMPILER_VERSION 14.2.1)
	set(CMAKE_${language}_COMPILER_FORCED TRUE)
	set(CMAKE_${language}_COMPILER_WORKS TRUE)
	set(CMAKE_${language}_ABI_COMPILED TRUE)
endforeach()

project(OxC3BuildOptionsFixture LANGUAGES C CXX)

set(CMAKE_C_COMPILE_OBJECT "stub-compile <SOURCE> <OBJECT>")
set(CMAKE_C_ARCHIVE_CREATE "stub-archive <TARGET> <OBJECTS>")
set(CMAKE_C_ARCHIVE_FINISH "")
set(CMAKE_C_LINK_EXECUTABLE "stub-link <TARGET> <OBJECTS>")

set(MSVC FALSE)
set(EnableSIMD TRUE)
set(EnableASAN FALSE)
set(EnableUBSAN TRUE)
set(ARM FALSE)
set(EMSCRIPTEN FALSE)

if(TEST_CASE STREQUAL "arm")
	set(ARM TRUE)

elseif(TEST_CASE STREQUAL "wasm_scalar")
	set(EMSCRIPTEN TRUE)
	set(EnableSIMD FALSE)

# Only the policy's compiler checks see these identities; the stub rules stay GNU shaped.
elseif(TEST_CASE STREQUAL "msvc")
	set(MSVC TRUE)
	set(EnableUBSAN FALSE)
	set(CMAKE_C_COMPILER_ID MSVC)

elseif(TEST_CASE STREQUAL "clangcl")
	set(MSVC TRUE)
	set(EnableUBSAN FALSE)
	set(CMAKE_C_COMPILER_ID Clang)
endif()

if(MSVC)
	set(CMAKE_C_FLAGS_DEBUG "/Ob0 /Od /RTC1")
else()
	set(CMAKE_C_FLAGS_DEBUG "-g -O0")
endif()

set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG -DKEEP_C_RELEASE_FLAG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -DKEEP_CXX_RELEASE_FLAG")
include("${OXC3_SOURCE_DIR}/cmake/build_options.cmake")

if (
	NOT CMAKE_C_FLAGS_RELEASE STREQUAL "-O3 -DNDEBUG -DKEEP_C_RELEASE_FLAG" OR
	NOT CMAKE_CXX_FLAGS_RELEASE STREQUAL "-O3 -DNDEBUG -DKEEP_CXX_RELEASE_FLAG"
)
	message(FATAL_ERROR "Build policy replaced caller Release flags")
endif()

get_directory_property(directoryCompileOptions COMPILE_OPTIONS)
get_directory_property(directoryLinkOptions LINK_OPTIONS)

if(directoryCompileOptions OR directoryLinkOptions)
	message(FATAL_ERROR "Build policy leaked into directory options")
endif()

if(TEST_CASE STREQUAL "x64")

	if(NOT "-mavx" IN_LIST OXC3_SIMD_FLAGS OR NOT OXC3_BUILD_COMPILE_OPTIONS MATCHES "mprefer-vector-width=128")
		message(FATAL_ERROR "x64 SIMD or GCC workaround missing")
	endif()

elseif(TEST_CASE STREQUAL "arm")

	if (
		NOT OXC3_SIMD_FLAGS STREQUAL "-march=armv8-a+simd+crypto+crc" OR
		OXC3_BUILD_COMPILE_OPTIONS MATCHES "mprefer-vector-width|mfpmath|msse"
	)
		message(FATAL_ERROR "ARM received an incorrect ISA baseline or x86 options")
	endif()

elseif(TEST_CASE STREQUAL "wasm_scalar")

	if(OXC3_SIMD_FLAGS OR OXC3_BUILD_COMPILE_OPTIONS MATCHES "mprefer-vector-width|mfpmath|msse")
		message(FATAL_ERROR "Scalar wasm received native SIMD options")
	endif()
endif()

# OxC3 sets no floating point model on its own code, and only the tests that force contraction on get one.

if(OXC3_BUILD_COMPILE_OPTIONS MATCHES "fp-contract|/fp:")
	message(FATAL_ERROR "${TEST_CASE}: OxC3's own options set the floating point model: ${OXC3_BUILD_COMPILE_OPTIONS}")
endif()

set(expectedContractFlags "-ffp-contract=fast")

if(TEST_CASE STREQUAL "msvc")
	set(expectedContractFlags "/fp:contract")
elseif(TEST_CASE STREQUAL "clangcl")
	set(expectedContractFlags "/clang:-ffp-contract=fast")
endif()

if(NOT "${OXC3_CONTRACT_FLAGS}" STREQUAL "${expectedContractFlags}")
	message(FATAL_ERROR "${TEST_CASE}: OXC3_CONTRACT_FLAGS is '${OXC3_CONTRACT_FLAGS}', expected '${expectedContractFlags}'")
endif()

file(WRITE "${CMAKE_BINARY_DIR}/dummy.c" "int main(void) { return 0; }\n")
add_library(OxC3_owned STATIC "${CMAKE_BINARY_DIR}/dummy.c")
target_compile_options(OxC3_owned PRIVATE -fno-sanitize=all)
target_link_options(OxC3_owned PRIVATE -fno-sanitize=all)
target_compile_options(OxC3_owned INTERFACE "$<$<COMPILE_LANGUAGE:C,CXX>:${OXC3_SIMD_FLAGS}>")

# A consumer's own contraction setting, which nothing of OxC3's may follow on its command line.

if(MSVC)
	set(CMAKE_C_FLAGS "/fp:fast")
else()
	set(CMAKE_C_FLAGS "-ffp-contract=fast")
endif()

add_executable(OxC3 "${CMAKE_BINARY_DIR}/dummy.c")
add_library(OxC3CLI STATIC "${CMAKE_BINARY_DIR}/dummy.c")
add_executable(plain_consumer "${CMAKE_BINARY_DIR}/dummy.c")
target_link_libraries(plain_consumer PRIVATE OxC3_owned)
add_library(third_party STATIC "${CMAKE_BINARY_DIR}/dummy.c")
add_library(OxC3_imported STATIC IMPORTED)
add_library(OxC3_headers INTERFACE)
add_custom_target(OxC3_utility)

# One target asks for optimized Debug code, the other doesn't.

add_library(OxC3_hot OBJECT "${CMAKE_BINARY_DIR}/dummy.c")
add_library(OxC3_cold OBJECT "${CMAKE_BINARY_DIR}/dummy.c")

# CMake reads the compiler default for a target that sets no format, so it is only defined while the call reads it.

set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT_DEFAULT "$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>")
oxc3_optimize_debug_target(OxC3_hot)
unset(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT_DEFAULT)

file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/child")
file(WRITE "${CMAKE_BINARY_DIR}/child/CMakeLists.txt"
	"add_library(OxC3_child STATIC \"${CMAKE_BINARY_DIR}/dummy.c\")\n"
)

add_subdirectory("${CMAKE_BINARY_DIR}/child" child-build)
oxc3_apply_build_options("${CMAKE_CURRENT_SOURCE_DIR}")

# An optimized target's runtime checks are emptied on MSVC only, and other targets are untouched.

get_property(hotChecksSet TARGET OxC3_hot PROPERTY MSVC_RUNTIME_CHECKS SET)
get_property(hotChecks TARGET OxC3_hot PROPERTY MSVC_RUNTIME_CHECKS)
get_property(coldChecksSet TARGET OxC3_cold PROPERTY MSVC_RUNTIME_CHECKS SET)
get_property(hotDebugInfo TARGET OxC3_hot PROPERTY MSVC_DEBUG_INFORMATION_FORMAT)
get_property(coldDebugInfoSet TARGET OxC3_cold PROPERTY MSVC_DEBUG_INFORMATION_FORMAT SET)

if(MSVC AND (NOT hotChecksSet OR hotChecks))
	message(FATAL_ERROR "${TEST_CASE}: an optimized target keeps its MSVC runtime checks")
endif()

if(NOT MSVC AND hotChecksSet)
	message(FATAL_ERROR "${TEST_CASE}: a target outside MSVC had its runtime checks changed")
endif()

set(expectedDebugInfo "$<IF:$<CONFIG:Debug>,Embedded,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")

if(NOT hotDebugInfo STREQUAL expectedDebugInfo OR coldChecksSet OR coldDebugInfoSet)
	message(FATAL_ERROR "${TEST_CASE}: optimized Debug settings are missing from the target, or leaked into another")
endif()

set(warningsAsErrors "-Werror")

if(MSVC)
	set(warningsAsErrors "/WX")
endif()

# C4062 is an error on every OxC3 target under MSVC, and on none elsewhere (clang-cl would drop it).

set(wantsC4062 FALSE)

if(TEST_CASE STREQUAL "msvc")
	set(wantsC4062 TRUE)
endif()

foreach(target OxC3_owned OxC3 OxC3CLI OxC3_child)

	get_target_property(options ${target} COMPILE_OPTIONS)

	if(NOT options MATCHES "${warningsAsErrors}")
		message(FATAL_ERROR "Private build policy missing from ${target}")
	endif()

	set(hasC4062 FALSE)

	if(options MATCHES "/we4062")
		set(hasC4062 TRUE)
	endif()

	if(NOT hasC4062 STREQUAL wantsC4062)
		message(FATAL_ERROR "${TEST_CASE}: /we4062 on ${target} is ${hasC4062}, expected ${wantsC4062}")
	endif()
endforeach()

foreach(target third_party plain_consumer OxC3_imported OxC3_headers OxC3_utility)

	get_target_property(applied ${target} OXC3_BUILD_OPTIONS_APPLIED)

	if(applied)
		message(FATAL_ERROR "Build policy applied to excluded target ${target}")
	endif()
endforeach()

get_target_property(before OxC3_owned COMPILE_OPTIONS)
oxc3_apply_build_options("${CMAKE_CURRENT_SOURCE_DIR}")
get_target_property(after OxC3_owned COMPILE_OPTIONS)

if(NOT before STREQUAL after)
	message(FATAL_ERROR "Applying build policy twice changed the target")
endif()

get_target_property(linkOptions OxC3_owned LINK_OPTIONS)

if(EnableUBSAN AND NOT linkOptions MATCHES "-fsanitize=undefined.*-fno-sanitize=all")
	message(FATAL_ERROR "Private link policy overrides a target's local setting")
endif()

export(TARGETS OxC3_owned FILE "${CMAKE_BINARY_DIR}/exports.cmake")
]=])

function(read_target_flags buildFile target result)

	file(READ "${buildFile}" ninjaFile)
	string(FIND "${ninjaFile}" "build CMakeFiles/${target}.dir/" start)

	if(start LESS 0)
		message(FATAL_ERROR "No compile rule for ${target}")
	endif()

	string(SUBSTRING "${ninjaFile}" ${start} -1 rule)
	string(FIND "${rule}" "\n\n" end)
	string(SUBSTRING "${rule}" 0 ${end} rule)
	string(REGEX MATCH "FLAGS = [^\n]*" flags "${rule}")
	set(${result} "${flags}" PARENT_SCOPE)
endfunction()

foreach(testCase x64 arm wasm_scalar msvc clangcl)

	set(caseBinary "${TEST_BINARY_DIR}/${testCase}")

	execute_process(
		COMMAND "${CMAKE_COMMAND}" -S "${TEST_BINARY_DIR}/source" -B "${caseBinary}" -G Ninja
			"-DCMAKE_MAKE_PROGRAM=${testNinja}" -DCMAKE_BUILD_TYPE=Release
			"-DOXC3_SOURCE_DIR=${oxc3Source}" "-DTEST_CASE=${testCase}"
		RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors
	)

	if(NOT status EQUAL 0)
		message(FATAL_ERROR "${testCase} configure failed:\n${output}\n${errors}")
	endif()

	read_target_flags("${caseBinary}/build.ninja" OxC3_owned ownedFlags)

	set(policyFlags "-fsanitize=undefined.*-fno-sanitize=all")
	set(consumerOwnFlag "-ffp-contract=fast")

	if(testCase MATCHES "^(msvc|clangcl)$")
		set(policyFlags "/WX.*-fno-sanitize=all")
		set(consumerOwnFlag "/fp:fast")
	endif()

	if(NOT ownedFlags MATCHES "${policyFlags}")
		message(FATAL_ERROR "${testCase}: private compile policy overrides a local setting: ${ownedFlags}")
	endif()

	if(ownedFlags MATCHES "${consumerOwnFlag}.*(fp-contract|/fp:)")
		message(FATAL_ERROR "${testCase}: OxC3's own compile line sets the floating point model: ${ownedFlags}")
	endif()

	if(testCase STREQUAL "wasm_scalar" AND NOT ownedFlags MATCHES "-O3.*-DKEEP_C_RELEASE_FLAG.*-O2")
		message(FATAL_ERROR "wasm optimization override lost or replaced caller flags: ${ownedFlags}")
	endif()

	read_target_flags("${caseBinary}/build.ninja" plain_consumer consumerFlags)

	if(consumerFlags MATCHES "-Werror|/WX|/we4062|-fsanitize=undefined|-fno-sanitize=all")
		message(FATAL_ERROR "${testCase}: private flags reached a consumer: ${consumerFlags}")
	endif()

	if(NOT consumerFlags MATCHES "${consumerOwnFlag}" OR consumerFlags MATCHES "${consumerOwnFlag}.*(fp-contract|/fp:)")
		message(FATAL_ERROR "${testCase}: OxC3 changes a consumer's floating point model: ${consumerFlags}")
	endif()

	file(READ "${caseBinary}/exports.cmake" exports)

	if(exports MATCHES "-Werror|/we4062|-fsanitize|LINK_ONLY")
		message(FATAL_ERROR "${testCase}: private policy leaked into the exported interface")
	endif()

	message(STATUS "${testCase}: flags, overrides, recursion and export privacy passed")
endforeach()

# Only the optimized target changes in Debug, and Release is the same for both.
# MSVC never sees /Od next to /O2 (D9025); elsewhere -O2 has to come after the Debug default.

foreach(testCase x64 arm wasm_scalar msvc clangcl)

	set(debugBinary "${TEST_BINARY_DIR}/${testCase}_debug")

	execute_process(
		COMMAND "${CMAKE_COMMAND}" -S "${TEST_BINARY_DIR}/source" -B "${debugBinary}" -G Ninja
			"-DCMAKE_MAKE_PROGRAM=${testNinja}" -DCMAKE_BUILD_TYPE=Debug
			"-DOXC3_SOURCE_DIR=${oxc3Source}" "-DTEST_CASE=${testCase}"
		RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors
	)

	if(NOT status EQUAL 0)
		message(FATAL_ERROR "${testCase} Debug configure failed:\n${output}\n${errors}")
	endif()

	set(hotFlags "-O0.* -O2")
	set(coldFlags "-O0")
	set(optimizeFlags "-O2")

	if(testCase MATCHES "^(msvc|clangcl)$")
		set(hotFlags "/O2 /Ob2")
		set(coldFlags "/Od.* /Ob0")
		set(optimizeFlags "/O2")
	endif()

	read_target_flags("${debugBinary}/build.ninja" OxC3_hot debugHot)
	read_target_flags("${debugBinary}/build.ninja" OxC3_cold debugCold)

	if(NOT debugHot MATCHES "${hotFlags}" OR (testCase MATCHES "^(msvc|clangcl)$" AND debugHot MATCHES "/Od|/Ob0|/RTC"))
		message(FATAL_ERROR "${testCase}: the optimized target isn't optimized properly in Debug: ${debugHot}")
	endif()

	if(NOT debugCold MATCHES "${coldFlags}" OR debugCold MATCHES "${optimizeFlags}" OR debugCold MATCHES "/RTC")
		message(FATAL_ERROR "${testCase}: a target that didn't ask is optimized in Debug, or lost its flags: ${debugCold}")
	endif()

	read_target_flags("${TEST_BINARY_DIR}/${testCase}/build.ninja" OxC3_hot releaseHot)
	read_target_flags("${TEST_BINARY_DIR}/${testCase}/build.ninja" OxC3_cold releaseCold)

	if(NOT releaseHot STREQUAL releaseCold)
		message(FATAL_ERROR "${testCase}: Release flags differ between targets: ${releaseHot} / ${releaseCold}")
	endif()

	message(STATUS "${testCase}: optimized Debug target passed")
endforeach()
