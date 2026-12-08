/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
*  This is called dual licensing.
*/

//types/math/test/test_types_math_hpp_vec2.cpp

//Each row checks a 2-wide wrapper member (vec2f.hpp / vec2i.hpp) or vec_cvt.hpp conversion against
// the C call it wraps; test_types_math_vec2f.c and _vec2i.c own the arithmetic itself.

#include "types/math/vec2f.hpp"
#include "types/math/vec2i.hpp"
#include "types/math/vec_cvt.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_hppVec2(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	//The wrappers share their names with the C vectors; these four pick the wrapper
	using oxc::F32x2;
	using oxc::I32x2;
	using oxc::F32x4;
	using oxc::I32x4;

	Test_setModule(t, "hppVec2");

	//========================= oxc::F32x2 =========================

	{
		const F32x2 a(3, 1);
		const F32x2 b(1, 2);

		//Construction: the wrapper has to hold exactly what the C it wraps holds

		Test_assert(t, "F32x2: default is zero", F32x2_eq2(F32x2().handle(), F32x2_zero));
		Test_assert(t, "F32x2: one", F32x2_eq2(F32x2::one().handle(), F32x2_one));
		Test_assert(t, "F32x2: broadcast", F32x2_eq2(F32x2(5).handle(), F32x2_xx2(5)));
		Test_assert(t, "F32x2: components", a.x() == F32x2_x(a.handle()) && a.y() == F32x2_y(a.handle()));
		Test_assert(t, "F32x2: indexing", a[0] == F32x2_get(a.handle(), 0) && a[1] == F32x2_get(a.handle(), 1));

		//The setters mutate in place, so the C call runs on a parallel copy and the two are compared

		{
			c::F32x2 craw = a.handle();
			F32x2 s = a;
			s.setX(9);
			F32x2_setRefX(&craw, 9);
			Test_assert(t, "F32x2: setX", F32x2_eq2(s.handle(), craw));
			s.setY(8);
			F32x2_setRefY(&craw, 8);
			Test_assert(t, "F32x2: setY", F32x2_eq2(s.handle(), craw));
			s.set(0, 7);
			F32x2_setRef(&craw, 0, 7);
			Test_assert(t, "F32x2: set", F32x2_eq2(s.handle(), craw));
		}

		{
			F32 buf[2] = { 3, 1 };
			Test_assert(t, "F32x2: load", F32x2_eq2(F32x2::load(buf).handle(), F32x2_load2(buf)));

			const F32x2 v(3, 1);
			F32 bufW[2] = { 0, 0 }, bufC[2] = { 0, 0 };
			v.store(bufW);
			F32x2_store2(bufC, v.handle());
			Test_assert(t, "F32x2: store", F32x2_eq2(F32x2_load2(bufW), F32x2_load2(bufC)));
		}
		//Arithmetic. The operands are deliberately asymmetric, so a swapped operand or a wrong function
		// shows up even where the two answers happen to be close

		Test_assert(t, "F32x2: add", F32x2_eq2((a + b).handle(), F32x2_add(a.handle(), b.handle())));
		Test_assert(t, "F32x2: sub", F32x2_eq2((a - b).handle(), F32x2_sub(a.handle(), b.handle())));
		Test_assert(t, "F32x2: mul", F32x2_eq2((a * b).handle(), F32x2_mul(a.handle(), b.handle())));
		Test_assert(t, "F32x2: div", F32x2_eq2((a / b).handle(), F32x2_div(a.handle(), b.handle())));
		Test_assert(t, "F32x2: negate", F32x2_eq2((-a).handle(), F32x2_negate(a.handle())));

		//Order matters for the non-commutative ones

		Test_assert(t, "F32x2: sub is lhs - rhs", F32x2_eq2((b - a).handle(), F32x2_sub(b.handle(), a.handle())));
		Test_assert(t, "F32x2: div is lhs / rhs", F32x2_eq2((b / a).handle(), F32x2_div(b.handle(), a.handle())));

		//Scalar forms, so `a * 2` doesn't need an explicit broadcast

		Test_assert(t, "F32x2: scalar mul", F32x2_eq2((a * 2.f).handle(), F32x2_mul(a.handle(), F32x2_xx2(2.f))));
		Test_assert(t, "F32x2: scalar div", F32x2_eq2((a / 2.f).handle(), F32x2_div(a.handle(), F32x2_xx2(2.f))));
		Test_assert(
			t, "F32x2: scalar mul commutes",
			F32x2_eq2((2.f * a).handle(), F32x2_mul(a.handle(), F32x2_xx2(2.f)))
		);

		{
			//Each op= must equal the C call on the value before the op
			F32x2 acc = a;
			F32x2 prev = acc;
			acc += b;
			Test_assert(t, "F32x2: +=", F32x2_eq2(acc.handle(), F32x2_add(prev.handle(), b.handle())));
			prev = acc;
			acc -= b;
			Test_assert(t, "F32x2: -=", F32x2_eq2(acc.handle(), F32x2_sub(prev.handle(), b.handle())));
			prev = acc;
			acc *= b;
			Test_assert(t, "F32x2: *=", F32x2_eq2(acc.handle(), F32x2_mul(prev.handle(), b.handle())));
			prev = acc;
			acc /= b;
			Test_assert(t, "F32x2: /=", F32x2_eq2(acc.handle(), F32x2_div(prev.handle(), b.handle())));
			prev = acc;
			acc *= 3.f;
			Test_assert(t, "F32x2: scalar *=", F32x2_eq2(acc.handle(), F32x2_mul(prev.handle(), F32x2_xx2(3.f))));
			prev = acc;
			acc /= 2.f;
			Test_assert(t, "F32x2: scalar /=", F32x2_eq2(acc.handle(), F32x2_div(prev.handle(), F32x2_xx2(2.f))));
		}

		//Geometry. The 2-wide C names carry no suffix, unlike the 4-wide's dot2/dot3/dot4

		Test_assert(t, "F32x2: dot", a.dot(b) == F32x2_dot(a.handle(), b.handle()));
		Test_assert(t, "F32x2: sqLen", a.sqLen() == F32x2_sqLen(a.handle()));
		Test_assert(t, "F32x2: len", a.len() == F32x2_len(a.handle()));
		Test_assert(t, "F32x2: normalize", F32x2_eq2(a.normalize().handle(), F32x2_normalize(a.handle())));

		//Component-wise helpers. Each against the C call on the same operand

		const F32x2 un(-1, 2);
		Test_assert(t, "F32x2: abs", F32x2_eq2(un.abs().handle(), F32x2_abs(un.handle())));

		const F32x2 sg(-3, 2);
		Test_assert(t, "F32x2: sign", F32x2_eq2(sg.sign().handle(), F32x2_sign(sg.handle())));

		const F32x2 fr(1.7f, -1.2f);
		Test_assert(t, "F32x2: floor", F32x2_eq2(fr.floor().handle(), F32x2_floor(fr.handle())));

		const F32x2 ce(1.2f, -1.7f);
		Test_assert(t, "F32x2: ceil", F32x2_eq2(ce.ceil().handle(), F32x2_ceil(ce.handle())));

		const F32x2 ro(1.5f, -1.5f);
		Test_assert(t, "F32x2: round", F32x2_eq2(ro.round().handle(), F32x2_round(ro.handle())));

		const F32x2 sq(4, 9);
		Test_assert(t, "F32x2: sqrt", F32x2_eq2(sq.sqrt().handle(), F32x2_sqrt(sq.handle())));
		Test_assert(t, "F32x2: rsqrt", F32x2_eq2(sq.rsqrt().handle(), F32x2_rsqrt(sq.handle())));

		const F32x2 sa(-1, 0.5f);
		Test_assert(t, "F32x2: saturate", F32x2_eq2(sa.saturate().handle(), F32x2_saturate(sa.handle())));

		Test_assert(t, "F32x2: min", F32x2_eq2(a.min(b).handle(), F32x2_min(a.handle(), b.handle())));
		Test_assert(t, "F32x2: max", F32x2_eq2(a.max(b).handle(), F32x2_max(a.handle(), b.handle())));

		const F32x2 lo(0), hi(1);
		Test_assert(
			t, "F32x2: clamp",
			F32x2_eq2(a.clamp(lo, hi).handle(), F32x2_clamp(a.handle(), lo.handle(), hi.handle()))
		);

		//The swizzles that actually come up; xy is the identity

		Test_assert(t, "F32x2: xx", F32x2_eq2(a.xx().handle(), F32x2_xx(a.handle())));
		Test_assert(t, "F32x2: yx", F32x2_eq2(a.yx().handle(), F32x2_yx(a.handle())));
		Test_assert(t, "F32x2: yy", F32x2_eq2(a.yy().handle(), F32x2_yy(a.handle())));

		//Comparison. == is exact on both lanes

		Test_assert(t, "F32x2: equality", (a == a) && !(a == b) && (a == b) == F32x2_eq2(a.handle(), b.handle()));
		Test_assert(t, "F32x2: inequality", (a != b) && !(a != a) && (a != b) == F32x2_neq2(a.handle(), b.handle()));

		//Per-lane compares produce a 0/1 mask vector

		Test_assert(t, "F32x2: lt mask", F32x2_eq2(a.lt(b).handle(), F32x2_lt(a.handle(), b.handle())));
		Test_assert(t, "F32x2: gt mask", F32x2_eq2(a.gt(b).handle(), F32x2_gt(a.handle(), b.handle())));

		//all and any, against the C reduces they wrap. One nonzero lane is any but not all,
		// and -0.0 is zero, which is what the != 0 in the C any() is about

		Test_assert(t, "F32x2: any", F32x2(1, 0).any() == F32x2_any(F32x2_create2(1, 0)) && !F32x2::zero().any());
		Test_assert(t, "F32x2: neg zero is zero", !F32x2(-0.0f, -0.0f).any());
		Test_assert(t, "F32x2: all", F32x2(1, 1).all() == F32x2_all(F32x2_create2(1, 1)) && !F32x2(1, 0).all());
	}

	//========================= oxc::I32x2 =========================

	{
		const I32x2 a(1, 2);
		const I32x2 b(1, 3);        //x equal, y different, so a one-lane equality shows up

		Test_assert(t, "I32x2: default is zero", I32x2_eq2(I32x2().handle(), I32x2_zero));
		Test_assert(t, "I32x2: one", I32x2_eq2(I32x2::one().handle(), I32x2_one));
		Test_assert(t, "I32x2: broadcast", I32x2_eq2(I32x2(5).handle(), I32x2_xx2(5)));
		Test_assert(t, "I32x2: components", a.x() == I32x2_x(a.handle()) && a.y() == I32x2_y(a.handle()));
		Test_assert(t, "I32x2: indexing", a[0] == I32x2_get(a.handle(), 0) && a[1] == I32x2_get(a.handle(), 1));

		{
			c::I32x2 craw = a.handle();
			I32x2 s = a;
			s.setX(9);
			I32x2_setRefX(&craw, 9);
			Test_assert(t, "I32x2: setX", I32x2_eq2(s.handle(), craw));
			s.setY(8);
			I32x2_setRefY(&craw, 8);
			Test_assert(t, "I32x2: setY", I32x2_eq2(s.handle(), craw));
			s.set(0, 7);
			I32x2_setRef(&craw, 0, 7);
			Test_assert(t, "I32x2: set", I32x2_eq2(s.handle(), craw));
		}

		{
			I32 buf[2] = { 1, 2 };
			Test_assert(t, "I32x2: load", I32x2_eq2(I32x2::load(buf).handle(), I32x2_load2(buf)));

			const I32x2 v(1, 2);
			I32 bufW[2] = { 0, 0 }, bufC[2] = { 0, 0 };
			v.store(bufW);
			I32x2_store2(bufC, v.handle());
			Test_assert(t, "I32x2: store", I32x2_eq2(I32x2_load2(bufW), I32x2_load2(bufC)));
		}

		//Arithmetic, same asymmetric-operand reasoning as above

		Test_assert(t, "I32x2: add", I32x2_eq2((a + b).handle(), I32x2_add(a.handle(), b.handle())));
		Test_assert(t, "I32x2: sub", I32x2_eq2((a - b).handle(), I32x2_sub(a.handle(), b.handle())));
		Test_assert(t, "I32x2: mul", I32x2_eq2((a * b).handle(), I32x2_mul(a.handle(), b.handle())));
		Test_assert(t, "I32x2: div", I32x2_eq2((a / b).handle(), I32x2_div(a.handle(), b.handle())));
		Test_assert(t, "I32x2: mod", I32x2_eq2((a % b).handle(), I32x2_mod(a.handle(), b.handle())));
		Test_assert(t, "I32x2: negate", I32x2_eq2((-a).handle(), I32x2_negate(a.handle())));

		Test_assert(t, "I32x2: sub is lhs - rhs", I32x2_eq2((b - a).handle(), I32x2_sub(b.handle(), a.handle())));
		Test_assert(t, "I32x2: div is lhs / rhs", I32x2_eq2((b / a).handle(), I32x2_div(b.handle(), a.handle())));
		Test_assert(t, "I32x2: mod is lhs % rhs", I32x2_eq2((b % a).handle(), I32x2_mod(b.handle(), a.handle())));

		//Bitwise

		Test_assert(t, "I32x2: and", I32x2_eq2((a & b).handle(), I32x2_and(a.handle(), b.handle())));
		Test_assert(t, "I32x2: or", I32x2_eq2((a | b).handle(), I32x2_or(a.handle(), b.handle())));
		Test_assert(t, "I32x2: xor", I32x2_eq2((a ^ b).handle(), I32x2_xor(a.handle(), b.handle())));

		{
			//Each op= must equal the C call on the value before the op
			I32x2 acc = a;
			I32x2 prev = acc;
			acc += b;
			Test_assert(t, "I32x2: +=", I32x2_eq2(acc.handle(), I32x2_add(prev.handle(), b.handle())));
			prev = acc;
			acc -= b;
			Test_assert(t, "I32x2: -=", I32x2_eq2(acc.handle(), I32x2_sub(prev.handle(), b.handle())));
			prev = acc;
			acc *= b;
			Test_assert(t, "I32x2: *=", I32x2_eq2(acc.handle(), I32x2_mul(prev.handle(), b.handle())));
			prev = acc;
			acc /= b;
			Test_assert(t, "I32x2: /=", I32x2_eq2(acc.handle(), I32x2_div(prev.handle(), b.handle())));
			prev = acc;
			acc &= b;
			Test_assert(t, "I32x2: &=", I32x2_eq2(acc.handle(), I32x2_and(prev.handle(), b.handle())));
			prev = acc;
			acc |= b;
			Test_assert(t, "I32x2: |=", I32x2_eq2(acc.handle(), I32x2_or(prev.handle(), b.handle())));
			prev = acc;
			acc ^= b;
			Test_assert(t, "I32x2: ^=", I32x2_eq2(acc.handle(), I32x2_xor(prev.handle(), b.handle())));
		}

		//Per-lane shifts, not the 4-wide's whole-vector lsh128/rsh128. At 32 or more bits the C zeroes
		// the lane rather than shifting by a width or more, which is undefined in C

		Test_assert(t, "I32x2: lsh32", I32x2_eq2(a.lsh32(1).handle(), I32x2_lsh32(a.handle(), 1)));
		Test_assert(t, "I32x2: rsh32", I32x2_eq2(a.rsh32(1).handle(), I32x2_rsh32(a.handle(), 1)));
		Test_assert(t, "I32x2: shift by 32 is zero", a.lsh32(32) == I32x2::zero() && a.rsh32(32) == I32x2::zero());

		//Component-wise helpers. Each against the C call on the same operand

		Test_assert(t, "I32x2: abs", I32x2_eq2(I32x2(-1, 2).abs().handle(), I32x2_abs(I32x2_create2(-1, 2))));
		Test_assert(t, "I32x2: sign", I32x2_eq2(I32x2(-3, 2).sign().handle(), I32x2_sign(I32x2_create2(-3, 2))));
		Test_assert(t, "I32x2: min", I32x2_eq2(a.min(b).handle(), I32x2_min(a.handle(), b.handle())));
		Test_assert(t, "I32x2: max", I32x2_eq2(a.max(b).handle(), I32x2_max(a.handle(), b.handle())));

		const I32x2 lo(0), hi(1);
		Test_assert(
			t, "I32x2: clamp",
			I32x2_eq2(a.clamp(lo, hi).handle(), I32x2_clamp(a.handle(), lo.handle(), hi.handle()))
		);

		//The swizzles that actually come up; xy is the identity

		Test_assert(t, "I32x2: xx", I32x2_eq2(a.xx().handle(), I32x2_xx(a.handle())));
		Test_assert(t, "I32x2: yx", I32x2_eq2(a.yx().handle(), I32x2_yx(a.handle())));
		Test_assert(t, "I32x2: yy", I32x2_eq2(a.yy().handle(), I32x2_yy(a.handle())));

		//Comparison. a and b share x but differ in y, so an == comparing x only would pass here and must not

		Test_assert(t, "I32x2: equality", (a == a) && !(a == b) && (a == b) == I32x2_eq2(a.handle(), b.handle()));
		Test_assert(t, "I32x2: inequality", (a != b) && !(a != a) && (a != b) == I32x2_neq2(a.handle(), b.handle()));

		Test_assert(t, "I32x2: any", I32x2(1, 0).any() == I32x2_any(I32x2_create2(1, 0)) && !I32x2::zero().any());
		Test_assert(t, "I32x2: all", I32x2(1, 1).all() == I32x2_all(I32x2_create2(1, 1)) && !I32x2(1, 0).all());
	}

	//========================= vec_cvt.hpp =========================

	{
		const F32x2 f(3, 1);
		const I32x2 i(3, 1);
		const F32x4 f4(3, 1, 7, 8);
		const I32x4 i4(3, 1, 7, 8);

		//cast* reinterprets the bits, to* converts the value, from* changes the width; each row is the
		// wrapper against the C call it wraps, except the two widening rows (their C call is 4-wide)

		Test_assert(t, "cvt: castI32x2", I32x2_eq2(castI32x2(f).handle(), I32x2_bitsF32x2(f.handle())));
		Test_assert(t, "cvt: castF32x2", F32x2_eq2(castF32x2(i).handle(), F32x2_bitsI32x2(i.handle())));
		Test_assert(t, "cvt: cast round trip", castF32x2(castI32x2(f)) == f);
		Test_assert(t, "cvt: toI32x2", I32x2_eq2(toI32x2(f).handle(), I32x2_fromF32x2(f.handle())));
		Test_assert(t, "cvt: toF32x2", F32x2_eq2(toF32x2(i).handle(), F32x2_fromI32x2(i.handle())));
		Test_assert(t, "cvt: fromF32x4", F32x2_eq2(fromF32x4(f4).handle(), F32x2_fromF32x4(f4.handle())));
		Test_assert(t, "cvt: fromF32x2", fromF32x2(f) == F32x4(f.x(), f.y()));
		Test_assert(t, "cvt: fromI32x4", I32x2_eq2(fromI32x4(i4).handle(), I32x2_fromI32x4(i4.handle())));
		Test_assert(t, "cvt: fromI32x2", fromI32x2(i) == I32x4(i.x(), i.y()));
	}

	//========================= interop =========================

	//The wrapper must be nothing but the C vector, so it can live inside a C struct unchanged.
	//Same shape as the 4-wide's interop rows in test_types_math_hpp.cpp

	{
		F32x2 v(3, 1);
		c::F32x2 &raw = v.handle();
		raw = F32x2_add(raw, F32x2_one);
		Test_assert(t, "F32x2: handle aliases the wrapped value", v == F32x2(4, 2));

		F32x2 fromRaw = F32x2_create2(7, 8);
		Test_assert(t, "F32x2: implicit from c::F32x2", fromRaw == F32x2(7, 8));

		I32x2 vi(1, 2);
		c::I32x2 &rawi = vi.handle();
		rawi = I32x2_add(rawi, I32x2_one);
		Test_assert(t, "I32x2: handle aliases the wrapped value", vi == I32x2(2, 3));

		I32x2 fromRawi = I32x2_create2(7, 8);
		Test_assert(t, "I32x2: implicit from c::I32x2", fromRawi == I32x2(7, 8));
	}
}
