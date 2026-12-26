#include "yaml_input.hpp"
#include "unicode_text.hpp"
#include "legacy_text.hpp"

namespace eu4unicode {
std::optional<std::string> yaml_parse_buffer(std::string_view input,LocalizationEncoding encoding) {
    if(input.empty()||input.substr(0,3)=="\xef\xbb\xbf") return std::nullopt;
    if(encoding==LocalizationEncoding::utf8) {
        if(!valid_utf8(input)) return std::nullopt;
        // Registration handles escaped values and reports their key and line.
        return std::string("\xef\xbb\xbf").append(input);
    }
    const auto first_line=input.substr(0,input.find_first_of("\r\n"));
    const auto language_header=first_line.size()>2&&first_line.substr(0,2)=="l_"&&
        first_line.find(':')!=std::string_view::npos;
    if(!valid_utf8(input)&&!language_header) return std::nullopt;
    const auto normalized=normalize_legacy_text(input,LegacyHint::localization_yml);
    if(normalized.error!=LegacyError::none||!valid_utf8(normalized.text)) return std::nullopt;
    std::string result("\xef\xbb\xbf");
    result.append(normalized.text);
    return result;
}
}
