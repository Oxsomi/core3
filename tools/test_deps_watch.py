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

# python tools/test_deps_watch.py
# The retry behavior of deps_watch.fetch and the AMD driver watch, with the network and the clock replaced.

import datetime
import email.message
import io
import os
import sys
import tempfile
import unittest
import urllib.error
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import deps_watch

class Response(io.BytesIO):
	def __enter__(self): return self
	def __exit__(self, *args): return False

def httpError(code, **headers):

	msg = email.message.Message()

	for k, v in headers.items():
		msg[k.replace("_", "-")] = v

	return urllib.error.HTTPError("https://api.github.com/x", code, "err", msg, io.BytesIO(b"{}"))

def run(outcomes):

	calls = []
	sleeps = []

	def urlopen(request, timeout = None):

		calls.append(request)
		outcome = outcomes[len(calls) - 1]

		if isinstance(outcome, Exception):
			raise outcome

		return Response(outcome)

	with mock.patch("urllib.request.urlopen", urlopen), mock.patch("time.sleep", sleeps.append):
		try:
			result = deps_watch.fetch("https://api.github.com/x")

		except urllib.error.HTTPError as e:
			result = e.code

	return result, len(calls), sleeps

class FetchRetries(unittest.TestCase):

	def test_server_error_waits_between_attempts(self):
		result, calls, sleeps = run([httpError(502), httpError(502), b'{"ok": 1}'])
		self.assertEqual((result, calls), ({ "ok": 1 }, 3))
		self.assertEqual(len(sleeps), 2)
		self.assertTrue(all(s > 0 for s in sleeps))

	def test_retry_after_is_honored_and_clamped(self):
		_, _, sleeps = run([httpError(429, Retry_After = "7"), httpError(429, Retry_After = "9999"), b"{}"])
		self.assertEqual(sleeps, [7, deps_watch.MAX_WAIT])

	def test_exhausted_rate_limit_403_retries(self):
		result, calls, sleeps = run([httpError(403, X_RateLimit_Remaining = "0"), b'{"ok": 1}'])
		self.assertEqual((result, calls, len(sleeps)), ({ "ok": 1 }, 2, 1))

	def test_plain_403_is_an_answer(self):
		result, calls, sleeps = run([httpError(403)])
		self.assertEqual((result, calls, sleeps), (403, 1, []))

	def test_404_is_an_answer(self):
		result, calls, sleeps = run([httpError(404)])
		self.assertEqual((result, calls, sleeps), (404, 1, []))

	def test_gives_up_after_three_attempts(self):
		result, calls, sleeps = run([httpError(503), httpError(503), httpError(503)])
		self.assertEqual((result, calls, len(sleeps)), (503, 3, 2))

NEW, MIDDLE, OLD = "RDNA3 and RDNA4", "RDNA1 and RDNA2", "Polaris and Vega"

class AmdDriver(unittest.TestCase):

	# released: { version: the driver versions its page names }, with "old" after the version for a page of Polaris' own

	def watch(self, branch, pin, released, today = datetime.date(2026, 12, 24), error = 404):

		def fetch(url, token = None, raw = False):

			for name, drivers in released.items():

				version, _, own = name.partition(" ")

				if url == deps_watch.amdNotes(version)[1 if own else 0]:
					return f"<h1>AMD Software: Adrenalin Edition {version} Driver Release Notes</h1>" + "".join(
						f"<li>Adrenalin Edition {version} Driver&nbsp;Version <b>{d}</b> for Windows (Driver Store Version 32.0.1.2)</li>"
						for d in drivers
					)

			raise httpError(error)

		class Today(datetime.date):
			@classmethod
			def today(cls): return today

		deps_watch.amdPage.cache_clear()

		with mock.patch("deps_watch.fetch", fetch), mock.patch("deps_watch.datetime.date", Today):
			return deps_watch.watchAmd({ "pin": pin, "branch_name": branch, "home": "home" })

	BOTH = { "26.12.1": ["26.20.31.05", "25.10.45.35"], "26.12.1 old": ["23.19.27.06"] }

	def test_nothing_newer(self):
		for branch in (NEW, MIDDLE, OLD):
			self.assertEqual(self.watch(branch, "26.12.1", self.BOTH)["newer"], [])

	def test_shared_release_is_for_both_rdna_branches_only(self):
		released = { **self.BOTH, "26.12.2": ["26.20.31.09", "25.10.45.39"] }
		self.assertEqual([ self.watch(b, "26.12.1", released)["newer"] for b in (NEW, MIDDLE, OLD) ], [["26.12.2"], ["26.12.2"], []])

	def test_release_that_skips_rdna1_and_rdna2(self):
		released = { **self.BOTH, "26.12.2": ["26.20.31.09"] }
		self.assertEqual([ self.watch(b, "26.12.1", released)["newer"] for b in (NEW, MIDDLE, OLD) ], [["26.12.2"], [], []])

	def test_polaris_has_its_own_page(self):
		released = { **self.BOTH, "27.1.1 old": ["23.19.28.01"] }
		today = datetime.date(2027, 1, 20)
		self.assertEqual([ self.watch(b, "26.12.1", released, today)["newer"] for b in (NEW, MIDDLE, OLD) ], [[], [], ["27.1.1"]])
		self.assertIn("POLARIS-VEGA", self.watch(OLD, "26.12.1", released, today)["url"])

	def test_polaris_on_the_shared_page(self):
		released = { **self.BOTH, "27.1.1": ["26.30.1.1", "25.10.50.1", "23.19.28.01"] }
		today = datetime.date(2027, 1, 20)
		self.assertEqual([ self.watch(b, "26.12.1", released, today)["latest"] for b in (NEW, MIDDLE, OLD) ], ["27.1.1"] * 3)

	def test_a_page_that_names_no_driver_counts(self):
		self.assertEqual(self.watch(MIDDLE, "26.12.1", { **self.BOTH, "26.12.2": [] })["newer"], ["26.12.2"])

	def test_double_digit_months_sort_as_numbers(self):
		released = { v: ["26.1.1.1", "25.1.1.1"] for v in ("26.9.2", "26.10.1", "26.11.1") }
		self.assertEqual(self.watch(NEW, "26.9.2", released, datetime.date(2026, 11, 5))["latest"], "26.11.1")

	def test_a_refusal_is_a_failed_query(self):
		with self.assertRaises(urllib.error.HTTPError):
			self.watch(NEW, "26.12.1", {}, error = 403)

	def test_a_moved_page_is_a_failed_query(self):
		with self.assertRaises(ValueError):
			self.watch(NEW, "26.12.1", { "26.12.2": ["26.20.31.09"] })

	def test_each_branch_is_pinned_to_its_oldest_card(self):

		with tempfile.TemporaryDirectory() as root:

			self.assertEqual(deps_watch.amdPins(root), [])
			os.mkdir(os.path.join(root, "docs"))

			with open(os.path.join(root, "docs", "device_matrix.md"), "w", encoding = "utf-8") as f:
				f.write(
					"| 1 | AMD Radeon RX 480 Graphics (RADV POLARIS10) | Vulkan | Linux x64 | Mesa 26.3.2 | a |\n"
					"| 2 | AMD Radeon RX 480 Graphics | Vulkan | Windows x64 | 26.5.2 (LLPC) | a |\n"
					"| 3 | AMD Radeon RX 5700 XT | D3D12 | Windows x64 | 26.11.2 | b |\n"
					"| 4 | AMD Radeon RX 6500 XT | D3D12 | Windows x64 | 26.9.2 | b |\n"
					"| 5 | AMD Radeon RX 7600 | D3D12 | Windows x64 | 26.12.1 | b |\n"
					"| 6 | AMD Radeon RX 9060 XT | Vulkan | Windows x64 | 26.12.1 (LLPC) | b |\n"
					"| 7 | Microsoft Basic Render Driver | D3D12 | Windows x64 | 20.0 | c |\n"
				)

			self.assertEqual(
				{ p["branch_name"]: p["pin"] for p in deps_watch.amdPins(root) },
				{ NEW: "26.12.1", MIDDLE: "26.9.2", OLD: "26.5.2" }
			)

if __name__ == "__main__":
	unittest.main()
