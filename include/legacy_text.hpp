#pragma once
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
std::uint32_t cp1252_scalar(unsigned char byte) noexcept;
bool contains_legacy_escape(std::string_view text) noexcept;
bool has_non_format_legacy_bytes(std::string_view text) noexcept;
// Localization values carry CP1252 payload characters in UTF-8. The script
// lexer carries raw payload bytes. Only escaped units receive the old remap.
LegacyText decode_legacy_text(std::string_view text,LegacyPayload payload);
LegacyText normalize_legacy_text(std::string_view text,LegacyHint hint);
void reset_lexer_hint(const void* lexer,bool utf8_bom) noexcept;
LegacyHint lexer_hint(const void* lexer) noexcept;
void note_lexer_raw_bytes(const void* lexer) noexcept;
bool lexer_seen_raw_bytes(const void* lexer) noexcept;
void record_legacy_consumer_fallback() noexcept;
std::uint64_t legacy_consumer_fallback_count() noexcept;
// Native text and binary lexers expose completed tokens in a fixed buffer.
// Decode atomically and clear a rejected token before the engine can consume it.
LegacyText import_legacy_script_buffer(char* buffer,std::size_t capacity,unsigned token_type,
                                       LegacyHint hint=LegacyHint::script_auto,const void* lexer=nullptr);
LegacyText import_legacy_binary_buffer(char* buffer,std::size_t capacity,unsigned token_type,
                                       LegacyHint hint=LegacyHint::binary_save,const void* lexer=nullptr);
const char* legacy_error_name(LegacyError error) noexcept;
}
