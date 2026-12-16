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
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

# python test_build.py
# The ctest command build.py assembles, and what CTest makes of it in a folder without tests and in one with a
# passing test.

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import build

NO_TESTS = "--no-tests=error"

def ctestArgs(labels = None, exclude = None, asan = "False", testDir = "tree", testMode = "Debug"):

	return build.ctestCommand(
		argparse.Namespace(ctest_labels = labels, ctest_exclude_labels = exclude, asan = asan, ubsan = "False"),
		testDir, testMode)

class CommandTests(unittest.TestCase):

	def assertRunFlags(self, command):
		self.assertEqual(command[0], "ctest")
		self.assertIn("--output-on-failure", command)
		self.assertEqual(command.count(NO_TESTS), 1)

	def test_no_filter_still_fails_a_run_discovering_no_tests(self):
		self.assertRunFlags(ctestArgs())

	def test_include_filter(self):
		command = ctestArgs(labels = "gpu")
		self.assertRunFlags(command)
		self.assertEqual(command[command.index("-L") + 1], "gpu")
		self.assertNotIn("-LE", command)

	def test_exclude_filter(self):
		command = ctestArgs(exclude = "gpu")
		self.assertRunFlags(command)
		self.assertEqual(command[command.index("-LE") + 1], "gpu")
		self.assertNotIn("-L", command)

	def test_both_filters(self):
		command = ctestArgs(labels = "gpu", exclude = "slow")
		self.assertRunFlags(command)
		self.assertEqual(command[command.index("-L") + 1], "gpu")
		self.assertEqual(command[command.index("-LE") + 1], "slow")

	def test_mode_and_timeout_stay_put(self):
		command = ctestArgs()
		self.assertEqual(command[command.index("-C") + 1], "Debug")
		self.assertEqual(command[command.index("--timeout") + 1], "900")
		sanitized = ctestArgs(asan = "True")
		self.assertEqual(sanitized[sanitized.index("--timeout") + 1], "2400")

class CTestRunTests(unittest.TestCase):

	def setUp(self):

		temp = tempfile.TemporaryDirectory(prefix = "oxc3_ctest_")
		self.addCleanup(temp.cleanup)
		self.emptyDir = os.path.join(temp.name, "empty")
		self.passDir = os.path.join(temp.name, "pass")
		os.makedirs(self.emptyDir)
		os.makedirs(self.passDir)

		cmake = shutil.which("cmake")
		self.assertIsNotNone(cmake, "the passing fixture runs cmake -E echo")

		with open(os.path.join(self.passDir, "CTestTestfile.cmake"), "w", encoding = "utf-8") as file:
			file.write(f"add_test(trivial_pass {cmake.replace(os.sep, '/')} -E echo passing)\n")

	def runCtest(self, testDir, labels = None, exclude = None):

		return subprocess.run(
			ctestArgs(labels = labels, exclude = exclude, testDir = testDir),
			capture_output = True, text = True, timeout = 120).returncode

	def test_folder_without_tests_fails_the_run(self):
		self.assertNotEqual(self.runCtest(self.emptyDir), 0)

	def test_filter_matching_nothing_fails_the_run(self):
		self.assertNotEqual(self.runCtest(self.passDir, labels = "no_such_label"), 0)

	def test_passing_fixture_succeeds(self):
		self.assertEqual(self.runCtest(self.passDir), 0)

if __name__ == "__main__":
	unittest.main()
