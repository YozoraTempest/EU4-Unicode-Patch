#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace eu4unicode {
// Borrowed spans in engine bytes. Only the condition-list grammar treats a
// yes/no icon followed by a space as a separator. Leave "yes " / "no " in
// each span: the engine still chooses the bullet, grey state and numeral.
std::vector<std::string_view> condition_parts(std::string_view source);

enum class LabelKind { name, modifier };
// The game's short labels have a display budget, not a storage capacity.
// nullopt means keep the complete native result, including its original bytes.
std::optional<std::string> abbreviated_label(std::string_view source,int columns,LabelKind kind);
}
