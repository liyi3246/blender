/* SPDX-FileCopyrightText: 2025 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <BKE_screen.hh>

struct wmOperatorType;

extern const char* COLORSPACE_MENU_ID;
extern const char* COLORSPACE_MENU_OPERATOR_TYPE;

MenuType color_add_colorspaces_menu_type();

void ED_OT_color_colorspace_menu_item(wmOperatorType* ot);
