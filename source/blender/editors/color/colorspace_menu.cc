/* SPDX-FileCopyrightText: 2025 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "color_intern.hh"

#include <BKE_screen.hh>

#include <WM_api.hh>
#include <WM_types.hh>

#include <BLI_string.h>
#include <BLI_string_ref.hh>

#include <UI_resources.hh>
#include <UI_interface_layout.hh>
#include <UI_interface_c.hh>

#include <RNA_access.hh>

#include <IMB_colormanagement.hh>
#include <set>

const char *COLORSPACE_MENU_ID = "UI_MT_color_colorspaces";
const char *COLORSPACE_MENU_OPERATOR_TYPE = "ED_OT_color_colorspace_menu_item";


static std::optional<blender::StringRefNull> colorspace_rna_details_from_context(const bContext *C,
                                                                                 PointerRNA* ptr,
                                                                                 PropertyRNA **prop)
{
	auto parent_path = CTX_data_string_get(C, "colorspace_parent_path");
	if (!parent_path){
		/* This is the first time called, so we use the active button to get the RNA properties */
		int index = 0;
		blender::ui::context_active_but_prop_get(C, ptr, prop, &index);
	} else {
		/* Use the stored properties in the bContext */
		const auto prop_name = CTX_data_string_get(C, "colorspace_pointer_prop");
		*ptr = CTX_data_pointer_get(C, "colorspace_pointer_rna");
		*prop = RNA_struct_find_property(ptr, prop_name->c_str());
	}
	return parent_path;
}


static void colorspaces_menu_draw(const bContext *C, Menu *menu)
{
	/* Get access to the RNA object who we are drawing */
	PointerRNA ptr;
	PropertyRNA *prop = nullptr;
	const auto parent_path = colorspace_rna_details_from_context(C, &ptr, &prop);

	/* Loop through items in enum */
	const EnumPropertyItem *item_array = nullptr;
	int item_len = 0;
	bool free = false;
	RNA_property_enum_items(nullptr, &ptr, prop, &item_array, &item_len, &free);

	std::set<std::string> subdirs;
	std::vector<const ColorSpace*> imb_colorspaces_at_this_level;
	for (int i=0; i<item_len; ++i){
		const ColorSpace* cs = IMB_colormanagement_space_get_named(item_array[i].name);
		if (!cs){
			continue;
		}
		const char* family = IMB_colormanagement_colorspace_get_family(cs);

		std::string remaining = family;
		if (parent_path){
			if (!BLI_str_startswith(family, parent_path->c_str())){
				continue;
			}
			/* strip the parent_path prefix */
			remaining.erase(0, std::string(parent_path->c_str()).size());
		}

		if (remaining.empty()){
			imb_colorspaces_at_this_level.push_back(cs);
			continue;
		}
		/* Skip sibling items with similar prefix */
		auto pos = remaining.find_first_not_of("/");
		if (pos == 0){
			if (parent_path){
				continue;
			}
		}else if (pos != std::string::npos){
			/* new subdir, so erase leading slash */
			remaining.erase(0, pos);
		}

		/* Found a new subdir. Remove any paths further down and add it */
		pos = remaining.find_first_of("/");
		if (pos != std::string::npos){
			remaining.erase(pos);
		}
		subdirs.insert(remaining);
	}

	blender::ui::Layout *layout = menu->layout;
	blender::ui::Layout& col = layout->column(false);

	/* Set context variables so they can either be re-used in submenus, or in operators */
	std::string root = (parent_path) ? std::string(parent_path->c_str()) + "/" : "";
	col.context_string_set("colorspace_parent_path", root.c_str());
	col.context_ptr_set("colorspace_pointer_rna", &ptr);
	col.context_string_set("colorspace_pointer_prop", RNA_property_identifier(prop));
	for (const auto& dir : subdirs){
		std::string path = root + dir;
		col.context_string_set("colorspace_parent_path", path.c_str());
		col.menu(COLORSPACE_MENU_ID, dir.c_str(), ICON_NONE);
	}

	wmOperatorType *ot = WM_operatortype_find(COLORSPACE_MENU_OPERATOR_TYPE, true);
	for (const auto& cs : imb_colorspaces_at_this_level){
		const char* name = IMB_colormanagement_colorspace_get_name(cs);
		col.context_string_set("colorspace_name", name);
		col.op(ot, name, ICON_NONE);
	}

	if (free) {
		MEM_freeN((void *)item_array);
	}
}

MenuType color_add_colorspaces_menu_type()
{
  MenuType type{};
  STRNCPY(type.idname, COLORSPACE_MENU_ID);
  type.draw = colorspaces_menu_draw;
  type.flag = MenuTypeFlag::ContextDependent;
  return type;
}



static wmOperatorStatus colorspaces_menu_ot_exec(bContext *C, wmOperator * /*op*/)
{
	const auto colorspace = CTX_data_string_get(C, "colorspace_name");
	if (!colorspace){
		/* COLORSPACE_MENU_ID hasn't set the required colorspace_name attrib before calling this */
		return OPERATOR_CANCELLED;
	}
	int imb_index = IMB_colormanagement_colorspace_get_named_index(colorspace->c_str());

	/* Get the corrent PointerRNA / PropertyRNA of the menu to set the value correctly */
	PointerRNA ptr;
	PropertyRNA *prop = nullptr;
	const auto parent_path = colorspace_rna_details_from_context(C, &ptr, &prop);
	if (!parent_path){
		/* COLORSPACE_MENU_ID hasn't set the RNA detail attributes before calling this */
		return OPERATOR_CANCELLED;
	}
	RNA_property_enum_set(&ptr, prop, imb_index);
	RNA_property_update(C, &ptr, prop);
	return OPERATOR_FINISHED;
}

static wmOperatorStatus colorspaces_menu_ot_invoke(bContext *C, wmOperator *op, const wmEvent * /*event*/)
{
	return colorspaces_menu_ot_exec(C, op);
}

static std::string colorspaces_menu_ot_get_description(bContext *C,
                                                       wmOperatorType * /*ot*/,
                                                       PointerRNA * /*ptr*/)
{
	const auto colorspace = CTX_data_string_get(C, "colorspace_name");
	if (!colorspace){
		return "";
	}
	const ColorSpace* cs = IMB_colormanagement_space_get_named(colorspace->c_str());
	return IMB_colormanagement_colorspace_get_description(cs);
}

void ED_OT_color_colorspace_menu_item(wmOperatorType *ot){
	ot->name = "Select Colorspace";
	ot->description = "Select Colorspace";
	ot->idname = COLORSPACE_MENU_OPERATOR_TYPE;

	ot->exec = colorspaces_menu_ot_exec;
	ot->invoke = colorspaces_menu_ot_invoke;
	ot->get_description = colorspaces_menu_ot_get_description;

	ot->flag = OPTYPE_REGISTER | OPTYPE_UNDO;
}
