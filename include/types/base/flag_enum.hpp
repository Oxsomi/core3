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

//types/base/flag_enum.hpp

#pragma once
#include <type_traits>

//Gives a C flag enum (enumerators that are bits) the bitwise operators C++ leaves out: there |, &, ^ and ~ of two
// enumerators give an integer, which doesn't convert back to the enum. Each one works on std::underlying_type_t of the
// enum and casts the result back; the compound forms write it back.
//all is the enum's every known bit, which ~ keeps the result in: an enum without a fixed underlying type may only hold
// values within the bits of its enumerators, so the complement of a flag has to drop the bits above them.
//Used next to the enum, in its namespace, so argument dependent lookup finds the operators for its enumerators.

#define OXC_FLAG_ENUM(T, all)                                                                                         \
																													\
	[[nodiscard]] constexpr T operator|(T a, T b) noexcept {                                                           \
		return (T) ((std::underlying_type_t<T>) a | (std::underlying_type_t<T>) b);                                    \
	}                                                                                                                  \
																													\
	[[nodiscard]] constexpr T operator&(T a, T b) noexcept {                                                           \
		return (T) ((std::underlying_type_t<T>) a & (std::underlying_type_t<T>) b);                                   \
	}                                                                                                                  \
																													\
	[[nodiscard]] constexpr T operator^(T a, T b) noexcept {                                                           \
		return (T) ((std::underlying_type_t<T>) a ^ (std::underlying_type_t<T>) b);                                   \
	}                                                                                                                  \
																													\
	[[nodiscard]] constexpr T operator~(T a) noexcept {                                                                \
		return (T) (~(std::underlying_type_t<T>) a & (std::underlying_type_t<T>) (all));                               \
	}                                                                                                                  \
																													\
	constexpr T &operator|=(T &a, T b) noexcept { return a = a | b; }                                                  \
	constexpr T &operator&=(T &a, T b) noexcept { return a = a & b; }                                                  \
	constexpr T &operator^=(T &a, T b) noexcept { return a = a ^ b; }
