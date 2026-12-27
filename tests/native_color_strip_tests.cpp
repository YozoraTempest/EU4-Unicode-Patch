#include "native_label_fit.hpp"
#include "native_editor_layout.hpp"
#include "native_editor_text.hpp"
#include "executable_compatibility.hpp"
#include "native_color_strip.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>

namespace {
using eu4unicode::EngineString;
int assignments=0,logs=0;
bool fail_before=false,fail_after=false;
void check(bool value,const char* message) {
    if(!value) { std::cerr<<"FAIL: "<<message<<'\n';std::exit(1); }
}
int layout_writes=0;
std::string layout_text;
void write_layout(void*,const EngineString* text) {
    ++layout_writes;
    layout_text.assign(text->data(),static_cast<std::size_t>(text->size));
}
// The game constructs and destroys the history buffer in the same stack slot
// for each ruler. The source string is at rbp+78h and the buffer at rbp+280h.
struct HistoryFrame {
    EngineString input{};
    std::byte gap[0x208-sizeof(EngineString)]{};
    alignas(void*) std::byte widget[0x160]{};
    HistoryFrame() {
        new(widget+0x30) EngineString{};
        widget[0xd9]=std::byte{1};
    }
};
static_assert(offsetof(HistoryFrame,widget)==0x208);
void check_editor_layout() {
    using namespace eu4unicode;
    constexpr std::size_t history=0x108bc77;
    const auto source=editor_insert_source(history);
    check(source==EditorInsertSource::history,"history setter must retain its return address");
    alignas(HistoryFrame) std::byte slot[sizeof(HistoryFrame)];
    const std::string colored="\xa7Y漫长的\xa7!\xa7YHundred Years War\xa7!";
    for(const auto& value:{colored,std::string("plain"),std::string("中文"),colored}) {
        auto* frame=new(slot) HistoryFrame{};
        frame->input.storage.pointer=value.c_str();
        frame->input.capacity=std::max<std::size_t>(16,value.size());
        frame->input.size=value.size();
        const auto before=layout_writes;
        check(try_layout_insert(source,frame->widget,&frame->input,nullptr,nullptr,write_layout),
              "fresh history buffer went through editor transactions");
        check(layout_writes==before+1&&layout_text==value,"native layout must receive the original bytes once");
        frame->~HistoryFrame();
    }

    HistoryFrame frame;
    auto* widget=frame.widget;
    const auto* text=&frame.input;
    for(auto caller:{0x1415f38u,0x83eae0u})
        check(try_layout_insert(editor_insert_source(caller),widget,text,nullptr,nullptr,write_layout),
              "tooltip or chat layout lost its native insertion");
    const auto before=layout_writes;
    for(auto caller:{history-1,history+1,std::size_t{0x1535615}})
        check(!try_layout_insert(editor_insert_source(caller),widget,text,nullptr,nullptr,write_layout),
              "unknown or interactive call treated as layout");
    const auto* outer=reinterpret_cast<const std::byte*>(&frame)+offsetof(HistoryFrame,widget)-0xc8;
    check(!try_layout_insert(source,widget,text,outer,nullptr,write_layout),"focused editor excluded");
    check(!try_layout_insert(source,widget,text,nullptr,widget,write_layout),"active commit excluded");
    EngineString unrelated{};
    check(!try_layout_insert(source,widget,&unrelated,nullptr,nullptr,write_layout),"unrelated stack operands");
    auto heap=std::make_unique<HistoryFrame>();
    check(!try_layout_insert(source,heap->widget,&heap->input,nullptr,nullptr,write_layout),"persistent buffer excluded");
    for(auto offset:{8,0x40,0x54,0x56,0x90,0xd9}) {
        widget[offset]^=std::byte{1};
        check(!try_layout_insert(source,widget,text,nullptr,nullptr,write_layout),"unexpected editor state accepted");
        widget[offset]^=std::byte{1};
    }
    check(layout_writes==before,"interactive fallback already wrote text");

    // Non-UTF-8 color markers are legal for display only. The real editor
    // must still reject them before requesting any layout rows.

    auto* document=reinterpret_cast<EngineString*>(widget+0x30);
    document->capacity=15;
    for(const auto* invalid:{"\xa7Y","\xe4\xb8","\xff"}) {
        document->size=std::strlen(invalid);
        std::memcpy(document->storage.inline_bytes,invalid,document->size);
        bool rejected=false;
        try { native_edit_align_commit(widget); }
        catch(const std::invalid_argument& error) {rejected=std::string_view(error.what())=="Native editor document is not UTF-8";}
        check(rejected,"interactive UTF-8 validation was relaxed");
    }
}
EngineString* assign_native(EngineString* target,const char* bytes,std::uint64_t length) {
    ++assignments;
    check(target->size==0&&target->capacity==15&&target->storage.inline_bytes[0]==0,
          "output must be constructed before native assignment");
    if(fail_before) throw std::bad_alloc();
    char* destination=target->storage.inline_bytes;
    if(length>=16) {
        destination=static_cast<char*>(std::malloc(static_cast<std::size_t>(length)+1));
        if(!destination) throw std::bad_alloc();
        target->storage.pointer=destination;
        target->capacity=length;
    }
    std::memcpy(destination,bytes,static_cast<std::size_t>(length));
    destination[length]='\0';
    target->size=length;
    if(fail_after) throw std::bad_alloc();
    return target;
}
void record_failure(const char*) { ++logs; }
void check_native(std::string input,const std::string& expected) {
    const auto original=input;
    EngineString source{};
    source.storage.pointer=input.data();
    source.size=input.size();
    source.capacity=std::max<std::uint64_t>(16,source.size);
    const auto source_abi=source;
    EngineString target;
    std::memset(&target,0xcc,sizeof(target));
    const auto before=assignments;
    check(eu4unicode::construct_colorless_text(&source,&target)==&target,"native return pointer changed");
    check(assignments==before+1,"output must use exactly one native string assignment");
    check(std::string_view(target.data(),static_cast<std::size_t>(target.size))==expected,"native output bytes differ");
    check(target.data()[target.size]=='\0',"native output lacks its terminating NUL");
    check(input==original&&std::memcmp(&source,&source_abi,sizeof(source))==0,"source string was modified");
    input.assign("changed");
    input.shrink_to_fit();
    check(std::string_view(target.data(),static_cast<std::size_t>(target.size))==expected,"output borrowed source storage");
    if(target.capacity>=16) std::free(const_cast<char*>(target.storage.pointer));
}
}
int main() {
    check_editor_layout();
    eu4unicode::PendingLabel next;
    next.produced("Unit");
    check(!next.take_width("Other",154,4,false)&&!next.take_width("Unit",154,4,false),"stale unit label intent");
    next.produced("Unit");
    check(!next.take_width("Unit",154,4,true)&&!next.take_width("Unit",154,-1,false)&&
          !next.take_width("Unit",8,4,false),"invalid or multiline fit consumed label");
    check(next.take_width("Unit",154,4,false)==146&&!next.take_width("Unit",154,4,false),"label consumed twice");
    eu4unicode::EditorLabel box{false,false,false,false,-1,28,16};
    check(box.single_line_preview(),"one visible row not recognized");
    check(box.keep_overflow("5French Royal Expeditionary Corps"),"soft wrap deleted preset text");
    check(!box.keep_overflow("first\nsecond"),"hard line count bypassed");
    check(!box.keep_overflow("incomplete\xe5\x8f"),"invalid editor input bypassed native handling");
    box.focused=true;box.max_rows=1;
    check(box.keep_overflow("超长预置军名"),"focus changed data limit");
    check(box.edge_row("abcdef",true,2)==2&&box.edge_row("abcdef",false,2)==0,"soft-wrapped Home and End");
    check(!box.edge_row("abc\ndef",true,2)&&!box.edge_row("abc",true,-1),"explicit rows or invalid last index");
    check(!box.single_line_preview(),"focused edit was shortened");
    box.masked=true;
    check(!box.edge_row("abcdef",true,2),"masked editor row changed");
    box.focused=false;
    check(!box.single_line_preview(),"masked text preview");
    box.masked=false;box.height=32;
    check(!box.keep_overflow("multi"),"multiline input changed");
    check(!box.single_line_preview(),"two visible rows were shortened");
    check(eu4unicode::layout_substring_caller(0x159ff80)&&eu4unicode::layout_substring_caller(0x15a00a0),"list substring branch missing");
    check(!eu4unicode::layout_substring_caller(0x1704af0),"unrelated substring caller was included");
    int callers=0;
    for(const auto& site:eu4unicode::eu4_1375_profile().sites) {
        if(std::string_view(site.name)!="layout substring caller") continue;
        ++callers;
        check(std::string_view(site.expected).substr(0,2)=="e8"&&eu4unicode::layout_substring_caller(site.rva+5),
              "layout return address must follow a guarded direct call");
    }
    check(callers==11,"unexpected number of guarded layout calls");
    eu4unicode::native_color_assign=assign_native;
    eu4unicode::native_color_log=record_failure;
    for(int repeat=0;repeat<100;++repeat) {
        check_native("","");
        check_native(u8"§J瓦兰吉卫队§!",u8"瓦兰吉卫队");
        check_native("\xa7J"+std::string(u8"瓦兰吉卫队")+"\xa7!",u8"瓦兰吉卫队");
        check_native(u8"§Y俧X§!",u8"俧X");
        check_native(u8"§Y¿Cómo estás? Â  ¿李 £adm£ @FRA§!",u8"¿Cómo estás? Â  ¿李 £adm£ @FRA");
        for(const std::size_t length:{15,16,255,4096}) {
            const std::string text(length,'x');
            check_native(text,text);
            check_native(u8"§Y"+text+u8"§!",text);
        }
        const std::string embedded("A\0B",3);
        check_native(u8"§Y"+embedded+u8"§!",embedded);
    }
    check(logs==0,"ordinary calls reported failure");
    fail_before=true;
    check_native(u8"§Y中文§!","");
    fail_before=false;
    fail_after=true;
    check_native(u8"§Y长字符串保留原生分配的所有权§!","");
    fail_after=false;
    check(logs==2,"native failures were not contained and reported");
    check_native(u8"§Y恢复§!",u8"恢复");
    std::cout<<"PASS: temporary layout, strict editor UTF-8, native color stripping, ownership and exception boundary.\n";
}
