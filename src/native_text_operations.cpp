#include "native_text_operations.hpp"
#include "native_color_strip.hpp"
#include <MinHook.h>
#include <intrin.h>
#include <climits>

namespace eu4unicode {
namespace {
struct Rows {EngineString *begin,*end,*capacity;};
using Split=Rows*(*)(const EngineString*,Rows*,const EngineString*,int);
using Grow=EngineString*(*)(Rows*,EngineString*,EngineString*);
using UnitName=EngineString*(*)(const void*,EngineString*,int);
using IdeaLabel=EngineString*(*)(EngineString*,const void*,int,int);
using Fit=void(*)(void*,const EngineString*,EngineString*,int,int,const int*,bool,bool,bool,int*,bool*);
Fit original_fit=nullptr;
void(*destroy)(EngineString*)=nullptr;
Split original_split=nullptr;
Grow grow_rows=nullptr;
UnitName original_unit=nullptr;
IdeaLabel original_idea=nullptr;
const void* condition_return=nullptr;

Rows* split_conditions(const EngineString* source,Rows* out,const EngineString* delimiter,int limit) {
    if(_ReturnAddress()!=condition_return||limit!=0||delimiter->size!=1||delimiter->data()[0]!='\xa3')
        return original_split(source,out,delimiter,limit);
    const auto parts=condition_parts({source->data(),source->size});
    *out={};
    for(const auto part:parts) {
        // SplitLong's MSVC vector grows via _Emplace_reallocate only when
        // full. The game owns both the array and each string's storage.
        EngineString empty{};
        empty.capacity=15;
        if(out->end==out->capacity) grow_rows(out,out->end,&empty);
        else *out->end++=empty;
        native_color_assign(out->end-1,part.data(),part.size());
    }
    return out;
}
EngineString* shorten(EngineString* output,int limit,LabelKind kind) {
    if(const auto label=abbreviated_label({output->data(),output->size},limit,kind))
        native_color_assign(output,label->data(),label->size());
    return output;
}
EngineString* unit_name(const void* unit,EngineString* output,int limit) {
    auto label=shorten(original_unit(unit,output,INT_MAX),limit,LabelKind::name);
    pending_unit_label.produced({label->data(),label->size});
    return label;
}
struct DisplayString {
    EngineString value{};
    explicit DisplayString(std::string_view label) {
        value.capacity=15;
        native_color_assign(&value,label.data(),label.size());
    }
    ~DisplayString() {destroy(&value);}
};
std::optional<std::string> pixel_label(void* font,std::string_view text,int width,bool formatted) noexcept {
    using Measure=int(*)(void*,const char*,int,bool);
    const auto measure=reinterpret_cast<Measure>((*static_cast<void***>(font))[0x60/8]);
    try {
        return fit_label_pixels(text,width,formatted,[&](std::string_view part) {
            return measure(font,part.data(),static_cast<int>(part.size()),formatted);
        });
    } catch(...) {return std::nullopt;}
}
void fit(void* font,const EngineString* source,EngineString* output,int width,int height,const int* padding,
         bool truncate,bool breaks,bool formatted,int* output_height,bool* clipped) {
    const std::string_view text(source->data(),source->size);
    if(const auto available=pending_unit_label.take_width(text,width,padding?padding[0]:-1,breaks)) {
        if(const auto label=pixel_label(font,text,*available,formatted)) {
            DisplayString shown(*label);
            original_fit(font,&shown.value,output,width,height,padding,truncate,breaks,formatted,output_height,clipped);
            if(clipped) *clipped=true;
            return;
        }
    }
    original_fit(font,source,output,width,height,padding,truncate,breaks,formatted,output_height,clipped);
}
EngineString* idea_label(EngineString* output,const void* modifier,int level,int limit) {
    return shorten(original_idea(output,modifier,level,INT_MAX),limit,LabelKind::modifier);
}
}

EditorLabel editor_label_info(void* widget,void* outer) noexcept {
    auto field=static_cast<std::byte*>(widget),base=static_cast<std::byte*>(outer);
    auto font=*reinterpret_cast<void**>(field+0x98);
    return {base&&base[0x260]!=std::byte{},
        base&&(base[0x262]!=std::byte{}||*reinterpret_cast<std::uint64_t*>(base+0x2d0)||
            *reinterpret_cast<std::uint64_t*>(base+0x2f0)),
        field[0xd8]!=std::byte{},field[0xd9]!=std::byte{},*reinterpret_cast<int*>(field+0xdc),
        *reinterpret_cast<std::uint16_t*>(field+0x6a),
        font?reinterpret_cast<int(*)(void*)>((*static_cast<void***>(font))[0x68/8])(font):0};
}
bool draw_editor_label(void* outer,bool losing_focus) noexcept {
    auto base=static_cast<std::byte*>(outer),field=base+0xc8;
    auto node=*reinterpret_cast<void**>(base+0x1e8);
    auto font=*reinterpret_cast<void**>(field+0x98);
    if(!node||!font) return false;
    const auto table=*static_cast<void***>(font);
    auto editor=editor_label_info(field,outer);
    if(losing_focus) editor.focused=false;
    if(!editor.single_line_preview()) return false;
    const auto& text=*reinterpret_cast<EngineString*>(field+0x30);
    if(!text.size||text.size>32000) return false;
    const auto margin=reinterpret_cast<int(*)(void*,bool)>(table[0xa8/8])(font,true);
    const auto width=*reinterpret_cast<std::uint16_t*>(field+0x68)-margin;
    auto label=pixel_label(font,{text.data(),text.size},width,field[0xe4]!=std::byte{});
    if(!label) return false;
    // Same sprite call as CEditBox::UpdateEditSprite. The document and its
    // row cache are untouched. Focus, selection and IME use the original path.
    DisplayString shown(*label);
    using SetText=void(*)(void*,const EngineString*,void*,void*,unsigned,unsigned,std::uint64_t,unsigned,bool);
    reinterpret_cast<SetText>((*static_cast<void***>(node))[0x1b8/8])(
        node,&shown.value,base+0x200,base+0x220,*reinterpret_cast<unsigned*>(base+0x258),
        *reinterpret_cast<unsigned*>(base+0x25c),*reinterpret_cast<std::uint64_t*>(base+0x240),0,false);
    return true;
}

bool prepare_text_operations(std::byte* image) {
    destroy=reinterpret_cast<void(*)(EngineString*)>(image+0x95660);
    condition_return=image+0x85385c;
    grow_rows=reinterpret_cast<Grow>(image+0x1f0240);
    return MH_CreateHook(image+0x159f510,reinterpret_cast<void*>(fit),reinterpret_cast<void**>(&original_fit))==MH_OK&&
           MH_CreateHook(image+0x1704940,reinterpret_cast<void*>(split_conditions),reinterpret_cast<void**>(&original_split))==MH_OK&&
           MH_CreateHook(image+0xd46e10,reinterpret_cast<void*>(unit_name),reinterpret_cast<void**>(&original_unit))==MH_OK&&
           MH_CreateHook(image+0x125f570,reinterpret_cast<void*>(idea_label),reinterpret_cast<void**>(&original_idea))==MH_OK;
}
}
