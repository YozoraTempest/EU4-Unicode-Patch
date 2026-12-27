#include "native_editor_layout.hpp"
#include <windows.h>

namespace eu4unicode {
namespace {
bool fresh_history_buffer(const void* widget,const EngineString* text) noexcept {
    // The guarded history loop builds the string at [rbp+78h] and a temporary
    // multiline buffer at [rbp+280h]. The stack address is reused each reign.
    ULONG_PTR low,high;
    GetCurrentThreadStackLimits(&low,&high);
    const auto buffer=reinterpret_cast<ULONG_PTR>(widget);
    const auto input=reinterpret_cast<ULONG_PTR>(text);
    if(input<low||buffer<input||buffer>=high||high-buffer<0xda||buffer-input!=0x280-0x78) return false;

    // The setter clears the document, caret and selection before tail-calling
    // the insertion hook. A display buffer has no change observers.
    const auto base=static_cast<const std::byte*>(widget);
    return !*reinterpret_cast<void* const*>(base+8)&&
           reinterpret_cast<const EngineString*>(base+0x30)->size==0&&
           *reinterpret_cast<const std::uint32_t*>(base+0x54)==0&&
           base[0x90]==std::byte{}&&base[0xd9]!=std::byte{};
}
}
bool try_layout_insert(EditorInsertSource source,void* widget,const EngineString* text,
                       const void* focused_editor,const void* active_commit,EditorInsert insert) {
    if(source==EditorInsertSource::editor||active_commit==widget||
       (focused_editor&&static_cast<const std::byte*>(focused_editor)+0xc8==widget)) return false;
    if(source==EditorInsertSource::history&&!fresh_history_buffer(widget,text)) return false;
    insert(widget,text);
    return true;
}
}
