#include "font_atlas_upload.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void require(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}
std::uint32_t pixel(const std::vector<std::byte>& buffer,std::size_t pitch,int x,int y) {
    const auto* row=reinterpret_cast<const std::uint32_t*>(buffer.data()+static_cast<std::size_t>(y)*pitch);
    return row[x];
}
void test_batch_lock_preserves_rows() {
    constexpr int page_width=13,page_height=29;
    constexpr std::size_t pitch=page_width*4+12;
    std::vector<std::byte> buffer(pitch*page_height);
    std::fill(buffer.begin(),buffer.end(),std::byte{0x5a});
    const auto before=buffer;
    const std::uint8_t alpha[]{1,2,3,4,5,6};
    eu4unicode::write_glyph_alpha_rgba(buffer.data(),static_cast<std::ptrdiff_t>(pitch),4,19,3,2,
                                       alpha,sizeof(alpha),true,false);
    for(int y=0;y<page_height;++y) for(int x=0;x<page_width;++x) {
        const auto value=pixel(buffer,pitch,x,y);
        if(y<19||(y>=21)||(x<4)||(x>=7)) require(value==pixel(before,pitch,x,y),"Batch lock changed a pixel outside the glyph");
    }
    require(pixel(buffer,pitch,4,19)==(0x01000000u|0x00ffffffu),"White batch pixel mismatch");
    require(pixel(buffer,pitch,6,20)==(0x06000000u|0x00ffffffu),"White batch alpha mismatch");
}
void test_batch_lock_many_glyphs() {
    constexpr int page_width=24,page_height=32;
    constexpr std::size_t pitch=page_width*4+8;
    std::vector<std::byte> buffer(pitch*page_height);
    std::fill(buffer.begin(),buffer.end(),std::byte{0x33});
    for(int index=0;index<12;++index) {
        const int x=(index%4)*5+1,y=(index/4)*9+2;
        const std::uint8_t alpha[]{static_cast<std::uint8_t>(index+1),static_cast<std::uint8_t>(index+11),
                                   static_cast<std::uint8_t>(index+21),static_cast<std::uint8_t>(index+31)};
        eu4unicode::write_glyph_alpha_rgba(buffer.data(),static_cast<std::ptrdiff_t>(pitch),x,y,2,2,
                                           alpha,sizeof(alpha),true,true);
    }
    for(int index=0;index<12;++index) {
        const int x=(index%4)*5+1,y=(index/4)*9+2;
        require(pixel(buffer,pitch,x,y)==static_cast<std::uint32_t>(index+1)<<24,"Batch glyph top-left mismatch");
        require(pixel(buffer,pitch,x+1,y+1)==static_cast<std::uint32_t>(index+31)<<24,"Batch glyph bottom-right mismatch");
    }
    for(int y=0;y<2;++y) for(int x=0;x<page_width;++x) require(pixel(buffer,pitch,x,y)==0x33333333u,"Batch glyph changed page origin");
}
void test_subrectangle_lock() {
    constexpr std::size_t pitch=7*4+4;
    std::vector<std::byte> buffer(pitch*2);
    std::fill(buffer.begin(),buffer.end(),std::byte{0x7c});
    const std::uint8_t alpha[]{9,10,11,12};
    eu4unicode::write_glyph_alpha_rgba(buffer.data(),static_cast<std::ptrdiff_t>(pitch),6,8,2,2,
                                       alpha,sizeof(alpha),false,false);
    require(pixel(buffer,pitch,0,0)==(0x09000000u|0x00ffffffu),"Subrectangle first pixel mismatch");
    require(pixel(buffer,pitch,1,0)==(0x0a000000u|0x00ffffffu),"Subrectangle second pixel mismatch");
    require(pixel(buffer,pitch,0,1)==(0x0b000000u|0x00ffffffu),"Subrectangle third pixel mismatch");
    require(pixel(buffer,pitch,1,1)==(0x0c000000u|0x00ffffffu),"Subrectangle fourth pixel mismatch");
    require(pixel(buffer,pitch,2,0)==0x7c7c7c7cu,"Subrectangle row padding mismatch");
}
}
int main() {
    try {
        test_batch_lock_preserves_rows();
        test_batch_lock_many_glyphs();
        test_subrectangle_lock();
        std::cout<<"font atlas upload tests passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
