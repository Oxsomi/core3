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

//platforms/linux/ldata_device.h
//Wayland file drops: data device lifecycle, listeners and reading a drop in progress.

#pragma once
#include "platforms/linux/lwindow_structs.h"

//Creates the data device and its listener; does nothing without a seat or a data device manager.
void LDataDevice_create(LWindowManager *manager);

//Cancels what is going on, releases the data device and the data device manager, and clears the fields.
void LDataDevice_destroy(LWindowManager *manager);

//Reads a drop that is in progress; returns at once when nothing is being read.
void LDataDevice_update(LWindowManager *manager);

//Cancels the drop in progress when w was its target window.
void LDataDevice_forgetWindow(LWindowManager *manager, const Window *w);
