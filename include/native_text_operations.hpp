#pragma once
#include <cstddef>

namespace eu4unicode {
bool draw_editor_label(void* outer) noexcept;
bool prepare_text_operations(std::byte* image);
}
