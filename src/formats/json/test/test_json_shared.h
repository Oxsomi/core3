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

//formats/json/test/test_json_shared.h

#pragma once
#include "types/test/test.h"

void Test_jsonWriter(Test *test);   //JsonWriter: exact bytes, pretty layout, refused misuse
void Test_jsonSingleRoot(Test *test);   //Exactly one root value per document
void Test_jsonLocale(Test *test);       //A decimal point whatever LC_NUMERIC says
void Test_jsonReader(Test *test);   //Tokens, numbers, scratch, refusals
void Test_jsonTree(Test *test);   //One allocation, walk, member, raw, hex
void Test_jsonRefusals(Test *test);     //JsonWriter: the error each refusal returns, exact bytes of escapes and number edges
