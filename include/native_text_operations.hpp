#pragma once
#include <cstddef>
#include "native_label_fit.hpp"

namespace eu4unicode {
EditorLabel editor_label_info(void* field,void* outer=nullptr) noexcept;
bool draw_editor_label(void* outer,bool losing_focus=false) noexcept;
bool prepare_text_operations(std::byte* image);
}
