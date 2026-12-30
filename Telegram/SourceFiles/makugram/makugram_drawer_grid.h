/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include "ui/rp_widget.h"

namespace Window {
class SessionController;
} // namespace Window

namespace MakuGram::DrawerGrid {

[[nodiscard]] object_ptr<Ui::RpWidget> Create(
	not_null<QWidget*> parent,
	not_null<Window::SessionController*> controller);

void BeginEdit(not_null<Ui::RpWidget*> grid);
void CommitEdit(not_null<Ui::RpWidget*> grid);
void CancelEdit(not_null<Ui::RpWidget*> grid);
void SetEditMode(not_null<Ui::RpWidget*> grid, bool editing);
[[nodiscard]] bool IsEditMode(not_null<Ui::RpWidget*> grid);

} // namespace MakuGram::DrawerGrid
