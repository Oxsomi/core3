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

# python tools/test_build_common.py
# Which edits send a dependency back through conan create, with conan itself replaced by a call counter,
# and which builds of a sanitizer recipe consumer carry that recipe's revision in their package id.

import importlib.util
import os
import shutil
import sys
import tempfile
import types
import unittest
from unittest import mock

TREE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

sys.path.insert(0, TREE)

import build_common

SANITIZED = "-o enableASAN=True -o enableUBSAN=True"
UNSANITIZED = "-o enableASAN=False -o enableUBSAN=False"

def write(path, text):

	os.makedirs(os.path.dirname(path), exist_ok=True)

	with open(path, "w", encoding="utf-8") as f:
		f.write(text)

class SharedRecipes(unittest.TestCase):
	"""A scratch tree with the sanitizer recipe, a package that loads it and one that doesn't."""

	def setUp(self):

		self.root = tempfile.mkdtemp()
		self.addCleanup(shutil.rmtree, self.root)

		patcher = mock.patch.object(build_common, "ROOT", self.root)
		patcher.start()
		self.addCleanup(patcher.stop)

		self.sanitizers = os.path.join(self.root, "packages", "sanitizers", "conanfile.py")
		self.profile = os.path.join(self.root, "profile")

		write(self.sanitizers, "def sanitizerFlags(conanfile, checks):\n\treturn []\n")
		write(self.profile, "[settings]\nos=Windows\n")

		write(
			os.path.join(self.root, "packages", "consumer", "conanfile.py"),
			"class Consumer:\n\tname = \"consumer\"\n\tpython_requires = \"oxc3_sanitizers/1.0\"\n"
		)

		write(os.path.join(self.root, "packages", "plain", "conanfile.py"), "class Plain:\n\tname = \"plain\"\n")

	def creates(self, package, options, editBetween):
		"""How many times two runs create `package`, with `editBetween` applied after the first."""

		calls = []
		cache = {}

		with mock.patch.object(build_common, "run", lambda cmd, **kwargs: calls.append(cmd)):
			build_common.conanCreateIfChanged(f"packages/{package}", self.profile, "Release", "", cache, options=options)
			editBetween()
			build_common.conanCreateIfChanged(f"packages/{package}", self.profile, "Release", "", cache, options=options)

		return len(calls)

	def editSanitizers(self):

		with open(self.sanitizers, "a", encoding="utf-8") as f:
			f.write("# edited\n")

	def test_unchanged_skips(self):
		self.assertEqual(self.creates("consumer", SANITIZED, lambda: None), 1)

	def test_sanitized_consumer_follows_the_shared_recipe(self):

		for options in (
			SANITIZED,
			"-o enableASAN=True -o enableUBSAN=False",
			"-o enableASAN=False -o enableUBSAN=True",
			"-c:h user.dxc:tablegen_dir=\"C:/x\" -o enableASAN=True -o enableUBSAN=True",
			"-o \"&:enableASAN=True\""
		):
			with self.subTest(options=options):
				self.assertEqual(self.creates("consumer", options, self.editSanitizers), 2)

	def test_unsanitized_build_ignores_the_shared_recipe(self):

		for options in ("", UNSANITIZED, "-c:h user.dxc:tablegen_dir=\"C:/x\""):
			with self.subTest(options=options):
				self.assertEqual(self.creates("consumer", options, self.editSanitizers), 1)

	def test_package_that_never_loads_it_ignores_the_shared_recipe(self):
		self.assertEqual(self.creates("plain", SANITIZED, self.editSanitizers), 1)

	def test_own_recipe_and_profile_still_count(self):

		recipe = os.path.join(self.root, "packages", "consumer", "conanfile.py")

		def editRecipe():
			with open(recipe, "a", encoding="utf-8") as f:
				f.write("# edited\n")

		def editProfile():
			with open(self.profile, "a", encoding="utf-8") as f:
				f.write("arch=armv8\n")

		self.assertEqual(self.creates("consumer", "", editRecipe), 2)
		self.assertEqual(self.creates("consumer", "", editProfile), 2)

	def test_bytecode_beside_a_recipe_is_not_part_of_it(self):

		def importRecipe():
			write(os.path.join(self.root, "packages", "sanitizers", "__pycache__", "conanfile.cpython-313.pyc"), "x")
			write(os.path.join(self.root, "packages", "consumer", "__pycache__", "conanfile.cpython-313.pyc"), "x")

		self.assertEqual(self.creates("consumer", SANITIZED, importRecipe), 1)

class TreeRecipes(unittest.TestCase):
	"""SHARED_RECIPES against the recipes in this tree, so a renamed python_requires can't drop out silently."""

	def test_consumers_name_the_sanitizer_recipe(self):

		folder, name, _ = build_common.SHARED_RECIPES[0]
		packages = os.path.join(TREE, "packages")

		self.assertTrue(os.path.isdir(os.path.join(TREE, folder)))

		for package in ("dxc", "spirv_reflect"):
			with self.subTest(package=package):
				self.assertIn(name, build_common.recipePythonRequires(os.path.join(packages, package)))

		self.assertNotIn(name, build_common.recipePythonRequires(os.path.join(packages, "openal_soft")))

	def test_only_sanitized_package_ids_follow_the_sanitizer_recipe(self):

		from conan import ConanFile
		from conan.api.model import RecipeReference
		from conan.internal.model.info import PythonRequiresInfo

		_, name, _ = build_common.SHARED_RECIPES[0]
		packages = os.path.join(TREE, "packages")
		ref = f"{name}/1.0#0123456789abcdef0123456789abcdef"

		consumers = [
			p for p in sorted(os.listdir(packages))
			if name in build_common.recipePythonRequires(os.path.join(packages, p))
		]

		self.assertIn("dxc", consumers)

		for package in consumers:

			spec = importlib.util.spec_from_file_location(f"recipe_{package}", os.path.join(packages, package, "conanfile.py"))
			module = importlib.util.module_from_spec(spec)

			with mock.patch.object(sys, "dont_write_bytecode", True):
				spec.loader.exec_module(module)

			recipe = next(
				c for c in vars(module).values()
				if isinstance(c, type) and issubclass(c, ConanFile) and c.__module__ == module.__name__
			)

			for asan, ubsan in ((True, False), (False, True), (True, True), (False, False)):
				with self.subTest(package=package, asan=asan, ubsan=ubsan):

					info = types.SimpleNamespace(
						options=types.SimpleNamespace(enableASAN=asan, enableUBSAN=ubsan),
						python_requires=PythonRequiresInfo({ RecipeReference.loads(ref): None }, "minor_mode")
					)

					recipe.package_id(types.SimpleNamespace(info=info))
					self.assertEqual(info.python_requires.serialize(), [ ref ] if asan or ubsan else [])

if __name__ == "__main__":
	unittest.main()
