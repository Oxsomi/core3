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
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_style.py ${CMAKE_SOURCE_DIR} --no-todo-report
	WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
	COMMENT "OxC3 style check"
	VERBATIM
)

set_target_properties(check_style PROPERTIES FOLDER Oxsomi/tools)

if(EnableTests AND Python3_Interpreter_FOUND)
	add_test(
		NAME OxC3_style_test
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_check_style.py"
	)
endif()

if(EnableTests)
	add_test(
		NAME OxC3_style_args_test
		COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/test_style_check_args.cmake"
	)
endif()

add_custom_target(check_docs ALL
	COMMAND ${CMAKE_COMMAND} -E echo "-- Running OxC3 docs check..."
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_check_docs.py
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_docs.py ${CMAKE_SOURCE_DIR}
	WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
	COMMENT "OxC3 docs check"
	VERBATIM
)

set_target_properties(check_docs PROPERTIES FOLDER Oxsomi/tools)

if(EnableTests AND Python3_Interpreter_FOUND)
	add_test(
		NAME OxC3_docs_test
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_check_docs.py"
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

# A suite run after building is judged by cmake/run_test.cmake, so its verdicts get a test of their own.
# It runs under ctest only, since a test runs after building only when it hangs off a target and this one has none.

if(EnableTests AND OxC3TestExecutables AND Python3_Interpreter_FOUND)
	oxc3_add_test_command(
		NAME        OxC3_run_test_test
		FOLDER      Oxsomi/test/tools
		WORKING_DIR ${CMAKE_CURRENT_BINARY_DIR}
		COMMAND     ${CMAKE_COMMAND} -DPYTHON=${Python3_EXECUTABLE} -DSKIP_CODE=${OXC3_TEST_SKIPPED}
					-P ${CMAKE_CURRENT_SOURCE_DIR}/test/run_test_verdicts.cmake
	)
endif()

if(EnableOxC3CLI)
	add_subdirectory(oxc3_cli)
endif()
