#pragma once
#include <cstddef>
#include <cstdint>

namespace eu4unicode {
// Writes one glyph alpha bitmap into an RGBA8 staging buffer. When batch_lock
// is true, pBits points at the page origin. Otherwise it points at the glyph
// rectangle origin returned by a sub-rectangle lock.
void write_glyph_alpha_rgba(std::byte* pBits,std::ptrdiff_t pitch,
                            int x,int y,int width,int height,
                            const std::uint8_t* alpha,std::size_t alpha_size,
                            bool batch_lock,bool black);
}
