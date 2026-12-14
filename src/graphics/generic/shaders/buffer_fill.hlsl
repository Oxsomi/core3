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

//The GPU half of CommandListRef_fillBuffer: one thread per word through the buffer's bindless write
// handle; the recorder chunks longer ranges.

#include "@resources.hlsli"

//The CPU FillBufferCmd, buffer resolved to its write handle and byte range to a word range.

struct FillBufferCommand {
	U32 writeHandle;
	U32 firstWord;
	U32 wordCount;
	U32 value;
};

PUSH_CONSTANT FillBufferCommand cmd;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32x3 id : SV_DispatchThreadID) {
	if(id.x >= cmd.wordCount)
		return;
	rwBufferUniform(cmd.writeHandle).Store((cmd.firstWord + id.x) * 4, cmd.value);
}
