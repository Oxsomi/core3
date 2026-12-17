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

# source_identity.py
# Prints the source identity of a tree as one JSON object: the commit it holds,
# whether the tree is dirty, and the hash of its dirty content.

import argparse
import hashlib
import json
import os
import subprocess
import sys


def git(root, args):
	result = subprocess.run(["git"] + args, cwd = root, capture_output = True)

	if result.returncode != 0:
		raise RuntimeError(result.stderr.decode("utf-8", "replace").strip())

	return result.stdout


def untracked_files(root):
	# NUL separated paths, byte sorted, of untracked non-ignored files.
	paths = git(root, ["ls-files", "--others", "--exclude-standard", "-z"]).split(b"\0")
	return sorted(path for path in paths if path)


def dirty_hash(root):
	# The bytes of the diff against HEAD, then for every untracked file
	# its path, a NUL, the content id or link target hash and a newline. Git hashes
	# the file itself, with the repo's own filters and object format.
	digest = hashlib.sha256()
	digest.update(git(root, ["diff", "HEAD", "--binary", "--full-index", "--no-ext-diff", "--no-textconv"]))

	for path in untracked_files(root):
		name = os.fsdecode(path)
		digest.update(path + b"\0")
		full_path = os.path.join(root, name)

		if os.path.islink(full_path):
			link = os.fsencode(os.readlink(full_path))
			digest.update(b"link:" + hashlib.sha256(link).hexdigest().encode("ascii"))
		else:
			digest.update(git(root, ["hash-object", f"--path={name}", "--", name]).strip())
		digest.update(b"\n")

	return digest.hexdigest()


def identity(root, version):

	if not os.path.exists(os.path.join(root, ".git")):
		return {"schema": 1, "version": version, "commit": "unknown", "dirty": False, "dirtyHash": ""}

	commit = git(root, ["rev-parse", "HEAD"]).decode("ascii").strip()
	dirty = bool(git(root, ["status", "--porcelain", "--untracked-files=all"]))

	return {
		"schema": 1,
		"version": version,
		"commit": commit,
		"dirty": dirty,
		"dirtyHash": dirty_hash(root) if dirty else ""
	}


def main():

	parser = argparse.ArgumentParser(description = "Print the source identity of a tree as JSON.")
	parser.add_argument("root")
	parser.add_argument("--version", required = True)
	args = parser.parse_args()

	if not os.path.isdir(args.root):
		print(f"source_identity: {args.root} is not a directory", file = sys.stderr)
		return 1

	try:
		info = identity(args.root, args.version)
	except (RuntimeError, OSError) as error:
		print(f"source_identity: {error}", file = sys.stderr)
		return 1

	print(json.dumps(info))
	return 0


if __name__ == "__main__":
	sys.exit(main())
