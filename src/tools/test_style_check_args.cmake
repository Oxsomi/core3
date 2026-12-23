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

# Every argument oxc3_add_style_check refuses, checked by its message.
#
#   cmake -P test_style_check_args.cmake
#
# Without STYLE_CASE this runs one child cmake per row, because a refusal is a FATAL_ERROR.
# The refusals come before the targets are made, so script mode reaches all of them.

cmake_minimum_required(VERSION 3.26.0)

if(DEFINED STYLE_CASE)
	include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/oxc3.cmake")
	oxc3_add_style_check(${STYLE_CASE})
	message(FATAL_ERROR "oxc3_add_style_check accepted: ${STYLE_CASE}")
endif()

function(expect_refusal row arguments message)

	execute_process(
		COMMAND "${CMAKE_COMMAND}" "-DSTYLE_CASE=${arguments}" -P "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
		WORKING_DIRECTORY "${CMAKE_CURRENT_FUNCTION_LIST_DIR}"
		RESULT_VARIABLE result
		ERROR_VARIABLE output
		OUTPUT_QUIET
	)

	# CMake wraps a long message, so the line breaks are folded back into single spaces.
	string(REGEX REPLACE "[ \n]+" " " output "${output}")
	string(FIND "${output}" "${message}" found)

	if(result EQUAL 0 OR found EQUAL -1)
		message(SEND_ERROR "${row}: expected '${message}', got: ${output}")
	endif()

endfunction()

expect_refusal("unknown argument" "NAME;a;ROOT;.;BOGUS" "unrecognized arguments: BOGUS")
expect_refusal("argument without a value" "NAME;a;ROOT;.;CONFIG" "arguments missing a value: CONFIG")
expect_refusal("missing NAME" "ROOT;." "'NAME' argument required.")
expect_refusal("missing ROOT" "NAME;a" "'ROOT' argument required.")
expect_refusal("absent ROOT folder" "NAME;a;ROOT;absent" "'ROOT' folder not present.")
expect_refusal("ROOT is a file" "NAME;a;ROOT;CMakeLists.txt" "'ROOT' folder not present.")
