#include "native_text_operations.hpp"
#include "native_color_strip.hpp"
#include "text_operations.hpp"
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
    return shorten(original_unit(unit,output,INT_MAX),limit,LabelKind::name);
}
EngineString* idea_label(EngineString* output,const void* modifier,int level,int limit) {
    return shorten(original_idea(output,modifier,level,INT_MAX),limit,LabelKind::modifier);
}
}

bool prepare_text_operations(std::byte* image) {
    condition_return=image+0x85385c;
    grow_rows=reinterpret_cast<Grow>(image+0x1f0240);
    return MH_CreateHook(image+0x1704940,reinterpret_cast<void*>(split_conditions),reinterpret_cast<void**>(&original_split))==MH_OK&&
           MH_CreateHook(image+0xd46e10,reinterpret_cast<void*>(unit_name),reinterpret_cast<void**>(&original_unit))==MH_OK&&
           MH_CreateHook(image+0x125f570,reinterpret_cast<void*>(idea_label),reinterpret_cast<void**>(&original_idea))==MH_OK;
}
}
