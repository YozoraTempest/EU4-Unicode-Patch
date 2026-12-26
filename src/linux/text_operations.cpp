#include "linux/native.hpp"
#include "formatted_text.hpp"
#include "native_label_fit.hpp"
#include <climits>

namespace eu4unicode::linux_native {
namespace {
struct Rows {String *begin,*end,*capacity;};
SafetyHookInline *split_hook,*unit_hook,*idea_hook;
void assign(String* out,std::string_view text) {
    reinterpret_cast<void*(*)(String*,std::size_t,std::size_t,const char*,std::size_t)>(0x25a3f30)(
        out,0,out->size,text.data(),text.size());
}
void construct(String* out) {
    reinterpret_cast<void(*)(String*)>(0x254b128)(out);
}
Rows* split_conditions(Rows* out,const String* source,const String* delimiter,int limit) {
    const auto caller=reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    if(caller!=0x14a4a1b||limit!=0||delimiter->view()!="\xa3")
        return split_hook->call<Rows*>(out,source,delimiter,limit);
    const auto parts=condition_parts(source->view());
    *out={};
    for(const auto part:parts) {
        // Construct an empty CString, then use the game's vector emplace_back
        // and string assignment. No plugin allocation escapes to the game.
        String empty;
        construct(&empty);
        reinterpret_cast<void(*)(Rows*,String*)>(0xec53a6)(out,&empty);
        assign(out->end-1,part);
    }
    return out;
}
String* colorless(String* out,const String* source) {
    construct(out);
    assign(out,source->view());
    out->size=strip_native_colors(const_cast<char*>(out->bytes),out->size);
    return out;
}
String* shorten(String* output,int limit,LabelKind kind) {
    if(const auto label=abbreviated_label(output->view(),limit,kind)) assign(output,*label);
    return output;
}
String* unit_name(String* out,const void* unit,int limit) {
    auto label=shorten(unit_hook->call<String*>(out,unit,INT_MAX),limit,LabelKind::name);
    pending_unit_label.produced(label->view());
    return label;
}
String* idea_label(String* out,const void* modifier,int level,int limit) {
    return shorten(idea_hook->call<String*>(out,modifier,level,INT_MAX),limit,LabelKind::modifier);
}
}
void prepare_text_operations(Hooks& hooks) {
    verify_site(0x14a4a16);
    verify_site(0x254b128);
    verify_site(0x25a3f30);
    verify_site(0xec53a6);
    split_hook=&hooks.add_inline(0x254cabe,reinterpret_cast<void*>(split_conditions));
    hooks.add_inline(0x254c8ba,reinterpret_cast<void*>(colorless));
    unit_hook=&hooks.add_inline(0x1903f44,reinterpret_cast<void*>(unit_name));
    idea_hook=&hooks.add_inline(0x1dc7247,reinterpret_cast<void*>(idea_label));
}
}
