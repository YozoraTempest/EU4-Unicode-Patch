#pragma once
#include <cstddef>
#include <cstdint>

namespace eu4unicode {
constexpr bool native_marker(std::uint32_t scalar) noexcept {
    return scalar==0xa3||scalar==0xa4||scalar==0xa7;
}
// The byte parser may inspect a single byte, or the final byte of an actual
// UTF-8 command. Never send it the continuation byte of a normal glyph.
constexpr bool inspect_format_byte(std::uint32_t scalar,std::size_t bytes) noexcept {
    return bytes==1||native_marker(scalar);
}
}
