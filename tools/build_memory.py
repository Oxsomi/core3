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

# Runs a command and shows how much memory the machine uses meanwhile, and at the end the peak and what was being built.
#
#   python tools/build_memory.py python build.py -mode Release
#
# On Windows that is physical memory and what programs asked for (committed). More committed than there is memory means
# that Windows had to page to disk, which is what makes a build slow.
# On Linux it is what the container (or else the machine) can't give back, so without the file cache.

import ctypes
import os
import subprocess
import sys
import threading
import time

GIB = 1 << 30
EVERY = 30		# seconds between two lines in the log

class MemoryStatus(ctypes.Structure):
	_fields_ = [ ("length", ctypes.c_ulong), ("load", ctypes.c_ulong) ] + [
		(name, ctypes.c_ulonglong) for name in (
			"totalPhys", "availPhys", "totalCommit", "availCommit", "totalVirtual", "availVirtual", "availExtended"
		)
	]

def readNumbers(path):
	with open(path) as f:
		return { p[0].rstrip(":"): int(p[1]) for p in map(str.split, f) if len(p) > 1 }

def memory():
	"""(memory in use, total, committed or None) in bytes."""

	if os.name == "nt":
		status = MemoryStatus()
		status.length = ctypes.sizeof(status)
		ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
		return status.totalPhys - status.availPhys, status.totalPhys, status.totalCommit - status.availCommit

	info = readNumbers("/proc/meminfo")
	total = info["MemTotal"] * 1024
	group = "/sys/fs/cgroup"

	if os.path.isfile(f"{group}/memory.max"):

		stat = readNumbers(f"{group}/memory.stat")

		with open(f"{group}/memory.max") as f:
			limit = f.read().strip()

		return stat["anon"] + stat["shmem"], total if limit == "max" else int(limit), None

	return total - info["MemAvailable"] * 1024, total, None

def text(sample):
	used, total, committed = sample
	return f"{used / GIB:.1f} of {total / GIB:.1f} GiB" + (f", {committed / GIB:.1f} GiB committed" if committed else "")

def main():

	if len(sys.argv) < 2:
		sys.exit("Usage: python tools/build_memory.py <command> [arguments]")

	start = time.monotonic()
	before = memory()
	peaks = {}
	last = [ "" ]
	done = threading.Event()

	def clock():
		seconds = int(time.monotonic() - start)
		return f"{seconds // 60}:{seconds % 60:02}"

	def watch():

		shown = 0

		while not done.is_set():

			sample = memory()

			for i, name in (0, "in use"), (2, "committed"):
				if sample[i] is not None and sample[i] > peaks.get(name, (0,))[0]:
					peaks[name] = (sample[i], clock(), last[0])

			if time.monotonic() - shown >= EVERY:
				print(f"-- Memory at {clock()}: {text(sample)}", flush=True)
				shown = time.monotonic()

			done.wait(0.5)

	print(f"-- Memory before: {text(before)}", flush=True)

	process = subprocess.Popen(sys.argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
	watcher = threading.Thread(target=watch, daemon=True)
	watcher.start()

	for line in process.stdout:

		sys.stdout.buffer.write(line)
		sys.stdout.buffer.flush()

		if line.strip():
			last[0] = line.decode("utf-8", "replace").strip()[:120]

	result = process.wait()
	done.set()
	watcher.join()

	lines = [ f"Memory before: {text(before)}" ]

	for name, (value, at, what) in peaks.items():
		lines.append(f"Peak {name}: {value / GIB:.1f} GiB at {at}, around `{what}`")

	if os.path.isfile("/sys/fs/cgroup/memory.events"):
		lines.append(f"Killed for lack of memory: {readNumbers('/sys/fs/cgroup/memory.events').get('oom_kill', 0)}")

	lines.append(f"Took {clock()} on {os.cpu_count()} cores")
	command = " ".join(sys.argv[1:])
	print("\n".join("-- " + line for line in lines), flush=True)

	if os.environ.get("GITHUB_STEP_SUMMARY"):
		with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
			f.write(f"### Memory: `{command[:60]}`\n\n" + "\n".join("- " + line for line in lines) + "\n\n")

	return result

if __name__ == "__main__":
	sys.exit(main())
