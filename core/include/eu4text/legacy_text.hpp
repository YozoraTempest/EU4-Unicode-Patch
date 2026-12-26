#pragma once
#include "unicode_text.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace eu4unicode {
enum class LegacyPayload { cp1252_in_utf8, raw_bytes };
enum class LegacyHint {
    script_auto,
    script_utf8_bom,
    localization_yml,
    binary_save,
    consumer_guard,
};
enum class LegacyError { none, invalid_utf8, truncated_escape, invalid_payload,
                         invalid_unit, unpaired_surrogate, unterminated_token, token_overflow };
struct LegacyText {
    std::string text;
    std::size_t sequences=0;
    std::size_t relocated=0;
    std::size_t error_offset=0;
    LegacyError error=LegacyError::none;
    bool modified=false;
    bool wrapped=false;
    bool raw=false;
    bool cp1252=false;
    bool cp1252_overflow=false;
};
bool contains_legacy_escape(std::string_view text) noexcept;
bool has_non_format_legacy_bytes(std::string_view text) noexcept;
// Localization values carry CP1252 payload characters in UTF-8. The script
// lexer carries raw payload bytes. Only escaped units receive the old remap.
LegacyText decode_legacy_text(std::string_view text,LegacyPayload payload);
LegacyText normalize_legacy_text(std::string_view text,LegacyHint hint);
const char* legacy_error_name(LegacyError error) noexcept;
}
