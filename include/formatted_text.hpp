#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "unicode_text.hpp"

namespace eu4unicode {
constexpr bool native_marker(std::uint32_t scalar) noexcept {
    return scalar==0xa3||scalar==0xa4||scalar==0xa7;
}
// The byte parser may inspect a single byte, or the final byte of an actual
// UTF-8 command. Never send it the continuation byte of a normal glyph.
constexpr bool inspect_format_byte(std::uint32_t scalar,std::size_t bytes) noexcept {
    return bytes==1||native_marker(scalar);
}
// Collapse complete commands only for native parsers using one-byte leads.
// The result borrows input or storage. Input may itself point into storage.
std::string_view native_marker_text(std::string_view input,std::string& storage);

enum class TextUnitKind { glyph, color, icon, flag, symbol };
struct TextUnit {
    TextUnitKind kind;
    std::uint32_t scalar;
    std::size_t begin,end;
};
// Native compiled literals can contain the same single-byte glyphs supported
// by the existing engine adapter. Imported localization remains strict UTF-8.
TextUnit native_text_unit(std::string_view text,std::size_t offset,bool formatted=true) noexcept;
// Compact a writable native string in place, preserving all non-color bytes.
// The buffer must have room for its terminating NUL at text[size].
std::size_t strip_native_colors(char* text,std::size_t size) noexcept;
std::size_t native_scalar_start(std::string_view text,std::size_t offset) noexcept;
std::size_t native_scalar_next(std::string_view text,std::size_t offset) noexcept;
Scalar native_measure_scalar(std::string_view text) noexcept;

class FormattedText {
public:
    explicit FormattedText(std::string_view text,bool formatted=true);
    std::size_t prefix(std::size_t limit) const noexcept;
    bool line_before(std::size_t offset) const noexcept;
    // Every renderer supplies the last byte of the glyph just measured.
    // The accumulated word ends AFTER that glyph, including before CR/LF.
    bool wrap_after(std::size_t last_byte) const noexcept;
    const std::string& visible_text() const noexcept { return visible_; }
    const std::vector<std::size_t>& prefixes() const noexcept { return prefixes_; }
    std::size_t memory_size() const noexcept;
private:
    std::string visible_;
    std::vector<std::size_t> prefixes_,lines_,hard_breaks_;
};
bool layout_substring_caller(std::uintptr_t caller) noexcept;
}
