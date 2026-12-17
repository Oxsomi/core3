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

# Checks each verdict of cmake/run_test.cmake against a command that prints a line and exits with a known code.
# A pass writes the stamp, a skip lets the build go on without one, and a failure fails the build without one.
# The stamp is written before every case, so a stale one has to be removed as well.
#
#   cmake -DPYTHON=<python> -DSKIP_CODE=<code> -P run_test_verdicts.cmake

set(runTest "${CMAKE_CURRENT_LIST_DIR}/../../../cmake/run_test.cmake")
set(stamp "${CMAKE_CURRENT_BINARY_DIR}/run_test_verdicts.passed")

# Name, exit code, extra options (- for none), whether the run has to fail, whether the stamp has to exist afterwards.
# The command prints "report" on stdout, without a semicolon since the command line is a list.

set(cases
	"pass|0|-|0|1"
	"expect matched|0|-DTEST_EXPECT=rep.rt|0|1"
	"expect missed|0|-DTEST_EXPECT=absent|1|0"
	"fail on matched|0|-DTEST_FAIL_ON=rep.rt|1|0"
	"skip|${SKIP_CODE}|-|0|0"
	"skip with fail on matched|${SKIP_CODE}|-DTEST_FAIL_ON=rep.rt|1|0"
	"skip with expect missed|${SKIP_CODE}|-DTEST_EXPECT=absent|0|0"
	"fail|1|-|1|0"
)

foreach(case ${cases})

	string(REPLACE "|" ";" case "${case}")
	list(GET case 0 name)
	list(GET case 1 exitCode)
	list(GET case 2 options)
	list(GET case 3 expectFailure)
	list(GET case 4 expectStamp)

	if(options STREQUAL "-")
		set(options "")
	endif()

	file(TOUCH "${stamp}")

	execute_process(
		COMMAND ${CMAKE_COMMAND}
			"-DTEST_COMMAND=${PYTHON}|-c|print('report') or exit(${exitCode})" -DTEST_NAME=verdict
			-DTEST_STAMP=${stamp} -DTEST_SKIP_CODE=${SKIP_CODE} ${options} -P "${runTest}"
		RESULT_VARIABLE result
		OUTPUT_QUIET
		ERROR_QUIET
	)

	if(expectFailure AND result EQUAL 0)
		message(FATAL_ERROR "${name}: passed the run, it has to fail it")
	elseif(NOT expectFailure AND NOT result EQUAL 0)
		message(FATAL_ERROR "${name}: failed the run (${result})")
	endif()

	if(expectStamp AND NOT EXISTS "${stamp}")
		message(FATAL_ERROR "${name}: left no stamp")
	elseif(NOT expectStamp AND EXISTS "${stamp}")
		message(FATAL_ERROR "${name}: left a stamp")
	endif()

endforeach()

file(REMOVE "${stamp}")
message(STATUS "run_test.cmake: pass, skip and fail verdicts hold")
