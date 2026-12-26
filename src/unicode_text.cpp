#include "unicode_text.hpp"
#include <utf8.h>
#include <iterator>
#include <array>

namespace eu4unicode {
std::string encode(std::uint32_t scalar) {
    std::string result;
    utf8::append(scalar,std::back_inserter(result));
    return result;
}
Scalar decode(std::string_view text) noexcept {
    if (text.empty()) return {0, 0, false};
    const auto lead=static_cast<unsigned char>(text.front());
    if(lead<0x80) return {lead,1,true};
    // Native single-byte format markers are common, not exceptional.
    if(lead<0xc2||lead>0xf4) return {0xfffd,1,false};
    auto cursor = text.begin();
    try {
        const auto cp = utf8::next(cursor, text.end());
        return {cp, static_cast<std::size_t>(cursor - text.begin()), true};
    } catch (...) {
        return {0xfffd, 1, false};
    }
}
namespace {
constexpr std::array<std::uint32_t,32> cp1252={
    0x20ac,0x81,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
    0x2c6,0x2030,0x160,0x2039,0x152,0x8d,0x17d,0x8f,
    0x90,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
    0x2dc,0x2122,0x161,0x203a,0x153,0x9d,0x17e,0x178};
}
std::uint32_t cp1252_scalar(unsigned char byte) noexcept {
    return byte<0x80||byte>=0xa0?byte:cp1252[byte-0x80];
}
Scalar decode_mixed(std::string_view text) noexcept {
    auto scalar=decode(text);
    if(!scalar.valid&&!text.empty()) scalar.value=cp1252_scalar(static_cast<unsigned char>(text.front()));
    return scalar;
}
bool valid_utf8(std::string_view text) noexcept {
    return utf8::is_valid(text.begin(), text.end());
}
std::size_t scalar_prefix(std::string_view text, std::size_t limit) noexcept {
    if (text.size() <= limit) return text.size();
    std::size_t end = limit;
    // A UTF-8 scalar occupies at most four bytes. Find the possible leading
    // byte, then keep it only if its complete encoding fits in the buffer.
    while (end && limit - end < 3 &&
           (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
    const auto scalar = decode(text.substr(end));
    return scalar.valid && end + scalar.bytes > limit ? end : limit;
}
std::uint32_t bitmap_slot(std::uint32_t cp) noexcept {
    // Higher code points use the sparse font registry, not inline engine slots.
    return cp;
}
}
