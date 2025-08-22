/* SPDX-FileCopyrightText: 2025 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup spcolor
 */


#include <ED_space_api.hh>
#include <WM_api.hh>
#include <MEM_guardedalloc.h>
#include "color_intern.hh"

void ED_spacetype_color()
{
	WM_menutype_add(MEM_dupallocN<MenuType>(__func__, color_add_colorspaces_menu_type()));
	WM_operatortype_append(ED_OT_color_colorspace_menu_item);
}
