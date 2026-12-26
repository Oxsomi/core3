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

#include "@resources.hlsli"

//A second view over the bindless array on _rwBuffer's binding (set 1, binding 4): a storage buffer of words, the way
// a cooperative matrix load takes a buffer element as its pointer; the SPIR-V reflects one register for the binding.

[[vk::binding(4, 1)]] RWStructuredBuffer<U32> _rwWords[131072];

struct AliasPush {
	U32 handle;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT AliasPush _push;

[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main() {
	rwBuffer(_push.handle).Store(0, 1);
	_rwWords[NonUniformResourceIndex(_push.handle & ResourceId_mask)][1] = 2;
}
