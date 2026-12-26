#!/usr/bin/env python3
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

# Runs every test of a ctest json listing under Apple's leaks tool and fails on any leak except the known DXC
# output blob one.

import json
import os
import re
import signal
import subprocess
import sys
import tempfile

IGNORED = "hlsl::DxcCreateBlob"
STACK = re.compile(r"^STACK OF (\d+) INSTANCES? OF ", re.M)
SUMMARY = re.compile(r"^Process \d+: (\d+) leaks? for (\d+) total leaked bytes\.", re.M)

def analyse(text):

	# Returns (summary line or None, leaked stack groups that aren't ignored, ignored instance count).

	m = SUMMARY.search(text)

	if not m:
		return None, [], 0

	end = text.find("\nBinary Images:")
	body = text[m.end():end if end >= 0 else len(text)]
	parts = STACK.split(body)
	kept, ignored = [], 0

	for i in range(1, len(parts), 2):

		count, block = int(parts[i]), parts[i + 1]

		if IGNORED in block.split("====")[0]:
			ignored += count
		else:
			kept.append(block)

	# Leaks without a stack group can't be told apart, so they count.

	if int(m.group(1)) and len(parts) == 1:
		kept.append(body)

	return m.group(0), kept, ignored

def release(text):

	# On macOS ARM64 leaks exits after its report but leaves the process it examined stopped, which keeps the
	# step's output open and the job from finishing. Let each one it named carry on and end.

	for pid in {int(x) for x in re.findall(r"^Process (\d+): \d+ leaks? for \d+ total leaked bytes\.", text, re.M)}:
		for sig in (signal.SIGCONT, signal.SIGKILL):
			try:
				os.kill(pid, sig)
			except OSError:
				pass

def main():

	with open(sys.argv[1]) as f:
		tests = json.load(f).get("tests", [])

	if not tests:
		print("::error::the ctest listing has no tests")
		sys.exit(1)

	failed = []

	for t in tests:

		env, cwd = dict(os.environ, MallocStackLogging="1"), None

		if any(p["name"] == "LABELS" and "leak_self_check" in p["value"] for p in t.get("properties", [])):
			print(f"skip {t['name']} (leaks on purpose)", flush=True)
			continue

		# leaks would only examine the interpreter, never OxC3, and on macOS ARM64 it can't examine it at all.

		if re.fullmatch(r"python[0-9.]*", os.path.basename(t["command"][0])):
			print(f"skip {t['name']} (runs under Python)", flush=True)
			continue

		for p in t.get("properties", []):

			if p["name"] == "WORKING_DIRECTORY":
				cwd = p["value"]

			elif p["name"] == "ENVIRONMENT":
				for kv in p["value"]:
					k, _, v = kv.partition("=")
					env[k] = v

		# A file rather than a pipe: the examined process inherits it, and a pipe stays open while it is stopped.

		with tempfile.TemporaryFile(mode="w+", errors="replace") as out:

			proc = subprocess.Popen(
				["leaks", "--atExit", "--"] + t["command"], cwd=cwd, env=env, stdout=out, stderr=subprocess.STDOUT,
				start_new_session=True
			)

			try:
				rc = proc.wait(timeout=1500)

			except subprocess.TimeoutExpired:

				# A killed leaks names nothing, so end everything it started.

				rc = "timeout"

				for sig in (signal.SIGCONT, signal.SIGKILL):
					try:
						os.killpg(proc.pid, sig)
					except OSError:
						pass

				proc.wait()

			out.seek(0)
			text = out.read()

		release(text)

		summary, kept, ignored = analyse(text)

		# leaks exits 1 when it found any leak, so 1 is fine when every leak was the ignored one.

		ok = summary is not None and not kept and (rc == 0 or (rc == 1 and ignored > 0))

		print(
			f"{'ok  ' if ok else 'FAIL'} {t['name']}: rc {rc}, {summary or 'no leaks summary'}"
			f" ({ignored} DXC blob instances ignored)", flush=True
		)

		if not ok:
			failed.append(t["name"])
			print(f"::group::full leaks report of {t['name']}")
			print(text)
			print("::endgroup::")
			print(f"::error::{t['name']} leaks memory ({len(kept)} stack groups besides the ignored one)")

	if failed:
		print("Leaking tests: " + ", ".join(failed))
		sys.exit(1)

if __name__ == "__main__":
	main()
