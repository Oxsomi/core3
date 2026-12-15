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

# test_source_identity.py

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

import source_identity


def git(root, *args):
	return subprocess.run(["git", *args], cwd = root, capture_output = True, check = True).stdout


def write(root, name, data):
	with open(os.path.join(root, name), "wb") as handle:
		handle.write(data)


class SourceIdentityTests(unittest.TestCase):

	def setUp(self):
		self.root = tempfile.mkdtemp()
		self.addCleanup(shutil.rmtree, self.root, True)

	def repo(self, name, object_format = "sha1"):
		path = os.path.join(self.root, name)
		git(self.root, "init", "-q", f"--object-format={object_format}", path)
		write(path, "a.txt", b"one\n")
		write(path, "b.bin", bytes(range(256)))
		git(path, "add", "a.txt", "b.bin")
		git(path, "-c", "user.name=test", "-c", "user.email=test@example", "commit", "-qm", "one")
		return path

	def pair(self, name):
		git(self.root, "clone", "-q", self.repo(name), name + "_clone")
		return os.path.join(self.root, name), os.path.join(self.root, name + "_clone")

	def hash(self, path):
		return source_identity.identity(path, "1.0")["dirtyHash"]

	def test_commit(self):
		repo = self.repo("clean")
		head = git(repo, "rev-parse", "HEAD").decode().strip()
		record = {"schema": 1, "version": "3.2.107", "commit": head, "dirty": False, "dirtyHash": ""}
		self.assertEqual(source_identity.identity(repo, "3.2.107"), record)
		record["commit"] = "unknown"
		plain = os.path.join(self.root, "none")
		os.mkdir(plain)
		self.assertEqual(source_identity.identity(plain, "3.2.107"), record)
		self.assertRegex(source_identity.identity(self.repo("sha256", "sha256"), "1.0")["commit"], "^[0-9a-f]{64}$")
		git(self.root, "init", "-q", "empty")
		command = [sys.executable, source_identity.__file__, os.path.join(self.root, "empty"), "--version", "1.0"]
		self.assertNotEqual(subprocess.run(command, capture_output = True).returncode, 0)

	def test_dirty_hash(self):
		repo = self.repo("binary")
		write(repo, "b.bin", bytes(range(255, -1, -1)))
		expected = hashlib.sha256(git(repo, "diff", "HEAD", "--binary", "--full-index")).hexdigest()
		self.assertEqual(self.hash(repo), expected)
		write(repo, "u.txt", b"new\n")
		self.assertNotEqual(self.hash(repo), expected)

	def test_untracked_link(self):
		repo = self.repo("link")
		path = os.path.join(repo, "asset")

		try:
			os.symlink("missing", path)
		except (OSError, NotImplementedError) as error:
			self.skipTest(str(error))

		first = self.hash(repo)
		os.unlink(path)
		os.symlink("different", path)
		self.assertNotEqual(first, self.hash(repo))

	def test_untracked_option_like_name(self):
		repo = self.repo("option_name")
		write(repo, "-asset", b"x\n")
		expected = hashlib.sha256(git(repo, "diff", "HEAD", "--binary", "--full-index")).hexdigest()
		self.assertNotEqual(self.hash(repo), expected)

	def test_untracked_not_hidden_by_config(self):
		repo = self.repo("hidden_untracked")
		git(repo, "config", "status.showUntrackedFiles", "no")
		write(repo, "u.txt", b"new\n")
		record = source_identity.identity(repo, "1.0")
		self.assertEqual(record["dirty"], True)
		self.assertNotEqual(record["dirtyHash"], "")

	def test_not_dirty(self):
		repo, other = self.pair("ignored")
		write(repo, ".git/info/exclude", b"ig.txt\n")
		write(repo, "ig.txt", b"x\n")
		git(other, "config", "core.autocrlf", "true")
		os.remove(os.path.join(other, "a.txt"))
		git(other, "checkout", "-q", "--", "a.txt")
		os.utime(os.path.join(other, "a.txt"), None)
		for path in (repo, other):
			self.assertEqual(source_identity.identity(path, "1.0")["dirty"], False, path)

	def test_same_change_same_hash(self):
		repo, other = self.pair("staged")
		write(repo, "a.txt", b"staged\n")
		write(other, "a.txt", b"staged\n")
		git(repo, "add", "a.txt")
		self.assertEqual(self.hash(repo), self.hash(other))
		repo, other = self.pair("autocrlf")
		git(other, "config", "core.autocrlf", "true")
		for name in ("a.txt", "u.txt"):
			write(repo, name, b"crlf\n")
			write(other, name, b"crlf\r\n")
		self.assertEqual(self.hash(repo), self.hash(other))


if __name__ == "__main__":
	unittest.main()
