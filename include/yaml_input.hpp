#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace eu4unicode {
// Some hosts reject Windows-1252 localization at registration. Use the same
// policy for the file and its values, leaving old UTF-8-wrapped escapes valid.
enum class LocalizationEncoding { mixed, utf8 };
// An absent result leaves the original buffer with the native parser.
std::optional<std::string> yaml_parse_buffer(std::string_view input,
    LocalizationEncoding encoding=LocalizationEncoding::mixed);
}
