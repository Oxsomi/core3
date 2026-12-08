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

find_package(Python3)

add_custom_target(check_style ALL
	COMMAND ${CMAKE_COMMAND} -E echo "-- Running OxC3 style check..."
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_check_style.py
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_lane_gen.py
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_style.py ${CMAKE_SOURCE_DIR} --no-todo-report
	WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
	COMMENT "OxC3 style check"
	VERBATIM
)

set_target_properties(check_style PROPERTIES FOLDER Oxsomi/tools)

# The lane kernels' C and HLSL forms are committed, so a build without Python still has them.
# A build with it makes them again when a lane source, a constant it names or the generator changes, before anything that
# includes them compiles.
# The generator writes only an output that changed, so a current checkout is never written to.

if(Python3_Interpreter_FOUND)

	set(laneGen "${CMAKE_CURRENT_SOURCE_DIR}/lane_gen.py")
	set(laneStamp "${CMAKE_CURRENT_BINARY_DIR}/lane_gen.stamp")

	execute_process(
		COMMAND ${Python3_EXECUTABLE} ${laneGen} --sources OUTPUT_VARIABLE laneSources OUTPUT_STRIP_TRAILING_WHITESPACE
		COMMAND_ERROR_IS_FATAL ANY
	)

	execute_process(
		COMMAND ${Python3_EXECUTABLE} ${laneGen} --outputs OUTPUT_VARIABLE laneOutputs OUTPUT_STRIP_TRAILING_WHITESPACE
		COMMAND_ERROR_IS_FATAL ANY
	)

	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${laneGen})

	add_custom_command(
		OUTPUT ${laneStamp}
		BYPRODUCTS ${laneOutputs}
		COMMAND ${Python3_EXECUTABLE} ${laneGen}
		COMMAND ${CMAKE_COMMAND} -E touch ${laneStamp}
		DEPENDS ${laneSources} ${laneGen}
		COMMENT "Generating the lane kernels"
		VERBATIM
	)

	add_custom_target(OxC3_lane_gen DEPENDS ${laneStamp})
	set_target_properties(OxC3_lane_gen PROPERTIES FOLDER Oxsomi/tools)

	add_dependencies(check_style OxC3_lane_gen)
	add_dependencies(OxC3_types_math OxC3_lane_gen)
	add_dependencies(OxC3_types_math_optimized OxC3_lane_gen)
endif()

if(EnableTests AND Python3_Interpreter_FOUND)
	add_test(
		NAME OxC3_style_test
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_check_style.py"
	)

	add_test(
		NAME OxC3_lane_gen_test
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_lane_gen.py"
	)

	add_test(
		NAME OxC3_build_common_test
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_build_common.py"
	)
endif()

# The generated oxc:: wrappers are committed, so nobody needs the generator to read them.
# This catches the case where the C header they're derived from changed and they weren't regenerated.

add_custom_target(check_generated_hpp ALL
	COMMAND ${CMAKE_COMMAND} -E echo "-- Checking generated C++ wrappers are up to date..."
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/generate_hpp.py --check
	WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
	COMMENT "OxC3 generated header check"
	VERBATIM
)

set_target_properties(check_generated_hpp PROPERTIES FOLDER Oxsomi/tools)

if(EnableOxC3CLI)
	add_subdirectory(oxc3_cli)
endif()
