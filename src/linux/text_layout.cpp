#include "linux/native.hpp"
#include "linux/paragraph.hpp"
#include "linux/paragraph_fit.hpp"
#include "formatted_text_cache.hpp"
#include "native_label_fit.hpp"
#include "unicode_text.hpp"
#include "legacy_text.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <string_view>
#include <atomic>
#include <cstring>
#include <cmath>
#include <iterator>
#include <string>

namespace eu4unicode::linux_native {
namespace {
// The value arguments below match the SysV ABI of the verified native methods.
// Rect is passed on the stack after the six integer argument registers are used.
struct Rect { int left,top,right,bottom; };
struct Vector { int x,y; };
static_assert(sizeof(Rect)==16&&sizeof(Vector)==8);
SafetyHookInline *screen_hook=nullptr,*texture_hook=nullptr,*actual_hook=nullptr;
SafetyHookInline *height_hook=nullptr,*required_hook=nullptr,*real_hook=nullptr;
SafetyHookInline *line_hook=nullptr;
SafetyHookInline *width_hook=nullptr;
thread_local FormattedTextCache cache;
std::atomic<std::uint64_t> screen_breaks=0,texture_breaks=0,measured_breaks=0;
std::atomic<std::uint64_t> row_breaks=0;
std::atomic<unsigned> fitted_paragraphs=0;
std::atomic<std::uint64_t> native_paragraph_textures=0,native_line_mismatches=0;

template<class T> T member(const void* object,std::size_t offset) {
    T result;std::memcpy(&result,static_cast<const char*>(object)+offset,sizeof(result));return result;
}

// Engine format parsers expect single-byte introducers even when surrounding
// localization is UTF-8. Normalize only the temporary rendering/measurement
// input. Native CString owners, localization and saved text are untouched.
struct Text {
    std::string normalized;
    std::string_view value;
    String native{};
    std::shared_ptr<const FormattedText> boundaries;
    bool unicode=false,planned=false;
    explicit Text(const String* source,bool formatted,bool own=false):value(source->view()) {
        if(!formatted||has_non_format_legacy_bytes(value)) {
            const auto converted=normalize_legacy_text(value,LegacyHint::consumer_guard);
            if(converted.error==LegacyError::none&&converted.modified) {
                normalized=converted.text;value=normalized;eu4unicode::record_legacy_consumer_fallback();
            }
        }
        if(formatted) value=native_marker_text(value,normalized);
        if(own&&normalized.empty()&&!value.empty()) {normalized=value;value=normalized;}
        for(std::size_t offset=0;offset<value.size();) {
            const auto unit=decode(value.substr(offset));
            if(unit.valid&&unit.value>255) {unicode=true;break;}
            offset+=unit.bytes;
        }
        native=borrowed_string(value);
        if(unicode) boundaries=formatted?cache.get(value):
            std::make_shared<const FormattedText>(value,false);
    }
    bool after(std::size_t last_byte) const {
        return boundaries&&boundaries->wrap_after(last_byte);
    }
    bool wide(std::size_t last_byte) const noexcept {
        if(!unicode||last_byte>=value.size()) return false;
        const auto unit=decode(value.substr(native_scalar_start(value,last_byte)));
        return unit.valid&&unit.value>255;
    }
    void transported(const String* draw) {
        value=draw->view();native=borrowed_string(value);
        // The shaped transport already owns every explicit line boundary.
        unicode=false;planned=true;boundaries.reset();
    }
};
// Stack-owned scopes restore the enclosing call on nested native rendering.
// Cached values own their boundary data; no native String/frame is retained.
struct Scope {
    Text& text;
    Scope*& current;
    Scope* previous;
    Scope(Text& text,Scope*& current):text(text),current(current),previous(current) {current=this;}
    ~Scope() {current=previous;}
};
thread_local Scope *screen_scope=nullptr,*texture_scope=nullptr;
thread_local Scope *actual_scope=nullptr,*height_scope=nullptr,*fit_scope=nullptr;

void screen(void* font,const String* source,std::uint64_t formatting,int alignment,
            int orientation,const void* matrix,Rect rect,Vector position,
            Vector* output,int limit,bool formatted) {
    ParagraphScope paragraph(font,source);
    Text text(source,formatted);
    const auto pixels=static_cast<float>(static_cast<std::int64_t>(rect.right?rect.right:320)-2ll*position.x);
    const auto draw=paragraph.prepare(&text.native,pixels,true,formatted,"screen");
    if(paragraph.active()) text.transported(draw);
    Scope scope(text,screen_scope);
    screen_hook->call<void>(font,&text.native,formatting,alignment,orientation,
                           matrix,rect,position,output,limit,formatted);
}
void* texture(void* font,void* context,void* target,Vector* size,Vector* position,
              const String* source,void* background,unsigned width,unsigned height,
              const Vector* padding,std::uint64_t formatting,bool flag,unsigned count,
              bool flag2,bool formatted) {
    ParagraphScope paragraph(font,source);
    Text text(source,formatted);
    const auto pixels=padding?static_cast<float>(static_cast<std::int64_t>(width?width:320)-2ll*padding->x):0.f;
    const auto draw=paragraph.prepare(&text.native,pixels,true,formatted,"texture");
    if(paragraph.active()) text.transported(draw);
    Scope scope(text,texture_scope);
    return texture_hook->call<void*>(font,context,target,size,position,&text.native,
        background,width,height,padding,formatting,flag,count,flag2,formatted);
}
void actual(void* font,const String* source,int width,int height,Vector* padding,
            Vector* output,bool formatted) {
    ParagraphScope paragraph(font,source);
    Text text(source,formatted);
    const auto pixels=padding?static_cast<float>(static_cast<std::int64_t>(width?width:320)-2ll*padding->x):0.f;
    const auto draw=paragraph.prepare(&text.native,pixels,true,formatted,"actual");
    if(paragraph.active()) text.transported(draw);
    Scope scope(text,actual_scope);
    actual_hook->call<void>(font,&text.native,width,height,padding,output,formatted);
}
int height(void* font,const String* source,int width,int limit,const Vector* padding,
           bool formatted) {
    ParagraphScope paragraph(font,source);
    Text text(source,formatted);
    const auto pixels=padding?static_cast<float>(static_cast<std::int64_t>(width?width:320)-2ll*padding->x):0.f;
    if(!paragraph.active()&&pixels>0) try {
        const auto scale=member<float>(font,0x940);
        if(std::isfinite(scale)&&scale>0&&pixels/scale<=32767)
            if(const auto layout=font_paragraph_layout(font,text.value,pixels/scale,true,formatted))
                return static_cast<int>(member<int>(font,0x938)*scale)*static_cast<int>(layout->lines().size());
    } catch(const std::exception& error) {report_paragraph_failure("height",error.what());}
    const auto draw=paragraph.prepare(&text.native,pixels,true,formatted,"height");
    if(paragraph.active()) text.transported(draw);
    Scope scope(text,height_scope);
    return height_hook->call<int>(font,&text.native,width,limit,padding,formatted);
}
void required(void* font,const String* source,String* output,int width,int height,
              Vector* padding,bool formatted) {
    ParagraphScope paragraph(font,nullptr);
    try {
        if(auto fitted=fit_paragraph(font,source->view(),width,height,
                reinterpret_cast<const unsigned*>(padding),formatted,false,true)) {
            reinterpret_cast<void(*)(void*,std::size_t,std::size_t,const char*,std::size_t)>(0x25a3f30)(
                output,0,output->size,fitted->text.data(),fitted->text.size());
            if(fitted_paragraphs.fetch_add(1)<4) log("Linux paragraph fit renderer=required width=%d limit=%d output-height=%d lines=%zu clipped=%d bytes=%zu",
                width,height,fitted->height,fitted->lines,fitted->clipped,fitted->text.size());
            return;
        }
    } catch(const std::exception& error) {report_paragraph_failure("required",error.what());}
    Text text(source,formatted,source==output);
    Scope scope(text,fit_scope);
    required_hook->call<void>(font,&text.native,output,width,height,padding,formatted);
}
void real(void* font,const String* source,String* output,int width,int height,
          Vector* padding,bool truncate,bool break_lines,bool formatted,int* output_height,bool* clipped) {
    std::optional<std::string> label;
    String borrowed{};
    if(const auto available=pending_unit_label.take_width(source->view(),width,padding?padding->x:-1,break_lines)) {
        try {
            const auto measure=reinterpret_cast<int(*)(void*,const char*,int,bool)>(member<void**>(font,0)[0x68/8]);
            label=fit_label_pixels(source->view(),*available,formatted,[&](std::string_view part) {
                return measure(font,part.data(),static_cast<int>(part.size()),formatted);
            });
            if(label) {borrowed=borrowed_string(*label);source=&borrowed;}
        } catch(const std::exception& error) {report_paragraph_failure("unit label",error.what());}
    }
    ParagraphScope paragraph(font,nullptr);
    try {
        if(auto fitted=fit_paragraph(font,source->view(),width,height,
                reinterpret_cast<const unsigned*>(padding),formatted,break_lines,!truncate)) {
            reinterpret_cast<void(*)(void*,std::size_t,std::size_t,const char*,std::size_t)>(0x25a3f30)(
                output,0,output->size,fitted->text.data(),fitted->text.size());
            if(output_height) *output_height=fitted->height;
            if(clipped&&(label||fitted->ellipsis)) *clipped=true;
            if(fitted_paragraphs.fetch_add(1)<4) log("Linux paragraph fit renderer=real width=%d limit=%d output-height=%d lines=%zu clipped=%d truncate=%d break-lines=%d formatted=%d bytes=%zu",
                width,height,fitted->height,fitted->lines,fitted->clipped,truncate,break_lines,formatted,fitted->text.size());
            return;
        }
    } catch(const std::exception& error) {report_paragraph_failure("real",error.what());}
    Text text(source,formatted,source==output);
    Scope scope(text,fit_scope);
    real_hook->call<void>(font,&text.native,output,width,height,padding,
                         truncate,break_lines,formatted,output_height,clipped);
    if(clipped&&label) *clipped=true;
}
int width(void* font,const char* source,int length,bool formatted) {
    if(!source) return width_hook->call<int>(font,source,length,formatted);
    const auto size=length<0?strnlen(source,32001):static_cast<std::size_t>(length);
    const std::string_view input(source,size);
    if(paragraph_transport_source(font,input)) return width_hook->call<int>(font,source,length,formatted);
    const auto borrowed=borrowed_string(input);
    ParagraphScope paragraph(font,nullptr);
    if(size<=32000) try {
        Text text(&borrowed,formatted);
        if(const auto layout=font_paragraph_layout(font,text.value,32767,false,formatted)) {
            const auto scale=member<float>(font,0x940);float pixels=0;
            for(std::size_t line=0;line<layout->lines().size();++line)
                pixels=std::max(pixels,plan_paragraph_line(*layout,line,scale).pixels);
            return static_cast<int>(pixels);
        }
    } catch(const std::exception& error) {report_paragraph_failure("width",error.what());}
    return width_hook->call<int>(font,source,length,formatted);
}
int line_size(const void* buffer,const String* source) {
    ParagraphScope paragraph(nullptr,nullptr);
    auto text=source->view();
    // GetTextAsRows calls this only when its first explicit line is too wide.
    // Its original byte bisection can return a UTF-8 continuation byte; that
    // remainder then becomes the next row's source, permanently losing text.
    text=text.substr(0,text.find_first_of("\r\n"));
    bool unicode=false;
    for(std::size_t offset=0;offset<text.size();) {
        const auto unit=decode(text.substr(offset));
        if(unit.valid&&unit.bytes>1) {unicode=true;break;}
        offset+=unit.bytes;
    }
    if(!unicode) return line_hook->call<int>(buffer,source);
    const bool formatted=member<bool>(buffer,0xe4);
    const auto boundaries=formatted?cache.get(text):
        std::make_shared<const FormattedText>(text,false);
    const auto& prefixes=boundaries->prefixes();
    auto font=member<void*>(buffer,0x98);
    const auto table=member<void**>(font,0);
    const auto measure=reinterpret_cast<int(*)(void*,const char*,int,bool)>(table[0x68/8]);
    const auto padding=reinterpret_cast<int(*)(void*,bool)>(table[0xb0/8])(font,true);
    const auto available=std::max(0,static_cast<int>(member<std::uint16_t>(buffer,0x68))-padding);
    // Search only complete formatted graphemes. Native glyph advances and
    // kerning remain authoritative, including the mod's bitmap metrics.
    std::size_t visible_end=0;
    while(visible_end<text.size()) {
        const auto unit=native_text_unit(text,visible_end,formatted);
        visible_end=unit.end;
        if(unit.kind!=TextUnitKind::color) break;
    }
    const auto first=std::lower_bound(prefixes.begin(),prefixes.end(),visible_end);
    auto low=first,high=prefixes.end();
    while(low!=high) {
        const auto middle=low+(high-low)/2;
        if(measure(font,text.data(),static_cast<int>(*middle),formatted)<=available) low=middle+1;
        else high=middle;
    }
    // A box narrower than its first grapheme must still consume one cluster.
    auto selected=low==first?first:std::prev(low);
    if(selected==prefixes.end()) return 0;
    const auto fitted=selected;
    while(selected!=first&&!boundaries->line_before(*selected)) --selected;
    if(!boundaries->line_before(*selected)) selected=fitted;
    ++row_breaks;
    return static_cast<int>(*selected);
}
void screen_wrap(safetyhook::Context& c) {
    if(screen_scope&&screen_scope->text.planned) {
        // Planned lines already contain hard breaks. The native emergency
        // and word wrapping must not add a second break at an exact edge.
        if(member<std::int16_t>(reinterpret_cast<void*>(c.rbp),6)==0) {
            std::memcpy(reinterpret_cast<void*>(c.rsp+0x10),&c.xmm2,sizeof(float));
            c.rip=0x20525e6;
        } else c.rip=0x2052620;
        return;
    }
    if(!screen_scope||!screen_scope->text.unicode) return;
    const auto index=static_cast<std::uint32_t>(c.r13);
    if(screen_scope->text.after(index)) {
        ++screen_breaks;c.rip=0x20523ca;
    } else if(screen_scope->text.wide(index)) {
        // Keep punctuation/combining sequences with the preceding glyph. The
        // native emergency character wrap must not split an ICU word segment.
        c.rip=0x2052620;
    }
}
void texture_wrap(safetyhook::Context& c) {
    if(texture_scope&&texture_scope->text.after(static_cast<std::uint32_t>(c.r14))) {
        ++texture_breaks;c.rip=0x204f10a;
    }
}
void texture_planned_newline(safetyhook::Context& c) {
    if(texture_scope&&texture_scope->text.planned) c.rip=0x204f06d;
}
void texture_planned_word(safetyhook::Context& c) {
    if(texture_scope&&texture_scope->text.planned) c.rip=0x204f142;
}
void texture_planned_prefix(safetyhook::Context& c) {
    if(texture_scope&&texture_scope->text.planned) c.rip=0x204edb9;
}
void texture_planned_finish(safetyhook::Context& c) {
    if(texture_scope&&texture_scope->text.planned) c.rip=0x204f6ad;
}
void texture_native_lines(safetyhook::Context& c) {
    if(!texture_scope||!texture_scope->text.planned) return;
    const auto planned=texture_scope->text.value;
    const auto expected=1+static_cast<std::size_t>(std::count(planned.begin(),planned.end(),'\n'));
    const auto rows=static_cast<std::int32_t>(c.rcx)+1;
    if(rows<0||rows>500) {++native_line_mismatches;return;}
    if(static_cast<std::size_t>(rows)!=expected) ++native_line_mismatches;
    if(native_paragraph_textures.fetch_add(1)<4) {
        std::int64_t pixels=0;int width=0;
        for(int row=0;row<rows;++row) {
            pixels+=member<int>(reinterpret_cast<void*>(c.rsp+0x940),row*4);
            width=std::max(width,member<int>(reinterpret_cast<void*>(c.rsp+0x18e0),row*4));
        }
        log("Linux paragraph native renderer=texture planned-lines=%zu actual-lines=%d row-height=%lld row-width=%d",
            expected,rows,static_cast<long long>(pixels),width);
    }
}
void actual_wrap(safetyhook::Context& c) {
    if(actual_scope&&actual_scope->text.planned) {
        const bool submit=member<std::int16_t>(reinterpret_cast<void*>(c.rbp),6)==0;
        std::memcpy(&c.rdx,reinterpret_cast<void*>(c.rsp+0x18),sizeof(c.rdx));
        c.rbp=member<std::uint32_t>(reinterpret_cast<void*>(c.rsp),0x10);
        // Preserve native word submission and maximum-width bookkeeping.
        c.rip=submit?0x2056418:0x2056463;
        return;
    }
    if(actual_scope&&actual_scope->text.after(static_cast<std::uint32_t>(c.r13))) {
        ++measured_breaks;
        std::memcpy(&c.rdx,reinterpret_cast<void*>(c.rsp+0x18),sizeof(c.rdx));
        c.rip=0x20563a6;
    }
}
void height_boundary(safetyhook::Context& c) {
    if(height_scope&&height_scope->text.after(static_cast<std::uint32_t>(c.rbp))) {
        ++measured_breaks;
        c.xmm0={};c.rip=0x2053ead;
    }
}
void substring(safetyhook::Context& c) {
    // Only the native font fitting/truncation call sites below use this hook.
    // Both positions are absolute source byte offsets, with an exclusive end.
    if(!fit_scope||!fit_scope->text.boundaries) return;
    const auto source=reinterpret_cast<const String*>(c.rsi)->view();
    const auto start=static_cast<std::int32_t>(c.rdx);
    const auto stop=static_cast<std::int32_t>(c.rcx);
    if(start<0||stop<start||static_cast<std::size_t>(start)>source.size()) return;
    const auto& boundaries=fit_scope->text.boundaries;
    std::size_t begin=start,end=std::min(source.size(),static_cast<std::size_t>(stop));
    align_font_substring(*boundaries,begin,end);
    c.rdx=begin;c.rcx=end;
}
}
void prepare_text_layout(Hooks& hooks) {
    verify_site(0x25a3f30);
    screen_hook=&hooks.add_inline(0x20519f8,reinterpret_cast<void*>(screen));
    texture_hook=&hooks.add_inline(0x204e886,reinterpret_cast<void*>(texture));
    actual_hook=&hooks.add_inline(0x2055f92,reinterpret_cast<void*>(actual));
    height_hook=&hooks.add_inline(0x2053b88,reinterpret_cast<void*>(height));
    required_hook=&hooks.add_inline(0x20565aa,reinterpret_cast<void*>(required));
    real_hook=&hooks.add_inline(0x2056d66,reinterpret_cast<void*>(real));
    line_hook=&hooks.add_inline(0x20d6b06,reinterpret_cast<void*>(line_size));
    width_hook=&hooks.add_inline(0x2053f7c,reinterpret_cast<void*>(width));
    for(const auto target:{0x20523ca,0x20525e6,0x2052620,0x204f10a,0x204f06d,0x204f142,0x204edb9,0x204f6ad,0x20563a6,0x2056418,0x2056463,0x2053ead})
        verify_site(target);
    hooks.add_mid(0x2052239,screen_wrap);
    hooks.add_mid(0x204f0f6,texture_wrap);
    hooks.add_mid(0x204f062,texture_planned_newline);
    hooks.add_mid(0x204f137,texture_planned_word);
    hooks.add_mid(0x204edb2,texture_planned_prefix);
    hooks.add_mid(0x204f6a8,texture_planned_finish);
    hooks.add_mid(0x204f846,texture_native_lines);
    hooks.add_mid(0x2056386,actual_wrap);
    hooks.add_mid(0x2053e96,height_boundary);
    for(const auto site:{0x2056be0,0x2056c3b,0x205714b,0x205730f,0x2057363,
                        0x2057631,0x20576fb,0x2057736,0x2057784,0x205781b,
                        0x2057871,0x2057935})
        hooks.add_mid(site,substring);
}
void report_layout_counts() noexcept {
    log("Text layout screen-boundaries=%llu texture-boundaries=%llu measured-boundaries=%llu row-boundaries=%llu",
        static_cast<unsigned long long>(screen_breaks.load()),
        static_cast<unsigned long long>(texture_breaks.load()),
        static_cast<unsigned long long>(measured_breaks.load()),
        static_cast<unsigned long long>(row_breaks.load()));
    log("Linux paragraph native textures=%llu line-mismatches=%llu",
        static_cast<unsigned long long>(native_paragraph_textures.load()),
        static_cast<unsigned long long>(native_line_mismatches.load()));
}
}
