#include "native_legacy_import.hpp"
#include "native_script_bom.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool value,const char* message) {
    if(!value) { std::cerr<<"FAIL: "<<message<<'\n';std::exit(1); }
}
struct Input {
    void** vtable;
    std::string bytes;
    int cursor=0,line=1,reads=0,seeks=0;
    unsigned char last=0;
    bool pushback=false;
};
std::int64_t position(void* input) { return static_cast<Input*>(input)->cursor; }
bool read(void* input,void* destination,int size) {
    auto& stream=*static_cast<Input*>(input);
    ++stream.reads;
    if(static_cast<std::size_t>(stream.cursor)+size>stream.bytes.size()) return false;
    std::memcpy(destination,stream.bytes.data()+stream.cursor,static_cast<std::size_t>(size));
    stream.cursor+=size;
    return true;
}
bool seek(void* input,int offset) {
    auto& stream=*static_cast<Input*>(input);
    ++stream.seeks;
    if(offset<0||static_cast<std::size_t>(offset)>stream.bytes.size()) return false;
    stream.cursor=offset;
    return true;
}
std::array<void*,17> methods=[] {
    std::array<void*,17> result{};
    result[0x20/8]=reinterpret_cast<void*>(read);
    result[0x60/8]=reinterpret_cast<void*>(seek);
    result[0x80/8]=reinterpret_cast<void*>(position);
    return result;
}();
void check_input(std::string bytes,bool signature) {
    Input input{methods.data(),bytes};
    check(eu4unicode::consume_script_bom(&input)==signature,"signature detection");
    check(input.cursor==(signature?3:0),"only a leading signature advances the input");
    check(input.bytes==bytes,"source bytes remain intact");
    check(input.line==1&&input.last==0&&!input.pushback,"line and character state remain intact");
    const auto reads=input.reads;
    if(signature) {
        check(!eu4unicode::consume_script_bom(&input)&&input.reads==reads,
              "an already positioned input is not consumed twice");
    }
    std::array<char,3> next{};
    const auto remaining=bytes.size()-static_cast<std::size_t>(input.cursor);
    if(remaining>=next.size()) {
        check(read(&input,next.data(),3),"next read succeeds");
        check(std::string_view(next.data(),3)==std::string_view(bytes).substr(signature?3:0,3),
              "the parser receives the original first content bytes");
    }
}
Input* constructed_input=nullptr;
eu4unicode::EngineString* received_path=nullptr;
int received_mode=0;
bool received_ownership=false;
eu4unicode::NativeScriptLexer* file_constructor(eu4unicode::NativeScriptLexer* lexer,
                                               eu4unicode::EngineString* path) {
    received_path=path;
    lexer->input=constructed_input;
    return lexer;
}
eu4unicode::NativeScriptLexer* mode_constructor(eu4unicode::NativeScriptLexer* lexer,
                                               eu4unicode::EngineString* path,int mode) {
    received_mode=mode;
    return file_constructor(lexer,path);
}
eu4unicode::NativeScriptLexer* stream_constructor(eu4unicode::NativeScriptLexer* lexer,
                                                 void* input,bool ownership) {
    received_ownership=ownership;
    lexer->input=input;
    return lexer;
}
// Controlled reader for the wrapper, not execution of the mapped game code.
// Model just quoted strings, words and '='. The original path classifies
// signed bytes; the fast path indexes the ASCII table only for nonnegatives.
bool original_space(int c) {
    return c==' '||(c>='\t'&&c<='\r');
}
bool inline_space(int c) {
    if(c<0) return original_space(c);
    static const auto table=[] {
        std::array<unsigned short,128> bits{};
        for(auto i:{9,10,11,12,13,32}) bits[i]=8;
        return bits;
    }();
    return (table[c]&8)!=0;
}
template<bool (*space)(int)>
int simulated_read(eu4unicode::NativeScriptLexer* lexer) {
    if(lexer->flags[4]) {
        lexer->flags[4]=0;
        return static_cast<int>(lexer->previous_token);
    }
    auto& input=*static_cast<Input*>(lexer->input);
    auto next=[&]() {
        signed char c;
        if(!read(&input,&c,1)) return -1;
        return static_cast<int>(c);
    };
    int c;
    do {c=next();} while(space(c));
    if(c==-1) return 0;
    const bool quoted=c=='"';
    lexer->token_type=quoted?2:c=='='?1:15;
    if(quoted) c=next();
    std::size_t n=0;
    while(c!=-1&&(quoted?c!='"':!space(c)&&c!='=')) {
        if(n<sizeof(lexer->text)-1) lexer->text[n++]=static_cast<char>(c);
        c=next();
    }
    if(lexer->token_type==1) lexer->text[n++]='=';
    else if(!quoted&&c=='=') --input.cursor;
    lexer->text[n]=0;
    return c!=-1;
}
void check_reader(eu4unicode::NativeScriptTokenRead reader) {
    using namespace eu4unicode;
    original_script_token=reader;
    const std::string prefix="\xef\xbb\xbf \t\r\n\v\f";
    const std::string key=u8"中文",quoted="\"\x10-N x\"";
    Input input{methods.data(),prefix+key+"="+quoted+" \x10-N "+std::string(511,'a')+" "+std::string(512,'b')+" "};
    NativeScriptLexer lexer{};
    construct_script_stream(&lexer,&input,false);
    std::size_t cursor=prefix.size();
    auto expect=[&](unsigned type,const std::string& text,std::size_t advance) {
        cursor+=advance;
        check(read_legacy_script_token(&lexer)==1&&lexer.token_type==type&&lexer.text==text,
              "simulated token type, conversion and termination");
        check(position(&input)==static_cast<std::int64_t>(cursor),"reader owns input position");
    };
    expect(15,key,key.size());
    expect(1,"=",1);
    expect(2,u8"中 x",quoted.size());
    lexer.flags[4]=1;lexer.previous_token=1;
    const int reads=input.reads;
    expect(2,u8"中 x",0);
    check(!lexer.flags[4]&&input.reads==reads,"replay consumes no input");
    expect(15,u8"中",5);
    expect(15,std::string(511,'a'),512);
    expect(15,std::string(511,'b'),513);
    check(!read_legacy_script_token(&lexer)&&cursor==input.bytes.size()&&lexer.token_type==15,
          "EOF preserves completed token state");
    input.bytes+="\x10-N";
    check(!read_legacy_script_token(&lexer)&&std::string_view(lexer.text)=="\x10-N",
          "zero return suppresses conversion of unfinished text");
}
}
int main() {
    const std::string bom="\xef\xbb\xbf";
    for(const auto& body:{std::string("# comment\nowner = SWE\n"),std::string("owner = SWE\r\n"),
                         std::string(u8"name = \"中文𠀀\"\n"),std::string("guiTypes = {\n}"),
                         std::string("spriteTypes = {\n}"),std::string("country_event = {\n}"),
                         std::string(u8"name = \"a\ufeffb\"\n")}) {
        check_input(body,false);
        check_input(bom+body,true);
    }
    check_input("",false);
    check_input("\xef",false);
    check_input("\xef\xbb",false);
    check_input("\xef\xbbx",false);
    check_input("\xff\xfe",false);
    check_input(bom,true);
    check_input(bom+bom+"owner = SWE",true);
    check_input(" "+bom+"owner = SWE",false);
    check_input("x"+bom+"owner = SWE",false);
    check(!eu4unicode::consume_script_bom(nullptr),"failed file-open input remains absent");
    Input positioned{methods.data(),bom+"owner = SWE"};
    positioned.cursor=1;
    check(!eu4unicode::consume_script_bom(&positioned)&&positioned.cursor==1&&positioned.reads==0,
          "nonzero input positions retain their native contract");

    eu4unicode::original_script_file=file_constructor;
    eu4unicode::original_script_file_mode=mode_constructor;
    eu4unicode::original_script_stream=stream_constructor;
    eu4unicode::EngineString path{};
    eu4unicode::NativeScriptLexer lexer{};
    Input file{methods.data(),bom+"owner = SWE"};
    constructed_input=&file;
    check(eu4unicode::construct_script_file(&lexer,&path)==&lexer&&received_path==&path,
          "file constructor forwards path and return pointer");
    check(file.cursor==3,"file input starts after the signature");
    file.cursor=0;
    check(eu4unicode::construct_script_file_mode(&lexer,&path,2)==&lexer&&received_mode==2,
          "file mode is forwarded unchanged");
    check(file.cursor==3,"file mode input starts after the signature");
    file.cursor=0;
    check(eu4unicode::construct_script_stream(&lexer,&file,true)==&lexer&&received_ownership,
          "stream constructor forwards ownership and return pointer");
    check(file.cursor==3,"stream input starts after the signature");
    constructed_input=nullptr;
    check(eu4unicode::construct_script_file(&lexer,&path)==&lexer&&lexer.input==nullptr,
          "file-open failure retains the native lexer");
    check_reader(simulated_read<original_space>);
    check_reader(simulated_read<inline_space>);
    std::cout<<"PASS: script signatures, constructors and simulated GetTok reader contracts.\n";
}
