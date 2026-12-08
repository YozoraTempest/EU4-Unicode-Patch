#include "font_atlas_upload.hpp"
#include <stdexcept>

namespace eu4unicode {
void write_glyph_alpha_rgba(std::byte* pBits,std::ptrdiff_t pitch,
                            int x,int y,int width,int height,
                            const std::uint8_t* alpha,std::size_t alpha_size,
                            bool batch_lock,bool black) {
    if(!pBits||pitch<=0||x<0||y<0||width<0||height<0||
       alpha_size!=static_cast<std::size_t>(width)*static_cast<std::size_t>(height))
        throw std::invalid_argument("Invalid glyph staging upload");
    const auto color=black?0u:0x00ffffffu;
    for(int glyph_y=0;glyph_y<height;++glyph_y) {
        const auto row_offset=static_cast<std::ptrdiff_t>(batch_lock?y+glyph_y:glyph_y)*pitch;
        auto* row=reinterpret_cast<std::uint32_t*>(pBits+row_offset);
        for(int glyph_x=0;glyph_x<width;++glyph_x) {
            const auto source=static_cast<std::size_t>(glyph_y)*static_cast<std::size_t>(width)+glyph_x;
            row[(batch_lock?x:0)+glyph_x]=color|(static_cast<std::uint32_t>(alpha[source])<<24);
        }
    }
}
}
