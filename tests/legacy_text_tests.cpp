#include "legacy_text.hpp"
#include "native_legacy_import.hpp"
#include "unicode_text.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace eu4unicode;
using namespace std::string_view_literals;
namespace {
void check(bool value,const char* message) {
    if(!value) {std::cerr<<"FAIL: "<<message<<'\n';std::exit(1);}
}
std::string bytes(std::initializer_list<unsigned> input) {
    std::string result;for(const auto byte:input) result.push_back(static_cast<char>(byte));return result;
}
void decoded(std::string_view text,LegacyPayload mode,std::string_view expected,
             std::size_t sequences,std::size_t relocated=0) {
    const auto result=decode_legacy_text(text,mode);
    check(result.error==LegacyError::none&&result.text==expected,"decoded text");
    check(result.sequences==sequences&&result.relocated==relocated,"conversion counts");
    check(valid_utf8(result.text),"converted text is UTF-8");
    const auto again=decode_legacy_text(result.text,mode);
    check(again.text==result.text&&again.sequences==0,"conversion is idempotent");
}
EngineString borrowed(const std::string& value) {
    EngineString result{};
    result.storage.pointer=const_cast<char*>(value.c_str());
    result.size=value.size();result.capacity=std::max<std::size_t>(16,value.size());return result;
}
int registrations=0,errors=0,received_line=0,received_version=0;
bool received_replace=false;
void* received_collection=nullptr;
std::string registered_key,registered_value,error_key;
void registration(void* collection,const char* key,const char* value,int line,int version,bool replace) {
    ++registrations;received_collection=collection;received_line=line;received_version=version;
    received_replace=replace;registered_key=key;registered_value=value;
}
void diagnostic(std::string_view,int line,std::string_view key,std::size_t,const char*) {
    ++errors;received_line=line;error_key=key;
}
int next_token(NativeScriptLexer* lexer) {
    lexer->token_type=2;
    std::strcpy(lexer->text,"\x10-N");
    return 1;
}
int no_token(NativeScriptLexer*) {return 0;}
}
int main() {
    const auto wrapped=LegacyPayload::cp1252_in_utf8,raw=LegacyPayload::raw_bytes;
    for(const auto& text:{std::string(u8"München"),std::string(u8"Cádiz"),std::string(u8"Åbo"),
                         std::string(u8"Łódź"),std::string(u8"§Y彩色§!"),std::string(u8"£adm£"),
                         std::string("@FRA"),std::string("$VAR$")}) {
        const auto normalized=normalize_legacy_text(text,LegacyHint::consumer_guard);
        check(normalized.error==LegacyError::none&&!normalized.modified&&normalized.text==text,
              "modern UTF-8 and native formatting literals pass through unchanged");
        const auto again=normalize_legacy_text(normalized.text,LegacyHint::consumer_guard);
        check(again.error==LegacyError::none&&!again.modified&&again.text==text,
              "normalization is strictly idempotent");
    }
    const auto cp1252_name=std::string("\x8aibenik / C\xf4te d\x92Ivoire");
    const auto cp1252_normalized=normalize_legacy_text(cp1252_name,LegacyHint::consumer_guard);
    check(cp1252_normalized.error==LegacyError::none&&cp1252_normalized.modified&&
          cp1252_normalized.text==u8"Šibenik / Côte d’Ivoire"&&valid_utf8(cp1252_normalized.text),
          "raw CP1252 bytes normalize to standard UTF-8");
    const auto guard=normalize_legacy_text(bytes({0x10,0xc3,0x80,0x10,0x2d,0x4e}),LegacyHint::script_auto);
    check(guard.error==LegacyError::none&&guard.text==u8"胃中",
          "ambiguous raw bytes do not get mistaken for CP1252-in-UTF-8");
    int outer_lexer=0,inner_lexer=0;
    reset_lexer_hint(&outer_lexer,true);
    reset_lexer_hint(&inner_lexer,false);
    check(lexer_hint(&outer_lexer)==LegacyHint::script_utf8_bom&&!lexer_seen_raw_bytes(&outer_lexer),
          "outer lexer starts with isolated BOM hint");
    check(lexer_hint(&inner_lexer)==LegacyHint::script_auto&&!lexer_seen_raw_bytes(&inner_lexer),
          "inner lexer starts with isolated auto hint");
    note_lexer_raw_bytes(&inner_lexer);
    check(!lexer_seen_raw_bytes(&outer_lexer)&&lexer_seen_raw_bytes(&inner_lexer),
          "nested lexer raw-byte state stays isolated");
    char outer_token[] = {char(0x10),char(0xc2),char(0xac),char(0x4e),0};
    const auto outer_result=import_legacy_script_buffer(outer_token,sizeof(outer_token),2,
        lexer_hint(&outer_lexer),&outer_lexer);
    check(outer_result.error==LegacyError::none&&std::string(outer_token)==u8"京",
          "outer BOM lexer decodes UTF-8 wrapped token");
    char inner_token[] = {char(0x10),char(0xc3),char(0x80),char(0x10),char(0x2d),char(0x4e),0};
    const auto inner_result=import_legacy_script_buffer(inner_token,sizeof(inner_token),2,
        lexer_hint(&inner_lexer),&inner_lexer);
    check(inner_result.error==LegacyError::none&&std::string(inner_token)==u8"胃中",
          "inner raw lexer decodes raw-byte collision token");
    reset_lexer_hint(&inner_lexer,false);
    check(!lexer_seen_raw_bytes(&inner_lexer)&&!lexer_seen_raw_bytes(&outer_lexer),
          "resetting inner lexer does not contaminate outer state");
    const auto bom_wrapped=normalize_legacy_text(u8"\x10¿Y",LegacyHint::script_utf8_bom);
    check(bom_wrapped.error==LegacyError::none&&bom_wrapped.text==u8"妿",
          "BOM scripts decode CP1252-in-UTF-8 escapes");
    std::array<char,512> overflow{};
    std::fill(overflow.begin(),overflow.end()-1,static_cast<char>(0xf6));
    const auto overflow_result=import_legacy_script_buffer(overflow.data(),overflow.size(),2);
    check(overflow_result.error==LegacyError::none&&overflow_result.cp1252_overflow&&
          static_cast<unsigned char>(overflow[0])==0xf6,
          "pure CP1252 expansion overflow stays available to consumer fallback");
    for(const auto& text:{std::string(),std::string(u8"中文𠀀 العربية हिन्दी é §Y彩色§! @FRA £adm£ $COUNTRY$ \\n"),
                         std::string(u8"\ufeff中文\ue101\ue9ff")}) {
        decoded(text,wrapped,text,0);decoded(text,raw,text,0);
    }
    decoded(u8"§Y\x10-N\x11\x0eN\x12ùR\x13it§! £adm£ @FRA $COUNTRY$ \\n",wrapped,
            u8"§Y中一对絛§! £adm£ @FRA $COUNTRY$ \\n",4);
    decoded(std::string("\x10-N\x11\x0eN\x12\xf9R\x13it"),raw,u8"中一对絛",4);
    decoded(u8"\x10\x00€"sv,wrapped,u8"耀",1);
    decoded(bytes({0x10,0x01,0xe1}),raw,u8"ā",1,1);
    decoded(bytes({0x10,0xbf,0x59}),raw,u8"妿",1);
    decoded(u8"\x10¿Y",wrapped,u8"妿",1);
    decoded(bytes({0x10,0,0xe1}),raw,u8"\ue100",1);
    decoded(bytes({0x10,0,0xea}),raw,u8"\uea00",1);
    decoded(u8"\x10=Ø\x10\x00Þ"sv,wrapped,u8"😀",2);
    decoded(bytes({0x10,0x3d,0xd8,0x10,0,0xde}),raw,u8"😀",2);
    decoded(u8"正常中文 / \x10-N / 𠀀 / @ENG",wrapped,u8"正常中文 / 中 / 𠀀 / @ENG",1);
    decoded(std::string(u8"中文 ")+"Ariq-B\xf6kid \x10-N",raw,u8"中文 Ariq-Bökid 中",1);
    for(const auto& invalid:{std::string("\x10"),std::string("\x11" "a"),std::string(u8"\x10中N"),
                            std::string(u8"\x10=Ø"),std::string(u8"\x10\x01Þ"),std::string("\x10" "aa\xff")}) {
        const auto result=decode_legacy_text(invalid,wrapped);
        check(result.error!=LegacyError::none&&result.text.empty(),"malformed values are atomic failures");
    }
    const auto bad=decode_legacy_text(u8"中文\x10-N\x10",wrapped);
    check(bad.error==LegacyError::truncated_escape&&bad.error_offset==9,"errors use source byte offsets");

    register_imported_text=registration;legacy_import_diagnostic=diagnostic;
    const std::string key="PROV183",value=u8"§Y\x10-N§! @FRA";
    auto k=borrowed(key),v=borrowed(value);
    int collection=0;
    NativeLocalizationContext context{72,true,{},&collection};
    import_legacy_localization(&k,&v,4,0,&context);
    check(registrations==1&&registered_key==key&&registered_value==u8"§Y中§! @FRA","localization receives converted copy");
    check(received_line==72&&received_version==4&&received_replace&&received_collection==&collection,
          "localization registration metadata is preserved");
    check(value==u8"§Y\x10-N§! @FRA","localization input stays unchanged");
    const std::string broken="\x10";v=borrowed(broken);
    import_legacy_localization(&k,&v,4,0,&context);
    check(registrations==1&&errors==1&&received_line==72&&error_key==key,"bad entry is rejected with its key and line");
    const std::string normal=u8"中文𠀀 é";v=borrowed(normal);
    import_legacy_localization(&k,&v,5,0,&context);
    check(registrations==2&&registered_value==normal,"valid entry after an error is still imported");

    NativeScriptLexer lexer{};
    lexer.previous_token=123;lexer.flags[0]=7;lexer.token_type=2;
    std::strcpy(lexer.text,"\x10-N");
    check(convert_legacy_script_token(&lexer)&&std::string(lexer.text)==u8"中","quoted script conversion");
    check(lexer.previous_token==123&&lexer.token_type==2&&lexer.flags[0]==7,"lookahead and classification stay intact");
    lexer.token_type=15;std::strcpy(lexer.text,"\x10-N");
    check(convert_legacy_script_token(&lexer)&&std::string(lexer.text)==u8"中","unquoted script conversion");
    lexer.token_type=9;std::strcpy(lexer.text,"\x10-N");
    check(convert_legacy_script_token(&lexer)&&std::string(lexer.text)=="\x10-N","non-text tokens stay intact");
    lexer.token_type=2;std::strcpy(lexer.text,"\x10");
    check(!convert_legacy_script_token(&lexer)&&lexer.text[0]==0,"bad script token terminates the native parse");
    const auto large=std::string(508,'\xf6')+"\x10-N";
    std::memcpy(lexer.text,large.c_str(),512);
    check(!convert_legacy_script_token(&lexer)&&lexer.text[0]==0,"expanded script values cannot overflow the native buffer");
    original_script_token=next_token;
    check(read_legacy_script_token(&lexer)==1&&std::string(lexer.text)==u8"中","native reader wrapper");
    original_script_token=no_token;
    check(read_legacy_script_token(&lexer)==0,"native EOF contract");
    for(const unsigned type:{12u,15u}) {
        lexer.token_type=type;lexer.previous_token=1;lexer.flags[4]=1;
        std::strcpy(lexer.text,"\x10-N\x11\x0eN");
        check(convert_legacy_binary_token(&lexer)&&std::string(lexer.text)==u8"中一","binary quoted/unquoted import");
        check(lexer.token_type==type&&lexer.previous_token==1&&lexer.flags[4]==1,"binary token metadata preserved");
        check(convert_legacy_binary_token(&lexer)&&std::string(lexer.text)==u8"中一","binary lookahead replay is idempotent");
        std::strcpy(lexer.text,"-123.5");
        check(convert_legacy_binary_token(&lexer)&&std::string(lexer.text)=="-123.5","binary numeric token stays native");
        std::strcpy(lexer.text,u8"中文𠀀");
        check(convert_legacy_binary_token(&lexer)&&std::string(lexer.text)==u8"中文𠀀","binary UTF-8 stays unchanged");
        std::strcpy(lexer.text,"\x10");
        check(!convert_legacy_binary_token(&lexer)&&!lexer.text[0],"malformed binary escape rejected atomically");
        std::memcpy(lexer.text,large.c_str(),512);
        check(!convert_legacy_binary_token(&lexer)&&!lexer.text[0],"expanded binary token cannot overflow");
    }
    lexer.token_type=14;std::strcpy(lexer.text,"\x10-N");
    check(convert_legacy_binary_token(&lexer)&&std::string(lexer.text)=="\x10-N","binary non-string token stays native");
    // Quoted binary strings use 15, while the text fixture uses 2.
    original_binary_token=+[](NativeScriptLexer* value) {next_token(value);value->token_type=15;return 1;};
    check(read_legacy_binary_token(&lexer)==1&&std::string(lexer.text)==u8"中","binary reader wrapper");
    original_binary_token=no_token;
    check(read_legacy_binary_token(&lexer)==0,"binary native EOF contract");
    const auto counts=legacy_import_counts();
    check(counts.localization==1&&counts.script==3&&counts.binary==3&&counts.rejected==7,"import summary counts");
    check(!has_non_format_legacy_bytes("\xa7Y港口\xa7!")&&has_non_format_legacy_bytes("\x93港口\x94"),
          "only real Windows-1252 text needs conversion");
    const std::string western="M\xfcnchen";
    v=borrowed(western);
    register_localization_value(&k,&v,5,&context,LocalizationEncoding::utf8);
    check(registrations==2&&legacy_import_counts().rejected==counts.rejected+1,"strict host accepted Windows-1252");
    import_legacy_localization(&k,&v,5,0,&context);
    check(registrations==3&&registered_value==u8"München","standalone lost mixed input");
    std::cout<<"PASS: legacy decoding and import boundaries\n";
}
