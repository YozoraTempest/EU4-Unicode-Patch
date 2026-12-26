#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <string>

namespace eu4unicode {
struct Scalar {
    std::uint32_t value;
    std::size_t bytes;
    bool valid;
};
Scalar decode(std::string_view text) noexcept;
std::uint32_t cp1252_scalar(unsigned char byte) noexcept;
// One complete UTF-8 scalar or one Windows-1252 byte. valid describes the
// original UTF-8 sequence; bytes is always the length in the source.
Scalar decode_mixed(std::string_view text) noexcept;
std::string encode(std::uint32_t scalar);
bool valid_utf8(std::string_view text) noexcept;
// Largest complete-scalar prefix within a byte limit. Malformed bytes remain
// single-byte units so compiled engine literals can still be measured.
std::size_t scalar_prefix(std::string_view text, std::size_t limit) noexcept;
// This is a glyph address in the installed BMFont fixture, not a text encoding.
std::uint32_t bitmap_slot(std::uint32_t scalar) noexcept;
}
